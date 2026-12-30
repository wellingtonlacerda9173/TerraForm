#include "gfx/gl.h"
#include "gfx/gfx.h"
#include "gfx/internal.h"
#include "raymath.h"
#include "user_paths.h"

#include <algorithm>
#include <cmath>
#include <thread>
#include <vector>

namespace gfx::sky {
namespace {

Shader s_shader{}, s_drops{}, s_soft{};
unsigned s_empty_vao = 0, s_map = 0, s_soft_map = 0, s_soft_fbo = 0;
int s_soft_width = 0, s_soft_height = 0;
bool s_soft_ready = false;
int s_soft_rays = -1, s_soft_turn = -1, s_soft_galaxy = -1, s_soft_on = -1;
int s_rays = -1, s_sun_disc = -1, s_moon = -1, s_planet = -1, s_planet_axis = -1, s_stars = -1, s_star_turn = -1;
int s_meteor_head = -1, s_meteor_tail = -1, s_veil = -1, s_overcast = -1;
int s_box = -1, s_velocity = -1, s_travel = -1, s_shape = -1, s_color = -1;

// ============= Manchas do céu =============
// Uma textura que emenda nas bordas, sempre igual: canais descritos em sky.glsl.

constexpr int kSize = 512;
using Field = std::vector<float>;

uint32_t hash(uint32_t x, uint32_t y, uint32_t seed) {
    uint32_t h = x*374761393u ^ y*668265263u ^ seed*2246822519u;
    h = (h ^ h >> 13)*1274126177u;
    return h ^ h >> 16;
}
float unit(uint32_t h) { return (float)(h & 0xFFFFFFu)/(float)0x1000000u; }

Field noise(int cells, int octaves, uint32_t seed) {
    Field out((size_t)kSize*kSize, 0.0f);
    float gain = 1.0f;
    for (int octave = 0; octave < octaves; ++octave, cells *= 2, gain *= 0.52f) {
        const float step = (float)cells/(float)kSize;
        for (int y = 0; y < kSize; ++y) {
            const int y0 = (int)((float)y*step);
            float fy = (float)y*step - (float)y0;
            fy = fy*fy*(3.0f - 2.0f*fy);
            for (int x = 0; x < kSize; ++x) {
                const int x0 = (int)((float)x*step);
                float fx = (float)x*step - (float)x0;
                fx = fx*fx*(3.0f - 2.0f*fx);
                auto at = [&](int dx, int dy) { return unit(hash((uint32_t)((x0 + dx)%cells), (uint32_t)((y0 + dy)%cells), seed + (uint32_t)octave)); };
                const float low = at(0, 0) + (at(1, 0) - at(0, 0))*fx, high = at(0, 1) + (at(1, 1) - at(0, 1))*fx;
                out[(size_t)y*kSize + (size_t)x] += gain*(low + (high - low)*fy);
            }
        }
    }
    return out;
}

// Bolhas redondas encostadas umas nas outras: o contorno de couve-flor dos cúmulos.
Field bubbles(int cells, int octaves, uint32_t seed) {
    Field out((size_t)kSize*kSize, 0.0f);
    float gain = 1.0f;
    for (int octave = 0; octave < octaves; ++octave, cells *= 2, gain *= 0.5f) {
        const float step = (float)cells/(float)kSize;
        std::vector<Vector2> points((size_t)cells*(size_t)cells);
        for (int i = 0; i < cells*cells; ++i) {
            const uint32_t x = (uint32_t)(i%cells), y = (uint32_t)(i/cells), s = seed + 31u*(uint32_t)octave;
            points[(size_t)i] = {unit(hash(x, y, s)), unit(hash(x, y, s + 7))};
        }
        for (int y = 0; y < kSize; ++y) {
            for (int x = 0; x < kSize; ++x) {
                const float u = (float)x*step, v = (float)y*step;
                float nearest = 4.0f;
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int cx = (int)u + dx, cy = (int)v + dy;
                        const Vector2 p = points[(size_t)((cy + cells)%cells)*(size_t)cells + (size_t)((cx + cells)%cells)];
                        const float ax = (float)cx + p.x - u, ay = (float)cy + p.y - v;
                        nearest = std::min(nearest, ax*ax + ay*ay);
                    }
                }
                out[(size_t)y*kSize + (size_t)x] += gain*(1.0f - std::sqrt(nearest));
            }
        }
    }
    return out;
}

// Cada valor vira a parcela dos pontos abaixo dele: assim "metade do céu com nuvem" é o limiar 0,5.
Field equalized(const Field& in) {
    constexpr int kBins = 8192;
    const auto [low, high] = std::minmax_element(in.begin(), in.end());
    const float base = *low, scale = (float)(kBins - 1)/std::max(*high - *low, 1e-6f);
    std::vector<int> below((size_t)kBins, 0);
    for (const float v : in) ++below[(size_t)((v - base)*scale)];
    for (int i = 1; i < kBins; ++i) below[(size_t)i] += below[(size_t)i - 1];
    Field out(in.size());
    for (size_t i = 0; i < in.size(); ++i) out[i] = (float)below[(size_t)((in[i] - base)*scale)]/(float)in.size();
    return out;
}

