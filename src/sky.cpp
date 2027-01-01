#include "sky.h"

#include "config_types.h"       // SkyConfig
#include "game_clock.h"
#include "game_state.h"         // kDayLength, rng_next_f01
#include "items_particles.h"    // ShootingStar
#include "noise.h"              // lerp
#include "raymath.h"

#include <algorithm>
#include <cmath>
#include <vector>

extern float g_day_time;
extern SkyConfig g_sky_cfg;
extern std::vector<ShootingStar> g_shooting_stars;

namespace {

// ============= Cor do ar =============
// Cores como devem aparecer na tela, por altura do sol. `glow` e' o clarao largo do lado do sol, preso ao
// horizonte; `halo`, o que fica em volta do disco.
struct Air {
    float height;
    Vector3 zenith, horizon, glow, halo;
    float glow_gain, halo_gain;
};

// Marte: a poeira espalha a luz para a frente. De dia, areia clara; no por do sol, azul em volta do sol e
// o resto quente e escuro.
constexpr Air kDusty[] = {
    {-0.42f, {0.030f, 0.036f, 0.070f}, {0.086f, 0.090f, 0.138f}, {0.00f, 0.00f, 0.00f}, {0.00f, 0.00f, 0.00f}, 0.00f, 0.00f},
    {-0.16f, {0.055f, 0.055f, 0.085f}, {0.150f, 0.118f, 0.125f}, {0.45f, 0.55f, 0.75f}, {0.50f, 0.66f, 0.92f}, 0.08f, 0.14f},
    { 0.02f, {0.190f, 0.145f, 0.130f}, {0.470f, 0.310f, 0.225f}, {0.72f, 0.62f, 0.60f}, {0.52f, 0.74f, 1.00f}, 0.16f, 1.10f},
    { 0.24f, {0.470f, 0.365f, 0.295f}, {0.780f, 0.600f, 0.450f}, {0.95f, 0.78f, 0.62f}, {0.82f, 0.88f, 0.94f}, 0.22f, 0.90f},
    { 0.62f, {0.690f, 0.565f, 0.440f}, {0.910f, 0.800f, 0.650f}, {1.00f, 0.86f, 0.68f}, {1.00f, 0.93f, 0.80f}, 0.16f, 0.75f},
};

// Terraformado: azul da Terra, por do sol laranja.
constexpr Air kClear[] = {
    {-0.42f, {0.020f, 0.034f, 0.078f}, {0.064f, 0.098f, 0.176f}, {0.00f, 0.00f, 0.00f}, {0.00f, 0.00f, 0.00f}, 0.00f, 0.00f},
    {-0.16f, {0.042f, 0.072f, 0.170f}, {0.215f, 0.185f, 0.290f}, {1.00f, 0.45f, 0.20f}, {1.00f, 0.50f, 0.25f}, 0.22f, 0.10f},
    { 0.02f, {0.125f, 0.205f, 0.400f}, {0.540f, 0.420f, 0.440f}, {1.00f, 0.50f, 0.18f}, {1.00f, 0.64f, 0.30f}, 0.75f, 0.95f},
    { 0.24f, {0.180f, 0.350f, 0.640f}, {0.720f, 0.735f, 0.750f}, {1.00f, 0.76f, 0.48f}, {1.00f, 0.88f, 0.68f}, 0.35f, 0.70f},
    { 0.62f, {0.170f, 0.390f, 0.740f}, {0.690f, 0.815f, 0.920f}, {1.00f, 0.97f, 0.90f}, {1.00f, 0.98f, 0.92f}, 0.12f, 0.55f},
};

struct LinearAir { Vector3 zenith, horizon, glow, halo; };

LinearAir to_linear(const Air& a) {
    return {gfx::from_display(a.zenith), gfx::from_display(a.horizon),
            Vector3Scale(gfx::to_linear(a.glow), a.glow_gain), Vector3Scale(gfx::to_linear(a.halo), a.halo_gain)};
}

LinearAir mix(const LinearAir& a, const LinearAir& b, float t) {
    return {Vector3Lerp(a.zenith, b.zenith, t), Vector3Lerp(a.horizon, b.horizon, t),
            Vector3Lerp(a.glow, b.glow, t), Vector3Lerp(a.halo, b.halo, t)};
}

template <size_t N>
LinearAir air_at(const Air (&keys)[N], float height) {
    size_t i = 1;
    while (i + 1 < N && height > keys[i].height) ++i;
    return mix(to_linear(keys[i - 1]), to_linear(keys[i]), smoothstep01(keys[i - 1].height, keys[i].height, height));
}

// ============= Astros =============

constexpr float kDegree = kPi/180.0f;

Vector3 direction(float azimuth, float elevation) {
    return {std::cos(azimuth)*std::cos(elevation), std::sin(elevation), std::sin(azimuth)*std::cos(elevation)};
}

// Acima do horizonte e fora do caminho do sol e das luas.
constexpr float kPlanetAzimuth = 0.60f, kPlanetElevation = 0.42f;

// Eixo fixo no mundo, inclinado para o anel aparecer entreaberto.
Vector3 planet_axis() {
    const Vector3 to = direction(kPlanetAzimuth, kPlanetElevation);
    const Vector3 right = Vector3Normalize(Vector3CrossProduct({0.0f, 1.0f, 0.0f}, to)), up = Vector3CrossProduct(to, right);
    return Vector3Normalize(Vector3Add(Vector3Add(Vector3Scale(up, 0.88f), Vector3Scale(right, 0.36f)), Vector3Scale(to, -0.24f)));
}

// A estrela cadente mais clara do momento; as outras esperam a vez.
void place_shooting_star(gfx::Sky& sky, float night) {
    for (const ShootingStar& s : g_shooting_stars) {
        const float progress = 1.0f - s.life/std::max(0.001f, s.max_life);
        const float light = night*smoothstep01(0.0f, 0.12f, progress)*(1.0f - smoothstep01(0.70f, 1.0f, progress));
        if (light <= sky.meteor_light) continue;
        const Vec3 tail = vec3_sub(s.offset, vec3_scale(vec3_normalize(s.vel), s.length));
        const Vec3 head = vec3_normalize(s.offset), end = vec3_normalize(tail);
        sky.meteor_head = {head.x, head.y, head.z};
        sky.meteor_tail = {end.x, end.y, end.z};
        sky.meteor_light = light;
    }
}

}  // namespace

