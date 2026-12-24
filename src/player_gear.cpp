#include "player_gear.h"

#include "camera.h"
#include "creatures.h"          // weapon_level, laser_cooldown_fraction
#include "gfx/gfx.h"
#include "objectives.h"         // objectives_legacy_complete
#include "player_physics.h"
#include "raymath.h"
#include "render_primitives.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace {

// Enquanto existir, os desenhos do lote saem no referencial de `joint`.
struct InSocket {
    explicit InSocket(const anim::Joint& joint) {
        rlPushMatrix();
        rlMultMatrixf(MatrixToFloatV(anim::to_matrix(joint)).v);
    }
    ~InSocket() { rlPopMatrix(); }
    InSocket(const InSocket&) = delete;
    InSocket& operator=(const InSocket&) = delete;
};

Vec3 to_vec3(Vector3 v) { return {v.x, v.y, v.z}; }

// Caixa de cantos chanfrados, entregue quadrilátero a quadrilátero (os cantos são quadriláteros com dois
// vértices iguais). O chanfro dá a aresta que pega luz.
template <class Quad>
void box_quads(Vector3 center, float width, float height, float length, Quad quad) {
    const float half[3] = {0.5f*width, 0.5f*height, 0.5f*length};
    const float cut = std::min(0.30f*std::min({half[0], half[1], half[2]}), 0.055f);
    // Cada canto tem três vértices: um sobre a face de cada eixo.
    auto corner = [&](int face, const float (&sign)[3]) {
        float p[3];
        for (int k = 0; k < 3; ++k) p[k] = sign[k]*(half[k] - (k == face ? 0.0f : cut));
        return Vector3Add(center, {p[0], p[1], p[2]});
    };
    for (int a = 0; a < 3; ++a) {
        const int b = (a + 1)%3, d = (a + 2)%3;
        for (float sa : {-1.0f, 1.0f}) {
            float s[4][3];
            for (int n = 0; n < 4; ++n) {
                s[n][a] = sa;
                s[n][b] = n == 1 || n == 2 ? 1.0f : -1.0f;
                s[n][d] = n >= 2 ? 1.0f : -1.0f;
            }
            quad(corner(a, s[0]), corner(a, s[1]), corner(a, s[2]), corner(a, s[3]));           // face
            quad(corner(a, s[0]), corner(b, s[0]), corner(b, s[3]), corner(a, s[3]));           // arestas com b
            quad(corner(a, s[1]), corner(b, s[1]), corner(b, s[2]), corner(a, s[2]));
            if (a == 0) for (const auto& tip : s) quad(corner(0, tip), corner(1, tip), corner(2, tip), corner(2, tip));
        }
    }
}

// Cilindro facetado ao longo de Z, com as duas tampas.
template <class Quad>
void barrel_quads(float z0, float z1, float r0, float r1, float y, float turn, int sides, Quad quad) {
    for (int i = 0; i < sides; ++i) {
        const float a = turn*DEG2RAD + 2.0f*PI*(float)i/(float)sides, b = a + 2.0f*PI/(float)sides;
        auto rim = [y](float angle, float radius, float z) { return Vector3{radius*std::cos(angle), y + radius*std::sin(angle), z}; };
        const Vector3 near_a = rim(a, r0, z0), near_b = rim(b, r0, z0), far_a = rim(a, r1, z1), far_b = rim(b, r1, z1);
        quad(near_a, near_b, far_b, far_a);
        quad({0, y, z0}, {0, y, z0}, near_b, near_a);
        quad({0, y, z1}, {0, y, z1}, far_a, far_b);
    }
}

void emit(Vector3 a, Vector3 b, Vector3 c, Vector3 d) {
    for (Vector3 p : {a, b, c, d}) rlVertex3f(p.x, p.y, p.z);
}

// O que muda a cada quadro vai pelo lote...
void box(Vector3 center, float width, float height, float length, Vector3 color) {
    rlBegin(RL_QUADS);
    rlColor4f(color.x, color.y, color.z, 1.0f);
    box_quads(center, width, height, length, emit);
    rlEnd();
}

