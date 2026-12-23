// Visualizador de personagens: carrega um GLB em janela oculta e grava PNGs.
//
//   model_viewer modelo.glb --out pasta [--views arquivo] [--prefix nome] [--size LxA] [--ss N]
//                           [--mesh N] [--channel final|ao|normal|wear|material|clay|gaps] [--wire] [--info]
//
// Arquivo de vistas, uma por linha (ver tools/characters/vistas/):
//   nome  alvo  distancia  azimute  elevacao  campo_de_visao  [pose]
// `alvo` é um osso ou "x,y,z". Azimute 0 = de frente, 90 = lado esquerdo do personagem, 180 = costas.
// Pose: arquivo com linhas "osso rx ry rz [tx ty tz]" (graus, eixos locais do osso), ao lado das vistas.

#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace {

struct Options {
    std::string model, out = ".", views, prefix, channel = "final", shaders = SHADER_DIR;
    int width = 900, height = 1200, supersample = 2, mesh = 0;
    bool wire = false, info = false;
};

struct View {
    std::string name, target, pose;
    float distance = 0, azimuth = 0, elevation = 0, fov = 30;
};

struct BoneDelta {
    Vector3 degrees{0, 0, 0}, offset{0, 0, 0};
};
using Pose = std::map<std::string, BoneDelta>;

struct Rigid {
    Quaternion q{0, 0, 0, 1};
    Vector3 t{0, 0, 0};
};

// Aplica b e depois a.
Rigid operator*(const Rigid& a, const Rigid& b) {
    return {QuaternionMultiply(a.q, b.q), Vector3Add(a.t, Vector3RotateByQuaternion(b.t, a.q))};
}

Rigid inverse(const Rigid& r) {
    const Quaternion q = QuaternionInvert(r.q);
    return {q, Vector3RotateByQuaternion(Vector3Negate(r.t), q)};
}

Matrix to_matrix(const Rigid& r) {
    return MatrixMultiply(QuaternionToMatrix(r.q), MatrixTranslate(r.t.x, r.t.y, r.t.z));
}

std::string parent_dir(const std::string& path) {
    const size_t i = path.find_last_of("/\\");
    return i == std::string::npos ? "." : path.substr(0, i);
}

// --- shaders --------------------------------------------------------------------------------------

std::string read_shader(const std::string& dir, const std::string& name) {
    std::ifstream in(dir + "/" + name);
    if (!in) TraceLog(LOG_FATAL, "shader ausente: %s/%s", dir.c_str(), name.c_str());
    std::string out, line;
    while (std::getline(in, line)) {
        const size_t a = line.find("#include \"");
        if (a == std::string::npos) {
            out += line + "\n";
            continue;
        }
        const size_t b = a + 10;
        out += read_shader(dir, line.substr(b, line.find('"', b) - b));
    }
    return out;
}

Shader load_shader(const std::string& dir, const char* vs, const char* fs) {
    const std::string v = vs ? read_shader(dir, vs) : "", f = read_shader(dir, fs);
    Shader s = LoadShaderFromMemory(vs ? v.c_str() : nullptr, f.c_str());
    if (s.id == rlGetShaderIdDefault()) TraceLog(LOG_FATAL, "shader nao compilou: %s / %s", vs ? vs : "-", fs);
    return s;
}

void set(Shader s, const char* name, Vector3 v) { SetShaderValue(s, GetShaderLocation(s, name), &v, SHADER_UNIFORM_VEC3); }
void set(Shader s, const char* name, float v) { SetShaderValue(s, GetShaderLocation(s, name), &v, SHADER_UNIFORM_FLOAT); }
void set(Shader s, const char* name, int v) { SetShaderValue(s, GetShaderLocation(s, name), &v, SHADER_UNIFORM_INT); }

// --- alvos de desenho -------------------------------------------------------------------------------

