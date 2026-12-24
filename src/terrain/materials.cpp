#include "terrain/materials.h"

#include "gfx/gl.h"
#include "math_core.h"
#include "user_paths.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

namespace terrain {
namespace {

// Ordem das camadas dos atlas, igual à das constantes em assets/shaders/terrain.fs.
const char* const kLayers[] = {
    "terrain/regolith", "terrain/sand", "terrain/dirt", "terrain/rock", "terrain/gravel", "terrain/basalt", "terrain/snow",
    "terrain/ice", "terrain/grass", "terrain/mud", "build/concrete", "build/panel_dark", "build/panel_white",
};
constexpr int kLayerCount = (int)std::size(kLayers);
constexpr int kLayerSize = 1024, kNoiseSize = 512, kWaveSize = 256;

// De extensões que a glad da raylib não declara; toda placa de OpenGL 3.3 em uso tem.
constexpr unsigned kMaxAnisotropy = 0x84FE, kSrgbDxt1 = 0x8C4C, kDxt5 = 0x83F3;

uint32_t hash(uint32_t x, uint32_t y, uint32_t seed) {
    uint32_t h = x*374761393u ^ y*668265263u ^ seed*2246822519u;
    h = (h ^ h >> 13)*1274126177u;
    return h ^ h >> 16;
}
float unit(uint32_t h) { return (float)(h & 0xFFFFFFu)/(float)0x1000000u; }

// Ruído de valor em oitavas que emenda nas bordas. `cells`: células por lado na primeira oitava.
std::vector<float> octaves(int cells, int count, uint32_t seed) {
    std::vector<float> out((size_t)(kNoiseSize*kNoiseSize), 0.0f);
    float gain = 1.0f;
    for (int octave = 0; octave < count; ++octave, cells *= 2, gain *= 0.55f) {
        for (int y = 0; y < kNoiseSize; ++y) {
            const float v = (float)(y*cells)/(float)kNoiseSize;
            const int y0 = (int)v;
            const float fy = smoothstep01(0.0f, 1.0f, v - (float)y0);
            for (int x = 0; x < kNoiseSize; ++x) {
                const float u = (float)(x*cells)/(float)kNoiseSize;
                const int x0 = (int)u;
                const float fx = smoothstep01(0.0f, 1.0f, u - (float)x0);
                auto at = [&](int dx, int dy) { return unit(hash((uint32_t)((x0 + dx)%cells), (uint32_t)((y0 + dy)%cells), seed + (uint32_t)octave)); };
                const float low = at(0, 0)*(1.0f - fx) + at(1, 0)*fx, high = at(0, 1)*(1.0f - fx) + at(1, 1)*fx;
                out[(size_t)(y*kNoiseSize + x)] += gain*(low*(1.0f - fy) + high*fy);
            }
        }
    }
    // Média 0,5 e desvio 0,2: os limiares dos shaders contam com isso.
    double sum = 0.0, squares = 0.0;
    for (const float v : out) { sum += v; squares += (double)v*v; }
    const float mean = (float)(sum/(double)out.size()), deviation = (float)std::sqrt(squares/(double)out.size() - (double)mean*mean);
    for (float& v : out) v = std::clamp(0.5f + 0.2f*(v - mean)/deviation, 0.0f, 1.0f);
    return out;
}

// Distância até a divisa entre placas irregulares: rachadura de gelo e de crosta de lava.
std::vector<float> plates(int cells, uint32_t seed) {
    std::vector<float> out((size_t)(kNoiseSize*kNoiseSize));
    for (int y = 0; y < kNoiseSize; ++y) {
        for (int x = 0; x < kNoiseSize; ++x) {
            const float u = (float)(x*cells)/(float)kNoiseSize, v = (float)(y*cells)/(float)kNoiseSize;
            float first = 9.0f, second = 9.0f;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    const int cx = (int)u + dx, cy = (int)v + dy;
                    const uint32_t wx = (uint32_t)((cx + cells)%cells), wy = (uint32_t)((cy + cells)%cells);
                    const float away = std::hypot((float)cx + unit(hash(wx, wy, seed)) - u, (float)cy + unit(hash(wx, wy, seed + 1)) - v);
                    if (away < first) { second = first; first = away; }
                    else if (away < second) second = away;
                }
            }
            out[(size_t)(y*kNoiseSize + x)] = std::min(second - first, 1.0f);
        }
    }
    return out;
}

unsigned make_texture(int size, const std::vector<uint8_t>& pixels) {
    unsigned id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glBindTexture(GL_TEXTURE_2D, 0);
    return id;
}