Field cumulus() {
    Field out = bubbles(5, 3, 3);
    const Field broad = noise(3, 4, 19);
    for (size_t i = 0; i < out.size(); ++i) out[i] = 0.75f*out[i] + 1.1f*broad[i];
    return equalized(out);
}

Field craters() {
    Field out = noise(8, 4, 57);
    for (float& v : out) v = 0.45f + 0.10f*v;
    for (uint32_t i = 0; i < 220; ++i) {
        const float pick = unit(hash(i, 1, 91)), radius = (0.010f + 0.075f*pick*pick*pick)*(float)kSize;
        const float cx = unit(hash(i, 2, 91))*(float)kSize, cy = unit(hash(i, 3, 91))*(float)kSize;
        const int reach = (int)(radius*1.6f) + 1;
        for (int dy = -reach; dy <= reach; ++dy) {
            for (int dx = -reach; dx <= reach; ++dx) {
                const int x = (int)cx + dx, y = (int)cy + dy;
                const float r = std::hypot((float)x - cx, (float)y - cy)/radius;
                if (r > 1.6f) continue;
                const float bowl = r < 1.0f ? -0.30f*(1.0f - r*r) : 0.0f, rim = 0.12f*std::exp(-(r - 1.0f)*(r - 1.0f)*18.0f);
                out[(size_t)((y + 4*kSize)%kSize)*kSize + (size_t)((x + 4*kSize)%kSize)] += (bowl + rim)*std::min(1.0f, radius/14.0f + 0.35f);
            }
        }
    }
    return out;
}

unsigned make_map() {
    Field channels[4];
    std::thread workers[] = {
        std::thread([&] { channels[0] = cumulus(); }), std::thread([&] { channels[1] = equalized(bubbles(9, 4, 41)); }),
        std::thread([&] { channels[2] = equalized(noise(6, 6, 73)); }), std::thread([&] { channels[3] = craters(); })};
    for (std::thread& worker : workers) worker.join();

    std::vector<uint8_t> pixels((size_t)kSize*kSize*4);
    for (size_t i = 0; i < pixels.size(); ++i)
        pixels[i] = (uint8_t)std::lround(std::clamp(channels[i%4][i/4], 0.0f, 1.0f)*255.0f);
    unsigned id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kSize, kSize, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glBindTexture(GL_TEXTURE_2D, 0);
    return id;
}

void set(int location, Vector3 v) { glUniform3f(location, v.x, v.y, v.z); }
void set(int location, Vector3 v, float w) { glUniform4f(location, v.x, v.y, v.z, w); }

// Alvo de meia resolução das nuvens. Refeito quando o tamanho da cena muda.
bool resize_soft(int width, int height) {
    if (s_soft_fbo && width == s_soft_width && height == s_soft_height) return s_soft_ready;
    if (!s_soft_fbo) {
        glGenTextures(1, &s_soft_map);
        glGenFramebuffers(1, &s_soft_fbo);
    }
    s_soft_width = width;
    s_soft_height = height;
    glBindTexture(GL_TEXTURE_2D, s_soft_map);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindFramebuffer(GL_FRAMEBUFFER, s_soft_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_soft_map, 0);
    // Recusado, continua recusado ate' o tamanho mudar.
    s_soft_ready = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    return s_soft_ready;
}

// Nuvens e Via Láctea em meia resolução. Falso: não há nenhuma das duas, ou a placa recusou o alvo.
bool draw_soft(const Sky& sky, const float* rays) {
    const float galaxy = sky.stars*sky.milky_way*(1.0f - sky.overcast);
    if (!s_soft.id || (sky.clouds <= 0.0f && galaxy <= 0.0f)) return false;
    GLint scene = 0, view[4];
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &scene);
    glGetIntegerv(GL_VIEWPORT, view);
    const bool ready = resize_soft((view[2] + 1)/2, (view[3] + 1)/2);
    if (ready) {
        glBindFramebuffer(GL_FRAMEBUFFER, s_soft_fbo);
        glViewport(0, 0, s_soft_width, s_soft_height);
        glDisable(GL_DEPTH_TEST);
        glUseProgram(s_soft.id);
        glUniformMatrix3fv(s_soft_rays, 1, GL_FALSE, rays);
        glUniform2f(s_soft_turn, sky.star_turn.x, sky.star_turn.y);
        glUniform1f(s_soft_galaxy, galaxy);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, (unsigned)scene);
    glViewport(view[0], view[1], view[2], view[3]);
    glBindTexture(GL_TEXTURE_2D, s_soft_map);
    return ready;
}

}  // namespace

