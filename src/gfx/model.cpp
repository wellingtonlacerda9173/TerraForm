#include "gfx/model.h"

#include "external/cgltf.h"         // a implementação já vem compilada na raylib
#include "gfx/gl.h"
#include "raymath.h"
#include "user_paths.h"

#include <cstddef>
#include <memory>

namespace gfx {
namespace {

struct Document {
    cgltf_data* data = nullptr;
    ~Document() { if (data) cgltf_free(data); }
};

anim::Joint local_joint(const cgltf_node& node) {
    const float* q = node.rotation;
    const float* t = node.translation;
    return {node.has_rotation ? QuaternionNormalize({q[0], q[1], q[2], q[3]}) : Quaternion{0, 0, 0, 1},
            node.has_translation ? Vector3{t[0], t[1], t[2]} : Vector3{}};
}

int joint_index(const cgltf_skin& skin, const cgltf_node* node) {
    for (cgltf_size i = 0; i < skin.joints_count; ++i)
        if (skin.joints[i] == node) return (int)i;
    return -1;
}

bool read_skeleton(const cgltf_data& data, anim::Skeleton& out, std::string& error) {
    if (data.skins_count != 1) { error = "precisa de exatamente um esqueleto"; return false; }
    const cgltf_skin& skin = data.skins[0];
    if (skin.joints_count == 0 || skin.joints_count > anim::kMaxBones) { error = "ossos demais"; return false; }
    if (!skin.inverse_bind_matrices) { error = "faltam as matrizes de repouso"; return false; }

    out.rest.count = (int)skin.joints_count;
    for (int i = 0; i < out.rest.count; ++i) {
        const cgltf_node& node = *skin.joints[i];
        const int parent = joint_index(skin, node.parent);
        if (parent >= i) { error = "osso antes do pai"; return false; }
        out.names.emplace_back(node.name ? node.name : "");
        out.parents.push_back(parent);
        out.rest.local[i] = local_joint(node);

        float m[16];
        cgltf_accessor_read_float(skin.inverse_bind_matrices, i, m, 16);
        const Matrix inverse_bind{m[0], m[4], m[8], m[12], m[1], m[5], m[9], m[13],
                                  m[2], m[6], m[10], m[14], m[3], m[7], m[11], m[15]};
        out.inverse_bind.push_back({QuaternionNormalize(QuaternionFromMatrix(inverse_bind)), {m[12], m[13], m[14]}});
    }
    // Encaixe: nó sem malha pendurado num osso.
    for (cgltf_size i = 0; i < data.nodes_count; ++i) {
        const cgltf_node& node = data.nodes[i];
        const int bone = joint_index(skin, node.parent);
        if (bone >= 0 && joint_index(skin, &node) < 0 && node.name) out.sockets.push_back({node.name, bone, local_joint(node)});
    }
    return true;
}

bool read_level(const cgltf_mesh& mesh, ModelData::Level& out, std::string& error) {
    if (mesh.primitives_count != 1 || !mesh.primitives[0].indices) { error = "malha fora do formato"; return false; }
    const cgltf_primitive& primitive = mesh.primitives[0];
    const cgltf_accessor *position = nullptr, *normal = nullptr, *uv = nullptr, *color = nullptr, *joints = nullptr,
                         *weights = nullptr;
    for (cgltf_size i = 0; i < primitive.attributes_count; ++i) {
        const cgltf_attribute& a = primitive.attributes[i];
        if (a.index != 0) continue;
        if (a.type == cgltf_attribute_type_position) position = a.data;
        else if (a.type == cgltf_attribute_type_normal) normal = a.data;
        else if (a.type == cgltf_attribute_type_texcoord) uv = a.data;
        else if (a.type == cgltf_attribute_type_color) color = a.data;
        else if (a.type == cgltf_attribute_type_joints) joints = a.data;
        else if (a.type == cgltf_attribute_type_weights) weights = a.data;
    }
    if (!position || !normal || !uv || !color || !joints || !weights) { error = "falta atributo na malha"; return false; }

    out.vertices.resize(position->count);
    for (cgltf_size i = 0; i < position->count; ++i) {
        ModelVertex& v = out.vertices[i];
        float c[4] = {1, 1, 1, 1}, w[4] = {}, t[2] = {};
        cgltf_uint j[4] = {};
        cgltf_accessor_read_float(position, i, &v.position.x, 3);
        cgltf_accessor_read_float(normal, i, &v.normal.x, 3);
        cgltf_accessor_read_float(uv, i, t, 2);
        cgltf_accessor_read_float(color, i, c, 4);
        cgltf_accessor_read_float(weights, i, w, 4);
        cgltf_accessor_read_uint(joints, i, j, 4);
        v.material = t[0];
        v.wear = t[1];
        // Os pesos somam exatamente 255: a sobra do arredondamento vai para o maior.
        int left = 255, strongest = 0;
        for (int k = 0; k < 4; ++k) {
            v.color[k] = (uint8_t)std::lround(std::clamp(c[k], 0.0f, 1.0f)*255.0f);
            v.bones[k] = (uint8_t)std::min<cgltf_uint>(j[k], anim::kMaxBones - 1);
            v.weights[k] = (uint8_t)std::lround(std::clamp(w[k], 0.0f, 1.0f)*255.0f);
            left -= v.weights[k];
            if (w[k] > w[strongest]) strongest = k;
        }
        v.weights[strongest] = (uint8_t)(v.weights[strongest] + left);
    }
    out.indices.resize(primitive.indices->count);
    for (cgltf_size i = 0; i < primitive.indices->count; ++i)
        out.indices[i] = (uint32_t)cgltf_accessor_read_index(primitive.indices, i);
    return true;
}

// Um programa por passe, comum a todos os modelos. `plain` atende o caminho simples do motor.
struct Program {
    Shader shader{};
    int mvp = -1, origin = -1, bones = -1, look = -1;
};
Program s_lit, s_shadow, s_plain;
bool s_attempted = false;

void load_programs() {
    if (s_attempted) return;
    s_attempted = true;
    auto load = [](const char* vertex, const char* fragment) {
        Program p;
        p.shader = load_shader(vertex, fragment);
        if (!p.shader.id) return p;
        p.mvp = glGetUniformLocation(p.shader.id, "mvp");
        p.origin = glGetUniformLocation(p.shader.id, "uOrigin");
        p.bones = glGetUniformLocation(p.shader.id, "uBones");
        p.look = glGetUniformLocation(p.shader.id, "uLook");
        return p;
    };
    s_lit = load("skinned.vs", "character.fs");
    s_shadow = load("skinned_shadow.vs", "shadow.fs");
    s_plain = load("skinned_plain.vs", "skinned_plain.fs");
}

}  // namespace

bool read_model(const std::string& path, ModelData& out, std::string& error) {
    cgltf_options options{};
    Document document;
    if (cgltf_parse_file(&options, path.c_str(), &document.data) != cgltf_result_success ||
        cgltf_load_buffers(&options, document.data, path.c_str()) != cgltf_result_success ||
        cgltf_validate(document.data) != cgltf_result_success) {
        error = "arquivo ausente ou invalido";
        return false;
    }
    if (!read_skeleton(*document.data, out.skeleton, error)) return false;
    for (int level = 0;; ++level) {
        const std::string name = "lod" + std::to_string(level);
        const cgltf_mesh* mesh = nullptr;
        for (cgltf_size i = 0; i < document.data->meshes_count; ++i)
            if (document.data->meshes[i].name && name == document.data->meshes[i].name) mesh = &document.data->meshes[i];
        if (!mesh) break;
        out.levels.emplace_back();
        if (!read_level(*mesh, out.levels.back(), error)) return false;
    }
    if (out.levels.empty()) error = "sem malha lod0";
    return !out.levels.empty();
}

bool Model::load(const char* name) {
    unload();
    ModelData data;
    std::string error;
    if (!read_model(exe_dir() + "assets/models/" + name + ".glb", data, error)) {
        log_line("modelo %s nao carregou: %s", name, error.c_str());
        return false;
    }
    m_skeleton = std::move(data.skeleton);
    for (const ModelData::Level& source : data.levels) {
        Level level;
        level.index_count = (int)source.indices.size();
        glGenVertexArrays(1, &level.vertex_array);
        glGenBuffers(2, level.buffers);
        glBindVertexArray(level.vertex_array);
        glBindBuffer(GL_ARRAY_BUFFER, level.buffers[0]);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(source.vertices.size()*sizeof(ModelVertex)), source.vertices.data(),
                     GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, level.buffers[1]);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(source.indices.size()*sizeof(uint32_t)),
                     source.indices.data(), GL_STATIC_DRAW);
        // Mesma ordem dos `layout(location)` de assets/shaders/skinned.glsl.
        auto attribute = [](int location, int size, GLenum type, bool normalized, size_t offset) {
            glEnableVertexAttribArray(location);
            glVertexAttribPointer(location, size, type, normalized, sizeof(ModelVertex), (const void*)offset);
        };
        attribute(0, 3, GL_FLOAT, false, offsetof(ModelVertex, position));
        attribute(1, 3, GL_FLOAT, false, offsetof(ModelVertex, normal));
        attribute(2, 2, GL_FLOAT, false, offsetof(ModelVertex, material));
        attribute(3, 4, GL_UNSIGNED_BYTE, true, offsetof(ModelVertex, color));
        attribute(4, 4, GL_UNSIGNED_BYTE, false, offsetof(ModelVertex, bones));
        attribute(5, 4, GL_UNSIGNED_BYTE, true, offsetof(ModelVertex, weights));
        glBindVertexArray(0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
        m_levels.push_back(level);
    }
    return true;
}