// ============= LUZ DA LUA =============
// Ver a nota em sky.h. A orbita das duas luas vive AQUI e em nenhum outro lugar.
MoonState sky_moon_state() {
    float sky_days = g_day_time / kDayLength;
    float moon_phase = sky_days * std::max(0.0f, g_sky_cfg.moon_orbit_speed) * 0.08f;
    float moon2_phase = sky_days * std::max(0.0f, g_sky_cfg.moon2_orbit_speed) * 0.10f;
    float a1 = moon_phase * 2.0f * kPi + 1.1f;
    float a2 = moon2_phase * 2.0f * kPi + 2.7f;
    MoonState m;
    m.az1 = 1.7f + std::sin(a1) * 0.75f;
    m.el1 = 0.38f + std::sin(a1 * 0.83f) * 0.15f;
    m.az2 = 2.5f + std::sin(a2) * 0.92f;
    m.el2 = 0.46f + std::sin(a2 * 0.71f) * 0.13f;
    return m;
}

float sky_moonlight() {
    MoonState m = sky_moon_state();
    // sin(elevacao) = quanto da luz chega no chao (lei do cosseno). Ambas as elevacoes ficam em
    // 0.23..0.59 rad neste ceu (as luas nunca se poem, por construcao da orbita), entao a variacao
    // e' real mas suave - a noite tem noites mais e menos claras, sem apagar de vez.
    float l1 = clamp01(std::sin(std::max(0.0f, m.el1)));
    float l2 = clamp01(std::sin(std::max(0.0f, m.el2)));
    // Peso por porte: a lua menor tem pouco menos da metade da area aparente da maior.
    return clamp01((l1 + l2 * 0.45f) * 0.62f);
}

float sky_sun_height(float day_phase) { return std::sin(day_phase*2.0f*kPi - kPi*0.5f); }

// Nao depende da altura da camera: senao a sombra andaria a cada passo e a cada pulo. O disco cruza o
// horizonte junto com a troca da luz do sol pela da lua (regra do dono: a noite acompanha o sol visivel).
Vec3 sky_sun_direction(float day_phase) {
    const float angle = day_phase*2.0f*kPi - kPi*0.5f;
    return vec3_normalize({std::cos(angle)*820.0f, 14.0f + std::sin(angle)*386.0f, -200.0f + std::sin(angle*0.5f)*100.0f});
}

Vec3 sky_moonlight_direction() {
    const MoonState m = sky_moon_state();
    const bool first = std::sin(m.el1) >= std::sin(m.el2) * 0.45f;
    const Vector3 d = first ? direction(m.az1, m.el1) : direction(m.az2, m.el2);
    return {d.x, d.y, d.z};
}