unsigned make_noise() {
    const std::vector<float> channels[4] = {octaves(4, 6, 11), octaves(4, 6, 29), octaves(16, 5, 47), plates(9, 71)};
    std::vector<uint8_t> pixels((size_t)(kNoiseSize*kNoiseSize)*4);
    for (size_t i = 0; i < pixels.size(); ++i) pixels[i] = (uint8_t)std::lround(channels[i%4][i/4]*255.0f);
    return make_texture(kNoiseSize, pixels);
}

// Soma de ondas com número inteiro de cristas por lado: emenda nas bordas.
unsigned make_waves() {
    struct Wave { float kx, ky, phase, height; };
    std::vector<Wave> waves;
    for (uint32_t i = 0; i < 26; ++i) {
        const float angle = 2.0f*kPi*unit(hash(i, 1, 5)), pace = 2.0f + 11.0f*unit(hash(i, 2, 5));
        const float kx = std::round(std::cos(angle)*pace), ky = std::round(std::sin(angle)*pace);
        waves.push_back({kx, ky, 2.0f*kPi*unit(hash(i, 3, 5)), 1.0f/(1.5f + std::hypot(kx, ky))});
    }
    std::vector<float> field((size_t)(kWaveSize*kWaveSize)*3, 0.0f);
    float steepest = 1e-6f, highest = 1e-6f;
    for (int y = 0; y < kWaveSize; ++y) {
        for (int x = 0; x < kWaveSize; ++x) {
            float* out = &field[(size_t)(y*kWaveSize + x)*3];
            for (const Wave& w : waves) {
                const float at = 2.0f*kPi*(w.kx*(float)x + w.ky*(float)y)/(float)kWaveSize + w.phase;
                out[0] += w.height*w.kx*std::cos(at);
                out[1] += w.height*w.ky*std::cos(at);
                out[2] += w.height*std::sin(at);
            }
            steepest = std::max({steepest, std::fabs(out[0]), std::fabs(out[1])});
            highest = std::max(highest, std::fabs(out[2]));
        }
    }
    std::vector<uint8_t> pixels((size_t)(kWaveSize*kWaveSize)*4, 255);
    for (size_t i = 0; i < pixels.size(); ++i)
        if (i%4 != 3) pixels[i] = (uint8_t)std::lround(127.5f + 127.5f*field[i/4*3 + i%4]/(i%4 == 2 ? highest : steepest));
    return make_texture(kWaveSize, pixels);
}

// O mesmo atlas em blocos comprimidos, com os níveis já prontos. Em placa que divide a memória com o
// processador, ler menos bytes é o que mais barateia o solo. Sem o formato, fica como estava.
unsigned compress_atlas(unsigned source, unsigned format) {
    std::vector<uint8_t> pixels((size_t)kLayerSize*kLayerSize*kLayerCount*4);
    while (glGetError() != GL_NO_ERROR) {}
    unsigned id = 0;
    glGenTextures(1, &id);
    int mip = 0;
    for (int size = kLayerSize; size > 0; size /= 2, ++mip) {
        glBindTexture(GL_TEXTURE_2D_ARRAY, source);
        glGetTexImage(GL_TEXTURE_2D_ARRAY, mip, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        // O bloco DXT5 guarda o alfa à parte e com mais precisão: é onde vai o x da normal.
        if (format == kDxt5)
            for (size_t i = 0; i < (size_t)size*size*kLayerCount*4; i += 4) std::swap(pixels[i], pixels[i + 3]);
        glBindTexture(GL_TEXTURE_2D_ARRAY, id);
        glTexImage3D(GL_TEXTURE_2D_ARRAY, mip, (int)format, size, size, kLayerCount, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    }
    int compressed = 0;
    glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_COMPRESSED, &compressed);
    const bool worked = glGetError() == GL_NO_ERROR && compressed;
    if (!worked) log_line("formato comprimido 0x%X recusado: materiais do solo ficam por extenso", format);
    if (worked && format == kDxt5) {
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_SWIZZLE_R, GL_ALPHA);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_SWIZZLE_A, GL_RED);
    }
    glDeleteTextures(1, worked ? &source : &id);
    return worked ? id : source;
}

unsigned make_atlas(const std::vector<Image>& images, bool color) {
    unsigned id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D_ARRAY, id);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, color ? GL_SRGB8_ALPHA8 : GL_RGBA8, kLayerSize, kLayerSize, kLayerCount, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, nullptr);
    for (int layer = 0; layer < kLayerCount; ++layer)
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, layer, kLayerSize, kLayerSize, 1, GL_RGBA, GL_UNSIGNED_BYTE, images[(size_t)layer].data);
    glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    id = compress_atlas(id, color ? kSrgbDxt1 : kDxt5);
    glBindTexture(GL_TEXTURE_2D_ARRAY, id);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    // Chão visto rente: sem isto a cor vira borrão. No relevo a diferença não se nota, e custaria o dobro.
    if (color) glTexParameterf(GL_TEXTURE_2D_ARRAY, kMaxAnisotropy, 2.0f);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    return id;
}

}  // namespace