void Model::unload() {
    for (Level& level : m_levels) {
        glDeleteVertexArrays(1, &level.vertex_array);
        glDeleteBuffers(2, level.buffers);
    }
    m_levels.clear();
    m_skeleton = {};
}

void Model::draw(Pass pass, Vector3 origin, const anim::Joint* bones, const ModelLook& look, int level) const {
    if (!ready() || pass == Pass::Transparent) return;
    load_programs();
    const bool simple = mesh_shader().id == rlGetShaderIdDefault();
    const Program& program = simple ? s_plain : (pass == Pass::Shadow ? s_shadow : s_lit);
    if (!program.shader.id) return;

    // Cada osso em 3 linhas de matriz: é o que o shader lê.
    Vector4 rows[3*anim::kMaxBones];
    const int count = m_skeleton.count();
    for (int i = 0; i < count; ++i) {
        const Matrix m = anim::to_matrix(bones[i]*m_skeleton.inverse_bind[i]);
        rows[3*i] = {m.m0, m.m4, m.m8, m.m12};
        rows[3*i + 1] = {m.m1, m.m5, m.m9, m.m13};
        rows[3*i + 2] = {m.m2, m.m6, m.m10, m.m14};
    }
    const Matrix mvp = MatrixMultiply(MatrixMultiply(MatrixTranslate(origin.x, origin.y, origin.z), rlGetMatrixModelview()),
                                      rlGetMatrixProjection());
    rlDrawRenderBatchActive();
    glUseProgram(program.shader.id);
    glUniformMatrix4fv(program.mvp, 1, GL_FALSE, MatrixToFloatV(mvp).v);
    glUniform3f(program.origin, origin.x, origin.y, origin.z);
    glUniform4fv(program.bones, 3*count, &rows[0].x);
    if (program.look >= 0) glUniform4f(program.look, look.dust, look.frost, look.scorch, look.glow);
    const Level& mesh = m_levels[(size_t)std::clamp(level, 0, levels() - 1)];
    glBindVertexArray(mesh.vertex_array);
    glDrawElements(GL_TRIANGLES, mesh.index_count, GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
    glUseProgram(0);
}

void shutdown_models() {
    for (Program* program : {&s_lit, &s_shadow, &s_plain}) {
        if (program->shader.id) UnloadShader(program->shader);
        *program = {};
    }
    s_attempted = false;
}

}  // namespace gfx
