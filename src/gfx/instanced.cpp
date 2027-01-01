#include "gfx/instanced.h"

#include "gfx/gl.h"
#include "raymath.h"
#include "user_paths.h"

#include <algorithm>
#include <cstddef>

namespace gfx {
namespace {

// Um programa por passe, comum a todos os modelos. `plain` atende o caminho simples do motor.
struct Program {
    Shader shader{};
    int mvp = -1, origin = -1, bones = -1, cut = -1;
};
Program s_lit, s_shadow, s_plain;
unsigned s_instances = 0;                   // memória das cópias, regravada a cada lote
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
        p.cut = glGetUniformLocation(p.shader.id, "uCut");
        return p;
    };
    s_lit = load("prop.vs", "prop.fs");
    s_shadow = load("prop_shadow.vs", "shadow.fs");
    s_plain = load("prop_plain.vs", "skinned_plain.fs");
}

unsigned instance_buffer() {
    if (!s_instances) glGenBuffers(1, &s_instances);
    return s_instances;
}

}  // namespace

bool InstancedModel::load(const char* name) {
    unload();
    ModelData data;
    std::string error;
    if (!read_model(exe_dir() + "assets/models/" + name + ".glb", data, error)) {
        log_line("modelo %s nao carregou: %s", name, error.c_str());
        return false;
    }
    m_skeleton = std::move(data.skeleton);

    Vector3 lo = data.levels[0].vertices[0].position, hi = lo;
    for (const ModelVertex& v : data.levels[0].vertices) {
        lo = Vector3Min(lo, v.position);
        hi = Vector3Max(hi, v.position);
    }
    m_center = Vector3Scale(Vector3Add(lo, hi), 0.5f);
    m_radius = 0.5f*Vector3Distance(lo, hi);

    for (const ModelData::Level& source : data.levels) {
        Level level;
        level.index_count = (int)source.indices.size();
        glGenVertexArrays(1, &level.vertex_array);
        glGenBuffers(2, level.buffers);
        glBindVertexArray(level.vertex_array);
        glBindBuffer(GL_ARRAY_BUFFER, level.buffers[0]);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(source.vertices.size()*sizeof(ModelVertex)), source.vertices.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, level.buffers[1]);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(source.indices.size()*sizeof(uint32_t)), source.indices.data(), GL_STATIC_DRAW);
        // Mesma ordem dos `layout(location)` de assets/shaders/prop.glsl.
        auto attribute = [](int location, int size, GLenum type, bool normalized, size_t stride, size_t offset) {
            glEnableVertexAttribArray(location);
            glVertexAttribPointer(location, size, type, normalized, (GLsizei)stride, (const void*)offset);
        };
        attribute(0, 3, GL_FLOAT, false, sizeof(ModelVertex), offsetof(ModelVertex, position));
        attribute(1, 3, GL_FLOAT, false, sizeof(ModelVertex), offsetof(ModelVertex, normal));
        attribute(2, 2, GL_FLOAT, false, sizeof(ModelVertex), offsetof(ModelVertex, material));
        attribute(3, 4, GL_UNSIGNED_BYTE, true, sizeof(ModelVertex), offsetof(ModelVertex, color));
        attribute(4, 4, GL_UNSIGNED_BYTE, false, sizeof(ModelVertex), offsetof(ModelVertex, bones));
        glBindBuffer(GL_ARRAY_BUFFER, instance_buffer());
        for (int i = 0; i < 4; ++i) {
            attribute(6 + i, 4, GL_FLOAT, false, sizeof(ModelInstance), i*sizeof(Vector4));
            glVertexAttribDivisor(6 + i, 1);
        }
        glBindVertexArray(0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
        m_levels.push_back(level);
    }
    return true;
}

void InstancedModel::unload() {
    for (Level& level : m_levels) {
        glDeleteVertexArrays(1, &level.vertex_array);
        glDeleteBuffers(2, level.buffers);
    }
    m_levels.clear();
    m_skeleton = {};
}

void InstancedModel::draw(Pass pass, Vector3 origin, const ModelInstance* instances, int count, const anim::Joint* bones, int level,
                          float cut) const {
    if (!ready() || count <= 0) return;
    load_programs();
    const bool simple = mesh_shader().id == rlGetShaderIdDefault();
    const Program& program = simple ? s_plain : (pass == Pass::Shadow ? s_shadow : s_lit);
    if (!program.shader.id) return;

    Vector4 rows[3*anim::kMaxBones];
    const int bone_count = m_skeleton.count();
    for (int i = 0; i < bone_count; ++i) {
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
    glUniform4fv(program.bones, 3*bone_count, &rows[0].x);
    glUniform1f(program.cut, cut);

    const Level& mesh = m_levels[(size_t)std::clamp(level, 0, levels() - 1)];
    glBindVertexArray(mesh.vertex_array);
    glBindBuffer(GL_ARRAY_BUFFER, s_instances);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(count*sizeof(ModelInstance)), instances, GL_STREAM_DRAW);
    // As peças são sólidos fechados: a face de trás nunca aparece, e de dentro da peça a câmera vê através dela.
    // Cortada, a peça mostra o avesso.
    const bool culling = glIsEnabled(GL_CULL_FACE) == GL_TRUE, open = cut < kWhole;
    if (open) glEnable(GL_CLIP_DISTANCE0);
    if (culling == open) (open ? glDisable : glEnable)(GL_CULL_FACE);
    glDrawElementsInstanced(GL_TRIANGLES, mesh.index_count, GL_UNSIGNED_INT, nullptr, count);
    if (culling == open) (open ? glEnable : glDisable)(GL_CULL_FACE);
    if (open) glDisable(GL_CLIP_DISTANCE0);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glUseProgram(0);
}

void shutdown_instanced_models() {
    for (Program* program : {&s_lit, &s_shadow, &s_plain}) {
        if (program->shader.id) UnloadShader(program->shader);
        *program = {};
    }
    if (s_instances) glDeleteBuffers(1, &s_instances);
    s_instances = 0;
    s_attempted = false;
}

}  // namespace gfx