bool Materials::load() {
    if (albedo) return true;
    std::vector<Image> colors((size_t)kLayerCount), reliefs((size_t)kLayerCount);
    // Descompactar é quase todo o custo: uma thread por par de imagens.
    std::vector<std::thread> readers;
    for (int i = 0; i < kLayerCount; ++i) {
        readers.emplace_back([i, &colors, &reliefs] {
            const std::string base = exe_dir() + "assets/textures/" + kLayers[i];
            const std::pair<Image*, std::string> files[] = {{&colors[(size_t)i], base + "_albedo.jpg"}, {&reliefs[(size_t)i], base + "_nrh.png"}};
            for (const auto& [image, path] : files) {
                *image = LoadImage(path.c_str());
                if (image->data) ImageFormat(image, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
            }
        });
    }
    for (std::thread& reader : readers) reader.join();

    bool complete = true;
    for (const auto* images : {&colors, &reliefs}) {
        for (int i = 0; i < kLayerCount; ++i) {
            const Image& image = (*images)[(size_t)i];
            if (image.data && image.width == kLayerSize && image.height == kLayerSize) continue;
            log_line("material do terreno ausente ou fora do tamanho: %s", kLayers[i]);
            complete = false;
        }
    }
    if (complete) {
        albedo = make_atlas(colors, true);
        relief = make_atlas(reliefs, false);
        noise = make_noise();
        wave = make_waves();
    }
    for (auto* images : {&colors, &reliefs})
        for (Image& image : *images) UnloadImage(image);
    return complete;
}

void Materials::unload() {
    const unsigned textures[] = {albedo, relief, noise, wave};
    glDeleteTextures((int)std::size(textures), textures);
    *this = {};
}

size_t Materials::bytes() const {
    if (!albedo) return 0;
    size_t atlas = 0;
    for (const unsigned id : {albedo, relief}) {
        int compressed = 0, level = 0;
        glBindTexture(GL_TEXTURE_2D_ARRAY, id);
        glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_COMPRESSED, &compressed);
        if (compressed) glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_COMPRESSED_IMAGE_SIZE, &level);
        atlas += compressed ? (size_t)level : (size_t)kLayerSize*kLayerSize*kLayerCount*4;
    }
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    return (atlas + ((size_t)kNoiseSize*kNoiseSize + (size_t)kWaveSize*kWaveSize)*4)*4/3;
}

void Materials::bind() const {
    glActiveTexture(GL_TEXTURE0 + kAlbedoUnit);
    glBindTexture(GL_TEXTURE_2D_ARRAY, albedo);
    glActiveTexture(GL_TEXTURE0 + kReliefUnit);
    glBindTexture(GL_TEXTURE_2D_ARRAY, relief);
    glActiveTexture(GL_TEXTURE0 + kNoiseUnit);
    glBindTexture(GL_TEXTURE_2D, noise);
    glActiveTexture(GL_TEXTURE0 + kWaveUnit);
    glBindTexture(GL_TEXTURE_2D, wave);
    glActiveTexture(GL_TEXTURE0);
}

void Program::load(const char* vertex, const char* fragment) {
    shader = gfx::load_shader(vertex, fragment);
    if (!shader.id) return;
    glUseProgram(shader.id);
    const struct { const char* name; int unit; } samplers[] = {
        {"albedoMap", kAlbedoUnit}, {"reliefMap", kReliefUnit}, {"noiseMap", kNoiseUnit}, {"waveMap", kWaveUnit},
        {"surfaceMap", kSurfaceUnit}, {"soilMapA", kSoilAUnit}, {"soilMapB", kSoilBUnit}, {"floorMap", kFloorUnit},
        {"stoneColor", kStoneColorUnit}, {"stoneNormal", kStoneNormalUnit},
    };
    for (const auto& sampler : samplers) glUniform1i(glGetUniformLocation(shader.id, sampler.name), sampler.unit);
    glUseProgram(0);
    mvp = glGetUniformLocation(shader.id, "mvp");
    level = glGetUniformLocation(shader.id, "uLevel");
    slide = glGetUniformLocation(shader.id, "uSlide");
    copy = glGetUniformLocation(shader.id, "uCopy");
    thaw = glGetUniformLocation(shader.id, "uThaw");
    water_fade = glGetUniformLocation(shader.id, "uWaterFade");
}

void Program::unload() {
    if (shader.id) UnloadShader(shader);
    *this = {};
}

}  // namespace terrain