void barrel(float z0, float z1, float r0, float r1, float y, Vector3 color, float turn = 0.0f, int sides = 10) {
    rlBegin(RL_QUADS);
    rlColor4f(color.x, color.y, color.z, 1.0f);
    barrel_quads(z0, z1, r0, r1, y, turn, sides, emit);
    rlEnd();
}

// ...e o que não muda sobe uma vez para a placa: refazer a pistola inteira nos três passes custava 0,7 ms de
// CPU por quadro, mais que todo o resto do jogador.
class Solid {
public:
    // `key` diz qual versão da peça é esta: só remonta quando ela muda.
    bool begin(int key) {
        if (key == m_key) return false;
        unload();
        m_key = key;
        return true;
    }
    void box(Vector3 center, float width, float height, float length, Vector3 color) {
        box_quads(center, width, height, length, [&](Vector3 a, Vector3 b, Vector3 c, Vector3 d) { add(a, b, c, d, color); });
    }
    void barrel(float z0, float z1, float r0, float r1, float y, Vector3 color, int sides = 10) {
        barrel_quads(z0, z1, r0, r1, y, 0.0f, sides, [&](Vector3 a, Vector3 b, Vector3 c, Vector3 d) { add(a, b, c, d, color); });
    }
    void end() {
        m_mesh.vertexCount = (int)m_points.size();
        m_mesh.triangleCount = m_mesh.vertexCount/3;
        m_mesh.vertices = (float*)MemAlloc((unsigned)(m_points.size()*sizeof(Vector3)));
        // Zeradas, e não ausentes: a raylib cria a memória da coordenada de textura mesmo sem ela, e o lixo que
        // estiver lá vira brilho infinito em lit.fs. Normal zero pede ao shader a do plano da face.
        m_mesh.texcoords = (float*)MemAlloc((unsigned)(m_points.size()*sizeof(Vector2)));
        m_mesh.normals = (float*)MemAlloc((unsigned)(m_points.size()*sizeof(Vector3)));
        m_mesh.colors = (unsigned char*)MemAlloc((unsigned)(m_colors.size()*sizeof(Color)));
        std::memcpy(m_mesh.vertices, m_points.data(), m_points.size()*sizeof(Vector3));
        std::memcpy(m_mesh.colors, m_colors.data(), m_colors.size()*sizeof(Color));
        UploadMesh(&m_mesh, false);
        m_points = {};
        m_colors = {};
    }
    void draw(const anim::Joint& at) const {
        static Material material = LoadMaterialDefault();
        material.shader = gfx::mesh_shader();
        DrawMesh(m_mesh, material, anim::to_matrix(at));
        rlSetTexture(rlGetTextureIdDefault());          // DrawMesh solta a textura do lote
    }
    void unload() {
        if (m_mesh.vertexCount) UnloadMesh(m_mesh);
        m_mesh = {};
        m_key = -1;
    }

private:
    void add(Vector3 a, Vector3 b, Vector3 c, Vector3 d, Vector3 color) {
        for (Vector3 p : {a, b, c, a, c, d}) m_points.push_back(p);
        const Color tint = ColorFromNormalized({color.x, color.y, color.z, 1.0f});
        m_colors.insert(m_colors.end(), 6, tint);
    }
    std::vector<Vector3> m_points;
    std::vector<Color> m_colors;
    Mesh m_mesh{};
    int m_key = -1;
};

Solid s_pistol, s_tool;                     // na placa: não é estado de sessão

// Retângulo no plano do encaixe, um fio de cabelo à frente dele.
void panel(float x0, float x1, float y0, float y1, float z, Vector3 color) {
    rlColor4f(color.x, color.y, color.z, 1.0f);
    rlBegin(RL_QUADS);
    rlVertex3f(x0, y0, z); rlVertex3f(x1, y0, z); rlVertex3f(x1, y1, z); rlVertex3f(x0, y1, z);
    rlEnd();
}

