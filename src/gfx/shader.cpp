#include "gfx/gfx.h"
#include "gfx/gl.h"
#include "gfx/internal.h"
#include "user_paths.h"

#include <fstream>
#include <iterator>
#include <sstream>

namespace gfx {
namespace {

// Junta o arquivo e os que ele inclui. Falso = arquivo ausente.
bool read_source(const std::string& name, std::string& out, int depth = 0) {
    std::ifstream file(std::string(GetApplicationDirectory()) + "assets/shaders/" + name);
    if (!file || depth > 8) {
        log_line("shader ausente: %s", name.c_str());
        return false;
    }
    for (std::string line; std::getline(file, line);) {
        const size_t open = line.rfind("#include", 0) == 0 ? line.find('"') : std::string::npos;
        if (open == std::string::npos) {
            out += line + '\n';
        } else if (!read_source(line.substr(open + 1, line.rfind('"') - open - 1), out, depth + 1)) {
            return false;
        }
    }
    return true;
}

unsigned compile(GLenum type, const char* name) {
    std::string source;
    if (!read_source(name, source)) return 0;
    const unsigned id = glCreateShader(type);
    const char* text = source.c_str();
    glShaderSource(id, 1, &text, nullptr);
    glCompileShader(id);
    int ok = 0;
    glGetShaderiv(id, GL_COMPILE_STATUS, &ok);
    if (ok) return id;
    char message[1024] = "";
    glGetShaderInfoLog(id, sizeof(message), nullptr, message);
    log_line("shader %s nao compilou: %s", name, message);
    glDeleteShader(id);
    return 0;
}

// Unidade fixa de cada textura do motor. As baixas são dos materiais da raylib (DrawMesh usa 0 a 11).
struct SamplerUnit { const char* name; int unit; };
constexpr SamplerUnit kSamplers[] = {
    {"sceneMap", 0}, {"sourceMap", 0}, {"imageMap", 0}, {"softMap", 0}, {"depthMap", 1}, {"aoMap", 2}, {"bloomMap", 3},
    {"shadowMap", kShadowUnit}, {"skyMap", kSkyUnit},
};

}  // namespace

Shader load_shader(const char* vertex, const char* fragment) {
    Shader shader{};
    const unsigned vs = compile(GL_VERTEX_SHADER, vertex), fs = compile(GL_FRAGMENT_SHADER, fragment);
    if (vs && fs) shader.id = rlLoadShaderProgram(vs, fs);
    if (vs && fs && !shader.id) log_line("shaders %s e %s nao se ligaram", vertex, fragment);
    if (vs) glDeleteShader(vs);
    if (fs) glDeleteShader(fs);
    if (!shader.id) return shader;

    const unsigned block = glGetUniformBlockIndex(shader.id, "Frame");
    if (block != GL_INVALID_INDEX) glUniformBlockBinding(shader.id, block, kFrameBinding);
    glUseProgram(shader.id);
    for (const SamplerUnit& sampler : kSamplers) {
        const int location = glGetUniformLocation(shader.id, sampler.name);
        if (location >= 0) glUniform1i(location, sampler.unit);
    }
    glUseProgram(0);

    // Os nomes que a raylib procura; MemAlloc porque quem libera é UnloadShader.
    shader.locs = (int*)MemAlloc(RL_MAX_SHADER_LOCATIONS * sizeof(int));
    std::fill(shader.locs, shader.locs + RL_MAX_SHADER_LOCATIONS, -1);
    shader.locs[SHADER_LOC_VERTEX_POSITION] = rlGetLocationAttrib(shader.id, "vertexPosition");
    shader.locs[SHADER_LOC_VERTEX_TEXCOORD01] = rlGetLocationAttrib(shader.id, "vertexTexCoord");
    shader.locs[SHADER_LOC_VERTEX_TEXCOORD02] = rlGetLocationAttrib(shader.id, "vertexTexCoord2");
    shader.locs[SHADER_LOC_VERTEX_NORMAL] = rlGetLocationAttrib(shader.id, "vertexNormal");
    shader.locs[SHADER_LOC_VERTEX_TANGENT] = rlGetLocationAttrib(shader.id, "vertexTangent");
    shader.locs[SHADER_LOC_VERTEX_COLOR] = rlGetLocationAttrib(shader.id, "vertexColor");
    shader.locs[SHADER_LOC_MATRIX_MVP] = rlGetLocationUniform(shader.id, "mvp");
    shader.locs[SHADER_LOC_MATRIX_MODEL] = rlGetLocationUniform(shader.id, "matModel");
    shader.locs[SHADER_LOC_MATRIX_NORMAL] = rlGetLocationUniform(shader.id, "matNormal");
    shader.locs[SHADER_LOC_COLOR_DIFFUSE] = rlGetLocationUniform(shader.id, "colDiffuse");
    shader.locs[SHADER_LOC_MAP_DIFFUSE] = rlGetLocationUniform(shader.id, "texture0");
    return shader;
}

}  // namespace gfx