RenderTexture2D make_target(int w, int h, bool color) {
    RenderTexture2D t{};
    t.id = rlLoadFramebuffer();
    rlEnableFramebuffer(t.id);
    if (color) {
        t.texture = {rlLoadTexture(nullptr, w, h, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16, 1), w, h, 1,
                     PIXELFORMAT_UNCOMPRESSED_R16G16B16A16};
        rlFramebufferAttach(t.id, t.texture.id, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0);
    } else {
        t.texture.width = w;
        t.texture.height = h;
    }
    t.depth = {rlLoadTextureDepth(w, h, false), w, h, 1, 19};
    rlFramebufferAttach(t.id, t.depth.id, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
    if (!rlFramebufferComplete(t.id)) TraceLog(LOG_FATAL, "framebuffer incompleto (%dx%d)", w, h);
    rlDisableFramebuffer();
    return t;
}

// --- pose -------------------------------------------------------------------------------------------

Pose load_pose(const std::string& path) {
    Pose pose;
    std::ifstream in(path);
    if (!in) TraceLog(LOG_FATAL, "pose ausente: %s", path.c_str());
    std::string line;
    while (std::getline(in, line)) {
        line = line.substr(0, line.find('#'));
        std::istringstream s(line);
        std::string bone;
        if (!(s >> bone)) continue;
        BoneDelta d;
        s >> d.degrees.x >> d.degrees.y >> d.degrees.z;
        s >> d.offset.x >> d.offset.y >> d.offset.z;
        pose[bone] = d;
    }
    return pose;
}

// Posição global de cada osso com a pose aplicada; escreve também as matrizes de skinning.
std::vector<Rigid> apply_pose(Model& model, const Pose& pose) {
    const int n = model.boneCount;
    std::vector<Rigid> bind(n), world(n);
    std::vector<bool> done(n, false);
    for (int i = 0; i < n; i++) bind[i] = {model.bindPose[i].rotation, model.bindPose[i].translation};
    for (const auto& entry : pose) {
        const bool known = std::any_of(model.bones, model.bones + n, [&](const BoneInfo& b) { return entry.first == b.name; });
        if (!known) TraceLog(LOG_WARNING, "pose: osso desconhecido '%s'", entry.first.c_str());
    }
    for (int left = n; left > 0;) {
        for (int i = 0; i < n; i++) {
            const int p = model.bones[i].parent;
            if (done[i] || (p >= 0 && !done[p])) continue;
            Rigid local = p >= 0 ? inverse(bind[p])*bind[i] : bind[i];
            const auto it = pose.find(model.bones[i].name);
            if (it != pose.end()) {
                const Vector3 r = Vector3Scale(it->second.degrees, DEG2RAD);
                const Quaternion q = QuaternionMultiply(QuaternionMultiply(QuaternionFromAxisAngle({1, 0, 0}, r.x),
                                                                           QuaternionFromAxisAngle({0, 0, 1}, r.z)),
                                                        QuaternionFromAxisAngle({0, 1, 0}, r.y));
                local = local*Rigid{q, it->second.offset};
            }
            world[i] = p >= 0 ? world[p]*local : local;
            done[i] = true;
            left--;
        }
    }
    for (int m = 0; m < model.meshCount; m++) {
        if (!model.meshes[m].boneMatrices) continue;
        for (int i = 0; i < n; i++) model.meshes[m].boneMatrices[i] = to_matrix(world[i]*inverse(bind[i]));
    }
    return world;
}

// --- vistas -----------------------------------------------------------------------------------------

std::vector<View> load_views(const std::string& path) {
    std::vector<View> views;
    std::ifstream in(path);
    if (!in) TraceLog(LOG_FATAL, "arquivo de vistas ausente: %s", path.c_str());
    std::string line;
    while (std::getline(in, line)) {
        line = line.substr(0, line.find('#'));
        std::istringstream s(line);
        View v;
        if (!(s >> v.name >> v.target >> v.distance >> v.azimuth >> v.elevation >> v.fov)) continue;
        s >> v.pose;
        views.push_back(v);
    }
    return views;
}

std::vector<View> default_views(const BoundingBox& box) {
    const Vector3 c = Vector3Scale(Vector3Add(box.min, box.max), 0.5f);
    const float size = std::max(box.max.y - box.min.y, Vector3Distance({box.min.x, 0, box.min.z}, {box.max.x, 0, box.max.z}));
    const std::string target = TextFormat("%f,%f,%f", c.x, c.y, c.z);
    const float d = size*0.62f/tanf(14.0f*DEG2RAD);
    std::vector<View> v;
    const std::pair<const char*, float> angles[] = {{"1_frente", 0.f}, {"2_frente_34", 40.f}, {"3_perfil", 90.f},
                                                    {"4_costas_34", 140.f}, {"5_costas", 180.f}, {"6_frente_34d", -40.f}};
    for (const auto& a : angles) v.push_back({a.first, target, "", d, a.second, 6.f, 28.f});
    return v;
}

Vector3 resolve_target(const std::string& t, const Model& model, const std::vector<Rigid>& world) {
    Vector3 p{};
    if (sscanf(t.c_str(), "%f,%f,%f", &p.x, &p.y, &p.z) == 3) return p;
    for (int i = 0; i < model.boneCount; i++)
        if (t == model.bones[i].name) return world[i].t;
    TraceLog(LOG_WARNING, "alvo desconhecido: %s", t.c_str());
    return p;
}

Vector3 orbit(float azimuth, float elevation) {
    const float a = azimuth*DEG2RAD, e = elevation*DEG2RAD;
    return {sinf(a)*cosf(e), sinf(e), cosf(a)*cosf(e)};
}

// --- programa ---------------------------------------------------------------------------------------

Options parse(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        const auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--out") o.out = next();
        else if (a == "--views") o.views = next();
        else if (a == "--prefix") o.prefix = next();
        else if (a == "--size") sscanf(next().c_str(), "%dx%d", &o.width, &o.height);
        else if (a == "--ss") o.supersample = std::max(1, atoi(next().c_str()));
        else if (a == "--mesh") o.mesh = atoi(next().c_str());
        else if (a == "--channel") o.channel = next();
        else if (a == "--shaders") o.shaders = next();
        else if (a == "--wire") o.wire = true;
        else if (a == "--info") o.info = true;
        else o.model = a;
    }
    return o;
}