// Língua de fogo: fita virada para a câmera, com o miolo opaco e as bordas sumindo.
void tongue(Vector3 from, Vector3 axis, float length, float width, Vector3 color, float alpha) {
    const Vector3 eye{g_camera.position.x, g_camera.position.y, g_camera.position.z};
    Vector3 side = Vector3CrossProduct(axis, Vector3Subtract(eye, from));
    if (Vector3Length(side) < 1e-4f) return;
    side = Vector3Normalize(side);
    constexpr int kSteps = 7;
    auto row = [&](int i, Vector3& center, float& half, float& a) {
        const float t = (float)i/(float)kSteps;
        center = Vector3Add(from, Vector3Scale(axis, length*t));
        half = width*(0.55f + 1.1f*t)*std::sqrt(1.0f - t*t*0.98f);     // abre ao sair do bocal e fecha em ponta
        a = alpha*(1.0f - t)*(1.0f - 0.4f*t);
    };
    rlBegin(RL_QUADS);
    for (int i = 0; i < kSteps; ++i) {
        Vector3 c0, c1;
        float h0, h1, a0, a1;
        row(i, c0, h0, a0);
        row(i + 1, c1, h1, a1);
        for (float s : {-1.0f, 1.0f}) {
            const Vector3 e0 = Vector3Add(c0, Vector3Scale(side, s*h0)), e1 = Vector3Add(c1, Vector3Scale(side, s*h1));
            rlColor4f(color.x, color.y, color.z, a0); rlVertex3f(c0.x, c0.y, c0.z);
            rlColor4f(color.x, color.y, color.z, 0.0f); rlVertex3f(e0.x, e0.y, e0.z); rlVertex3f(e1.x, e1.y, e1.z);
            rlColor4f(color.x, color.y, color.z, a1); rlVertex3f(c1.x, c1.y, c1.z);
        }
    }
    rlEnd();
}

void glow(Vector3 at, float radius, Vector3 color, float alpha, int segments = 14) {
    render_glow_disc_3d(to_vec3(at), radius, color.x, color.y, color.z, alpha, segments);
}

float tip_pulse() { return 0.65f + 0.35f*std::sin(g_player.anim_frame*6.0f); }

}  // namespace