void load() {
    s_map = make_map();     // também a névoa e a sombra de nuvem leem
    glGenVertexArrays(1, &s_empty_vao);
    s_drops = load_shader("drops.vs", "drops.fs");
    if (s_drops.id) {
        s_box = glGetUniformLocation(s_drops.id, "uBox");
        s_velocity = glGetUniformLocation(s_drops.id, "uVelocity");
        s_travel = glGetUniformLocation(s_drops.id, "uTravel");
        s_shape = glGetUniformLocation(s_drops.id, "uShape");
        s_color = glGetUniformLocation(s_drops.id, "uColor");
    }
    s_shader = load_shader("sky.vs", "sky.fs");
    if (!s_shader.id) {
        log_line("ceu sem shader: fica o horizonte liso");
        return;
    }
    auto find = [](const char* name) { return glGetUniformLocation(s_shader.id, name); };
    s_rays = find("uRays");
    s_sun_disc = find("uSunDisc");
    s_moon = find("uMoon");
    s_planet = find("uPlanet");
    s_planet_axis = find("uPlanetAxis");
    s_stars = find("uStars");
    s_star_turn = find("uStarTurn");
    s_meteor_head = find("uMeteorHead");
    s_meteor_tail = find("uMeteorTail");
    s_veil = find("uVeil");
    s_overcast = find("uOvercast");
    s_soft_on = find("uSoft");
    s_soft = load_shader("sky.vs", "sky_soft.fs");
    if (!s_soft.id) return;
    s_soft_rays = glGetUniformLocation(s_soft.id, "uRays");
    s_soft_turn = glGetUniformLocation(s_soft.id, "uStarTurn");
    s_soft_galaxy = glGetUniformLocation(s_soft.id, "uGalaxy");
}

void unload() {
    if (s_shader.id) UnloadShader(s_shader);
    if (s_drops.id) UnloadShader(s_drops);
    if (s_soft.id) UnloadShader(s_soft);
    s_shader = s_drops = s_soft = {};
    if (s_soft_fbo) glDeleteFramebuffers(1, &s_soft_fbo);
    if (s_soft_map) glDeleteTextures(1, &s_soft_map);
    s_soft_fbo = s_soft_map = 0;
    s_soft_ready = false;
    if (s_map) glDeleteTextures(1, &s_map);
    if (s_empty_vao) glDeleteVertexArrays(1, &s_empty_vao);
    s_map = s_empty_vao = 0;
}

void bind_map() {
    glActiveTexture(GL_TEXTURE0 + kSkyUnit);
    glBindTexture(GL_TEXTURE_2D, s_map);
    glActiveTexture(GL_TEXTURE0);
}

void draw(const Sky& sky, const Matrix& view, Vector4 lens) {
    if (!s_shader.id) return;
    const float rays[9] = {view.m0*lens.x, view.m4*lens.x, view.m8*lens.x, view.m1*lens.y, view.m5*lens.y, view.m9*lens.y, -view.m2, -view.m6, -view.m10};
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(s_empty_vao);
    glDisable(GL_BLEND);
    const bool soft = draw_soft(sky, rays);
    glUseProgram(s_shader.id);
    glUniform1f(s_soft_on, soft ? 1.0f : 0.0f);
    glUniformMatrix3fv(s_rays, 1, GL_FALSE, rays);
    set(s_sun_disc, sky.sun_disc, sky.sun_radius);
    const float moons[8] = {sky.moon_dir[0].x, sky.moon_dir[0].y, sky.moon_dir[0].z, sky.moon_radius[0],
                            sky.moon_dir[1].x, sky.moon_dir[1].y, sky.moon_dir[1].z, sky.moon_radius[1]};
    glUniform4fv(s_moon, 2, moons);
    set(s_planet, sky.planet_dir, sky.planet_radius);
    set(s_planet_axis, sky.planet_axis);
    glUniform4f(s_stars, sky.stars, sky.star_share, sky.milky_way, sky.meteor_light);
    glUniform2f(s_star_turn, sky.star_turn.x, sky.star_turn.y);
    set(s_meteor_head, sky.meteor_head);
    set(s_meteor_tail, sky.meteor_tail);
    glUniform1f(s_veil, sky.veil);
    glUniform1f(s_overcast, sky.overcast);

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glEnable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glUseProgram(0);
}

void draw_drops(const Drops& drops, const Matrix& view_proj) {
    if (!s_drops.id) return;
    glUseProgram(s_drops.id);
    glUniformMatrix4fv(s_drops.locs[SHADER_LOC_MATRIX_MVP], 1, GL_FALSE, MatrixToFloatV(view_proj).v);
    set(s_box, drops.box);
    set(s_velocity, drops.velocity);
    set(s_travel, drops.travel);
    glUniform2f(s_shape, drops.width, drops.length);
    set(s_color, drops.color, drops.alpha);
    glBindVertexArray(s_empty_vao);
    glDrawArrays(GL_TRIANGLES, 0, drops.count*6);
    glBindVertexArray(0);
    glUseProgram(0);
}

}  // namespace gfx::sky