gfx::Sky sky_now(float day_phase, float atmosphere) {
    const float height = sky_sun_height(day_phase), night = compute_night_alpha(day_phase);
    const float clear = smoothstep01(0.08f, 0.92f, atmosphere);
    LinearAir air = mix(air_at(kDusty, height), air_at(kClear, height), clear);
    // Areia com azul dá malva; no meio do caminho o ar é um branco leitoso.
    const float pale = 4.0f*clear*(1.0f - clear);
    for (Vector3* c : {&air.zenith, &air.horizon}) c->y *= 1.0f + 0.11f*pale;

    gfx::Sky sky;
    const Vec3 sun = sky_sun_direction(day_phase);
    sky.sun_dir = {sun.x, sun.y, sun.z};
    sky.zenith = air.zenith;
    sky.horizon = air.horizon;
    sky.glow = air.glow;
    sky.halo = air.halo;
    sky.haze = lerp(2.7f, 4.8f, clear);
    sky.halo_width = lerp(24.0f, 70.0f, clear);
    sky.haze_tint = Vector3Lerp({0.80f, 0.93f, 1.16f}, {0.74f, 0.92f, 1.20f}, clear);

    // Perto do horizonte o ar tira brilho e cor do disco: azulado na poeira, laranja no ar limpo.
    const float high = smoothstep01(0.0f, 0.45f, height);
    const Vector3 low_sun = Vector3Lerp({0.72f, 0.86f, 1.00f}, {1.00f, 0.52f, 0.20f}, clear);
    sky.sun_disc = Vector3Scale(Vector3Lerp(low_sun, {1.00f, 0.94f, 0.84f}, high), lerp(7.0f, 34.0f, high));
    sky.sun_radius = g_sky_cfg.sun_size_deg*kDegree;

    sky.stars = night;
    sky.star_share = g_sky_cfg.stars_density/6600.0f;
    sky.milky_way = g_sky_cfg.milky_way;
    const double turn = std::fmod((double)g_day_time/(double)kDayLength*0.25, 1.0)*2.0*kPi;
    sky.star_turn = {(float)std::cos(turn), (float)std::sin(turn)};
    place_shooting_star(sky, night);

    const MoonState m = sky_moon_state();
    sky.moon_dir[0] = direction(m.az1, m.el1);
    sky.moon_dir[1] = direction(m.az2, m.el2);
    sky.moon_radius[0] = g_sky_cfg.moon_size_deg*kDegree;
    sky.moon_radius[1] = g_sky_cfg.moon2_size_deg*kDegree;

    const float orbit = g_day_time/kDayLength*g_sky_cfg.planet_orbit_speed*0.2f*kPi;
    sky.planet_dir = direction(kPlanetAzimuth + std::sin(orbit)*0.10f, kPlanetElevation + std::sin(orbit*0.43f + 0.9f)*0.04f);
    sky.planet_axis = planet_axis();
    sky.planet_radius = g_sky_cfg.planet_size_deg*kDegree;

    sky.veil = 1.0f - 0.75f*clear;
    sky.clouds = 0.50f*smoothstep01(0.40f, 1.0f, atmosphere);
    // 2700*730: onde as duas manchas da nuvem emendam (sky.glsl). Sao dias de jogo, com erro de centimetros.
    sky.cloud_drift = {animation_cycle(6.0, 1971000.0), animation_cycle(2.2, 1971000.0)};
    return sky;
}

// ============= Estrelas cadentes =============

void update_shooting_stars(float dt, float day_phase) {
    for (auto& s : g_shooting_stars) {
        s.life -= dt;
        s.offset = vec3_add(s.offset, vec3_scale(s.vel, dt));
    }
    g_shooting_stars.erase(
        std::remove_if(g_shooting_stars.begin(), g_shooting_stars.end(),
            [](const ShootingStar& s) { return s.life <= 0.0f; }),
        g_shooting_stars.end());

    // Rara: no meio da noite, uma a cada minuto e pouco.
    const float night_alpha = compute_night_alpha(day_phase);
    if (night_alpha < 0.55f || !g_shooting_stars.empty()) return;
    if (rng_next_f01() > dt*0.03f*(night_alpha - 0.55f)) return;

    ShootingStar s;
    s.max_life = 0.75f + rng_next_f01() * 0.55f;
    s.life = s.max_life;
    s.length = 120.0f + rng_next_f01() * 180.0f;
    float start_radius = 1100.0f + rng_next_f01() * 450.0f;
    float start_ang = rng_next_f01() * 2.0f * kPi;
    s.offset.x = std::cos(start_ang) * start_radius;
    s.offset.z = std::sin(start_ang) * start_radius;
    s.offset.y = 420.0f + rng_next_f01() * 520.0f;
    float dir_ang = start_ang + (0.90f + rng_next_f01() * 0.60f) * (((rng_next_u32() & 1u) != 0u) ? 1.0f : -1.0f);
    float spd = 650.0f + rng_next_f01() * 450.0f;
    s.vel.x = std::cos(dir_ang) * spd;
    s.vel.z = std::sin(dir_ang) * spd;
    s.vel.y = -(120.0f + rng_next_f01() * 260.0f);
    g_shooting_stars.push_back(s);
}