namespace {

constexpr float kBarrelAxis = 0.075f;

// Ponto da pistola a partir do cabo: para a frente, para cima e para o lado.
Vector3 from_grip(float forward, float up, float side = 0.0f) { return {side, up + 0.055f, forward - 0.015f}; }

void build_pistol(bool mk2, bool mk3, bool legacy) {
    const auto G = from_grip;
    Solid& gun = s_pistol;

    // Cabo inclinado para trás e guarda-mato.
    gun.box(G(0.015f, -0.055f, 0), 0.040f, 0.115f, 0.056f, {0.16f, 0.17f, 0.20f});
    gun.box(G(-0.004f, -0.105f, 0), 0.043f, 0.050f, 0.060f, {0.13f, 0.14f, 0.16f});
    gun.box(G(0.075f, -0.075f, 0), 0.018f, 0.012f, 0.085f, {0.20f, 0.21f, 0.24f});
    gun.box(G(0.113f, -0.048f, 0), 0.018f, 0.060f, 0.012f, {0.20f, 0.21f, 0.24f});

    // Corpo, com placa clara de cada lado. Dourada com o trilho de legado completo (missão 13).
    gun.box(G(0.085f, 0.015f, 0), 0.072f, 0.080f, 0.19f, {0.26f, 0.28f, 0.32f});
    Vector3 plate{0.52f, 0.55f, 0.60f};
    if (mk2) plate = {0.40f, 0.72f, 0.80f};
    if (mk3) plate = {0.62f, 0.88f, 0.96f};
    if (legacy) plate = {0.86f, 0.72f, 0.30f};
    for (float side : {-1.0f, 1.0f}) gun.box(G(0.085f, 0.015f, 0.039f*side), 0.010f, 0.050f, 0.13f, plate);

    // Mira.
    gun.box(G(0.10f, 0.062f, 0), 0.030f, 0.018f, 0.11f, {0.20f, 0.21f, 0.24f});
    gun.box(G(0.055f, 0.084f, 0), 0.026f, 0.032f, 0.016f, {0.34f, 0.36f, 0.40f});
    gun.box(G(0.155f, 0.080f, 0), 0.010f, 0.026f, 0.016f, {0.34f, 0.36f, 0.40f});

    // Cano com anéis de refrigeração e bocal.
    gun.barrel(0.145f, 0.335f, 0.024f, 0.024f, kBarrelAxis, {0.22f, 0.24f, 0.27f});
    for (float z : {0.180f, 0.260f}) gun.barrel(z - 0.011f, z + 0.011f, 0.034f, 0.034f, kBarrelAxis, {0.44f, 0.47f, 0.52f});
    gun.barrel(0.310f, 0.350f, 0.030f, 0.033f, kBarrelAxis, {0.14f, 0.15f, 0.17f});
    gun.box(G(0.03f, 0.055f, 0), 0.050f, 0.026f, 0.085f, {0.10f, 0.11f, 0.13f});       // berço da célula
    if (mk2) gun.box(G(0.10f, 0.074f, 0), 0.044f, 0.010f, 0.15f, {0.30f, 0.33f, 0.38f});
    if (mk3) {
        for (float z : {0.210f, 0.290f}) gun.barrel(z - 0.008f, z + 0.008f, 0.032f, 0.032f, kBarrelAxis, {0.58f, 0.62f, 0.68f});
        gun.box(G(0.215f, -0.032f, 0), 0.042f, 0.034f, 0.13f, {0.12f, 0.13f, 0.15f});
    }
}

void build_tool() {
    const Vector3 dark{0.12f, 0.125f, 0.14f}, frame{0.30f, 0.315f, 0.34f}, paint{0.80f, 0.36f, 0.09f};
    s_tool.box({0.0f, 0.0f, 0.0f}, 0.040f, 0.120f, 0.052f, dark);               // punho
    s_tool.box({0.0f, 0.075f, -0.015f}, 0.078f, 0.070f, 0.190f, paint);         // motor
    s_tool.box({0.0f, 0.118f, -0.010f}, 0.040f, 0.020f, 0.150f, frame);
    s_tool.box({0.0f, 0.075f, -0.122f}, 0.060f, 0.052f, 0.030f, dark);
    s_tool.box({0.0f, 0.040f, 0.155f}, 0.056f, 0.060f, 0.170f, frame);          // corpo dianteiro
    s_tool.box({0.0f, -0.006f, 0.205f}, 0.034f, 0.036f, 0.100f, dark);          // apoio da mão esquerda
    s_tool.barrel(0.235f, 0.275f, 0.042f, 0.036f, 0.030f, dark);
    s_tool.barrel(0.275f, 0.390f, 0.030f, 0.006f, 0.030f, dark, 6);             // miolo da broca
}

}  // namespace

void unload_gear() {
    s_pistol.unload();
    s_tool.unload();
}

// Nível da arma (1..3, ver weapon_level em creatures.h): as peças mudam com ele, a ponta do cano não.
void draw_pistol(gfx::Pass pass, const anim::Joint& hand) {
    const int level = weapon_level();
    const bool mk2 = level >= 2, mk3 = level >= 3, legacy = objectives_legacy_complete();
    if (s_pistol.begin(2*level + (legacy ? 1 : 0))) {
        build_pistol(mk2, mk3, legacy);
        s_pistol.end();
    }
    s_pistol.draw(hand);
    if (pass == gfx::Pass::Shadow) return;

    // Célula de energia: a barra acesa encurta conforme a recarga.
    const InSocket local(hand);
    const gfx::Emissive bright;
    const float charge = 1.0f - clamp01(laser_cooldown_fraction()), lit = std::max(0.008f, 0.085f*charge);
    box(from_grip(0.03f - (0.085f - lit)*0.5f, 0.060f), 0.036f, 0.022f, lit, {0.30f, 0.92f, 1.0f});
    const float pulse = tip_pulse(), core = mk3 ? 0.026f : (mk2 ? 0.023f : 0.020f);
    const float red = mk3 ? 0.85f : (mk2 ? 0.55f : 0.35f);
    barrel(0.345f, 0.3535f, core, core, kBarrelAxis, {red*pulse, 0.92f*pulse, pulse});
    if (mk3) {
        box(from_grip(0.215f, -0.034f), 0.046f, 0.014f, 0.10f, {0.45f, 0.92f, 1.0f});
        // Pulso de energia correndo o cano em direção ao bocal.
        const float t = std::fmod(g_player.anim_frame*1.6f, 1.0f);
        barrel(0.155f + t*0.15f, 0.171f + t*0.15f, 0.027f, 0.027f, kBarrelAxis, {0.55f, 0.95f, 1.0f});
    }
}