void print_info(const Model& model, const BoundingBox& box) {
    printf("malhas %d, ossos %d, caixa (%.3f %.3f %.3f)..(%.3f %.3f %.3f)\n", model.meshCount, model.boneCount,
           box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z);
    for (int i = 0; i < model.meshCount; i++)
        printf("  malha %d: %d triangulos, %d vertices\n", i, model.meshes[i].triangleCount, model.meshes[i].vertexCount);
    for (int i = 0; i < model.boneCount; i++) {
        const Transform& t = model.bindPose[i];
        const Vector3 x = Vector3RotateByQuaternion({1, 0, 0}, t.rotation);
        printf("  %2d %-12s pai %-12s pos (%6.3f %6.3f %6.3f)  X=(%5.2f %5.2f %5.2f)\n", i, model.bones[i].name,
               model.bones[i].parent >= 0 ? model.bones[model.bones[i].parent].name : "-", t.translation.x,
               t.translation.y, t.translation.z, x.x, x.y, x.z);
    }
}

} // namespace

int main(int argc, char** argv) {
    const Options opt = parse(argc, argv);
    if (opt.model.empty()) {
        puts("uso: model_viewer modelo.glb --out pasta [--views arquivo] [--prefix nome] [--size LxA] [--ss N]\n"
             "     [--mesh N] [--channel final|ao|normal|wear|material|clay|gaps] [--wire] [--info]");
        return 1;
    }
    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(64, 64, "model_viewer");

    Model model = LoadModel(opt.model.c_str());
    if (model.meshCount == 0 || opt.mesh >= model.meshCount) {
        printf("nao foi possivel abrir a malha %d de %s\n", opt.mesh, opt.model.c_str());
        CloseWindow();
        return 1;
    }
    const BoundingBox box = GetMeshBoundingBox(model.meshes[opt.mesh]);
    if (opt.info) print_info(model, box);

    const Shader character = load_shader(opt.shaders, "character.vs", "character.fs");
    const Shader ground = load_shader(opt.shaders, "scene.vs", "ground.fs");
    const Shader sky = load_shader(opt.shaders, "scene.vs", "sky.fs");
    const Shader depth = load_shader(opt.shaders, "shadow.vs", "shadow.fs");
    const Shader post = load_shader(opt.shaders, nullptr, "post.fs");

    const char* channels[] = {"final", "ao", "normal", "wear", "material", "clay", "gaps"};
    int channel = 0;
    for (int i = 0; i < 7; i++) channel = opt.channel == channels[i] ? i : channel;
    const bool show_gaps = channel == 6; // desenha o avesso em magenta: qualquer pixel dele e um vao entre pecas

    const Vector3 sun = Vector3Normalize({0.55f, 0.95f, 0.78f});
    for (const Shader& s : {character, ground, sky}) {
        set(s, "sunDirection", sun);
        set(s, "sunColor", {2.55f, 2.25f, 1.90f});
        set(s, "rimDirection", Vector3Normalize({-0.75f, 0.45f, -0.80f}));
        set(s, "rimColor", {0.55f, 0.62f, 0.78f});
        set(s, "skyZenith", {0.36f, 0.33f, 0.36f});
        set(s, "skyHorizon", {0.86f, 0.62f, 0.44f});
        set(s, "groundColor", {0.30f, 0.155f, 0.085f});
    }
    set(character, "dustColor", {0.36f, 0.170f, 0.080f});
    set(character, "emissiveGain", 3.2f);
    set(character, "debugChannel", channel);
    set(post, "exposure", 0.82f);
    set(post, "samples", opt.supersample);

    const int W = opt.width*opt.supersample, H = opt.height*opt.supersample, S = 4096;
    const RenderTexture2D hdr = make_target(W, H, true), shadow_map = make_target(S, S, false);
    const RenderTexture2D ldr = LoadRenderTexture(opt.width, opt.height);
    Mesh plane = GenMeshPlane(24, 24, 1, 1), dome = GenMeshCube(1, 1, 1);
    Material ground_material = LoadMaterialDefault(), sky_material = LoadMaterialDefault(), mesh_material = LoadMaterialDefault(), depth_material = LoadMaterialDefault();
    ground_material.shader = ground;
    sky_material.shader = sky;
    mesh_material.shader = character;
    depth_material.shader = depth;
    const Mesh& mesh = model.meshes[opt.mesh];
    rlSetClipPlanes(0.05, 40.0);

    const std::vector<View> views = opt.views.empty() ? default_views(box) : load_views(opt.views);
    for (const View& view : views) {
        const Pose pose = view.pose.empty() ? Pose{} : load_pose(parent_dir(opt.views) + "/" + view.pose + ".pose");
        const std::vector<Rigid> world = apply_pose(model, pose);
        const Vector3 target = resolve_target(view.target, model, world);

        Camera3D light{};
        light.target = {0, (box.min.y + box.max.y)*0.5f, 0};
        light.position = Vector3Add(light.target, Vector3Scale(sun, 8.0f));
        light.up = {0, 1, 0};
        light.fovy = std::max(2.6f, (box.max.y - box.min.y)*1.7f);
        light.projection = CAMERA_ORTHOGRAPHIC;
        BeginTextureMode(shadow_map);
        ClearBackground(WHITE);
        BeginMode3D(light);
        const Matrix light_matrix = MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection());
        rlDisableBackfaceCulling();
        DrawMesh(mesh, depth_material, MatrixIdentity());
        rlEnableBackfaceCulling();
        EndMode3D();
        EndTextureMode();

        Camera3D camera{};
        camera.target = target;
        camera.position = Vector3Add(target, Vector3Scale(orbit(view.azimuth, view.elevation), view.distance));
        camera.up = {0, 1, 0};
        camera.fovy = view.fov;
        camera.projection = CAMERA_PERSPECTIVE;
        for (const Shader& s : {character, ground, sky}) {
            set(s, "cameraPosition", camera.position);
            set(s, "shadowTexel", 1.0f/S);
            SetShaderValueMatrix(s, GetShaderLocation(s, "shadowMatrix"), light_matrix);
            const int slot = 10;
            rlEnableShader(s.id);
            rlActiveTextureSlot(slot);
            rlEnableTexture(shadow_map.depth.id);
            rlSetUniform(GetShaderLocation(s, "shadowMap"), &slot, SHADER_UNIFORM_INT, 1);
        }
        rlActiveTextureSlot(0);

        BeginTextureMode(hdr);
        rlClearColor(0, 0, 0, 0);
        rlClearScreenBuffers();
        BeginMode3D(camera);
        rlDisableBackfaceCulling();
        DrawMesh(dome, sky_material, MatrixMultiply(MatrixScale(40, 40, 40), MatrixTranslate(camera.position.x, camera.position.y, camera.position.z)));
        DrawMesh(plane, ground_material, MatrixIdentity());
        if (!show_gaps) rlEnableBackfaceCulling();
        if (opt.wire) rlEnableWireMode();
        DrawMesh(mesh, mesh_material, MatrixIdentity());
        rlDisableWireMode();
        rlEnableBackfaceCulling();
        EndMode3D();
        EndTextureMode();

        BeginTextureMode(ldr);
        ClearBackground(BLACK);
        BeginShaderMode(post);
        DrawTexturePro(hdr.texture, {0, 0, (float)W, (float)H}, {0, 0, (float)opt.width, (float)opt.height}, {0, 0}, 0, WHITE);
        EndShaderMode();
        EndTextureMode();

        Image image = LoadImageFromTexture(ldr.texture);
        ImageFormat(&image, PIXELFORMAT_UNCOMPRESSED_R8G8B8);
        ExportImage(image, TextFormat("%s/%s%s.png", opt.out.c_str(), opt.prefix.c_str(), view.name.c_str()));
        UnloadImage(image);
    }

    UnloadModel(model);
    CloseWindow();
    return 0;
}