void draw_pistol_glow(const anim::Joint& hand) {
    const int level = weapon_level();
    const bool legacy = objectives_legacy_complete();
    const Vector3 color = legacy ? Vector3{0.95f, 0.82f, 0.40f} : Vector3{level >= 3 ? 0.70f : 0.40f, 0.92f, 1.0f};
    const float radius[] = {0.075f, 0.098f, 0.125f}, alpha[] = {0.45f, 0.53f, 0.62f};
    const int i = std::clamp(level, 1, 3) - 1;
    glow(anim::transform(hand, kPistolMuzzle), radius[i], color, alpha[i]*tip_pulse(), 10);
}

void draw_tool(gfx::Pass pass, const anim::Joint& hand, float angle) {
    if (s_tool.begin(0)) {
        build_tool();
        s_tool.end();
    }
    s_tool.draw(hand);
    if (pass == gfx::Pass::Shadow) return;

    // Broca cônica em três coroas que giram ao contrário uma da outra.
    const InSocket local(hand);
    const float z[] = {0.275f, 0.318f, 0.356f, 0.395f}, r[] = {0.036f, 0.028f, 0.019f, 0.006f};
    for (int i = 0; i < 3; ++i)
        barrel(z[i], z[i + 1] - 0.006f, r[i], r[i + 1] + 0.004f, 0.030f, {0.52f, 0.54f, 0.57f}, i == 1 ? -angle : angle, 6);
    const gfx::Emissive bright;
    box({0.0f, 0.096f, 0.084f}, 0.044f, 0.012f, 0.020f, {1.0f, 0.62f, 0.18f});
}

// Feixe curto da broca até o bloco, com o ponto de corte em brasa.
void draw_tool_glow(const anim::Joint& hand, Vector3 hit, float power) {
    if (power <= 0.01f) return;
    const Vector3 tip = anim::transform(hand, kToolTip);
    render_beam_3d(to_vec3(tip), to_vec3(hit), 0.060f, 1.0f, 0.45f, 0.10f, 0.35f*power);
    render_beam_3d(to_vec3(tip), to_vec3(hit), 0.016f, 1.0f, 0.86f, 0.55f, 0.85f*power);
    glow(tip, 0.10f, {1.0f, 0.60f, 0.20f}, 0.55f*power);
    glow(hit, 0.17f + 0.10f*power, {1.0f, 0.55f, 0.16f}, 0.75f*power, 16);
}

void draw_fuel_gauge(const anim::Joint& socket, float fuel) {
    constexpr int kCells = 4;               // as mesmas quatro janelas que o modelo tem
    constexpr float kCell = 0.0326f, kGap = 0.0054f, kHalf = 0.012f;
    const InSocket local(socket);
    const bool low = fuel < 0.25f;
    const gfx::Emissive bright;
    for (int i = 0; i < kCells; ++i) {
        const float y = -0.0733f + (float)i*(kCell + kGap), level = clamp01(fuel*kCells - (float)i);
        panel(-kHalf, kHalf, y, y + kCell, 0.0010f, {0.03f, 0.10f, 0.12f});
        if (level > 0.02f)
            panel(-kHalf, kHalf, y, y + kCell*level, 0.0018f, low ? Vector3{1.0f, 0.45f, 0.12f} : Vector3{0.35f, 0.92f, 1.0f});
    }
}

void draw_status_light(const anim::Joint& lamp, bool fuel_ok, float pulse) {
    const InSocket local(lamp);
    const gfx::Emissive bright;
    const Vector3 color = Vector3Scale(fuel_ok ? Vector3{0.35f, 1.0f, 0.45f} : Vector3{1.0f, 0.16f, 0.10f}, pulse);
    barrel(0.0f, 0.0065f, 0.0105f, 0.0085f, 0.0f, color, 0.0f, 12);
}

void draw_headlamp_glow(const anim::Joint& lamp, float intensity) {
    // Só ofusca quem está na frente dela.
    const Vector3 eye{g_camera.position.x, g_camera.position.y, g_camera.position.z};
    const Vector3 out = Vector3RotateByQuaternion({0.0f, 0.0f, 1.0f}, lamp.rotation);
    const float facing = Vector3DotProduct(out, Vector3Normalize(Vector3Subtract(eye, lamp.position)));
    if (facing <= 0.0f) return;
    const Vector3 at = Vector3Add(lamp.position, Vector3Scale(out, 0.012f));
    glow(at, 0.030f + 0.045f*facing, {1.0f, 0.93f, 0.76f}, std::min(0.70f*intensity*facing, 1.0f));
}

namespace {

struct Flame {
    Vector3 from, axis;
    float time, flicker, power, heat;
};

Flame flame_at(const anim::Joint& nozzle, float phase, bool braking) {
    Flame f;
    f.axis = Vector3RotateByQuaternion({0.0f, 0.0f, 1.0f}, nozzle.rotation);
    f.from = Vector3Add(nozzle.position, Vector3Scale(f.axis, -0.015f));
    // Tremor em três compassos que não se repetem juntos; cada bocal num ponto diferente do ciclo.
    f.time = phase/15.0f + nozzle.position.x*3.0f;          // jetpack_flame_anim anda 15 por segundo
    f.flicker = 0.88f + 0.08f*std::sin(f.time*31.0f) + 0.06f*std::sin(f.time*47.3f + 1.3f) + 0.04f*std::sin(f.time*83.1f + 0.4f);
    // Rajada de pouso: chama bem maior e mais branca que a do voo, para dar para ver que está freando
    // (pedido do jogador).
    f.power = braking ? 1.8f : 1.0f;
    f.heat = braking ? 1.0f : 0.0f;
    return f;
}

}  // namespace

// Corpo da chama: cobre o que está atrás, senão some contra o branco do traje.
void draw_flame(const anim::Joint& nozzle, float phase, bool braking) {
    const Flame f = flame_at(nozzle, phase, braking);
    const float wide = std::sqrt(f.power), length = f.power*f.flicker;
    const gfx::Emissive bright(1.6f);
    tongue(f.from, f.axis, 0.66f*length, 0.066f*wide, {1.0f, 0.22f, 0.03f}, 0.75f);
    tongue(f.from, f.axis, 0.50f*length, 0.050f*wide, {1.0f, 0.50f + 0.2f*f.heat, 0.08f + 0.2f*f.heat}, 0.95f);
    tongue(f.from, f.axis, 0.30f*length, 0.034f*wide, {1.0f, 0.90f, 0.55f + 0.35f*f.heat}, 1.0f);
}

void draw_flame_glow(const anim::Joint& nozzle, float phase, bool braking) {
    const Flame f = flame_at(nozzle, phase, braking);
    glow(Vector3Add(f.from, Vector3Scale(f.axis, 0.03f)), 0.10f*f.power, {1.0f, 0.66f + 0.2f*f.heat, 0.26f + 0.3f*f.heat}, 0.9f*f.flicker);
    glow(Vector3Add(f.from, Vector3Scale(f.axis, 0.24f*f.power)), 0.34f*f.power, {1.0f, 0.42f, 0.10f}, 0.32f*f.flicker);

    // Fagulhas que caem mais longe que a chama.
    const int sparks = braking ? 8 : 4;
    for (int i = 0; i < sparks; ++i) {
        const float life = std::fmod(std::fabs(f.time)*2.1f + (float)i*0.37f, 1.0f);
        const float sway = 0.07f*f.power*life*std::sin((float)i*2.4f + f.time*9.0f);
        Vector3 at = Vector3Add(f.from, Vector3Scale(f.axis, (0.15f + 0.75f*life)*f.power));
        at = Vector3Add(at, {sway, 0.0f, 0.7f*sway*std::cos((float)i)});
        glow(at, 0.022f*std::sqrt(f.power), {1.0f, 0.62f, 0.18f}, 1.0f - life, 6);
    }
}
