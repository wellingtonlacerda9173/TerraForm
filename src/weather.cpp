#include "weather.h"

#include "audio.h"
#include "camera.h"
#include "game_clock.h"
#include "game_state.h"         // kDayLength, rng_next_f01
#include "interiors.h"
#include "noise.h"              // lerp
#include "player_physics.h"
#include "session_state.h"
#include "sky.h"
#include "terrain_surface.h"
#include "world.h"
#include "raymath.h"

#include <algorithm>
#include <cmath>

extern float g_day_time;
extern float g_atmosphere;

namespace {

constexpr float kWallStart = 900.0f, kWallSpeed = 30.0f;    // metros, metros por segundo
constexpr float kWallTop = 260.0f;
constexpr float kDustDensity = 0.115f;                      // por metro: visibilidade de uns 25 m
constexpr float kDrySeconds = 70.0f;

struct State {
    WeatherNow now;
    float age = 0.0f, seconds = 0.0f;       // desde que chegou; quanto deve durar
    float dust = 0.0f;                      // forca da parede inteira, 0..1: some no fim
    float wall = 0.0f;                      // onde a parede esta', medido no rumo do vento
    bool arrived = false;
    bool wild = false;
    float wild_wait = 0.0f;                 // 0 = ainda nao sorteado
};
State s_state;
SESSION_STATE(s_state);

// A virada do tempo. O que dura (vento, tempestade, chuva) o ambiente segue sozinho.
bool s_rained = false;
SESSION_STATE(s_rained);

enum class Cue { WindRises, StormSeen, StormHits, RainStarts, Clears };
void play_cue(Cue cue) {
    if (cue == Cue::WindRises || cue == Cue::StormSeen) play_world_sound(WorldSound::Gust, 0.7f);
    if (cue == Cue::StormHits) play_world_sound(WorldSound::Gust);
    if (cue != Cue::RainStarts) return;
    play_world_sound(WorldSound::Thunder);
    if (!s_rained) play_music_cue(MusicCue::FirstRain);
    s_rained = true;
}

float along(Vec2 p, Vec2 heading) { return p.x*heading.x + p.y*heading.y; }

void update_wild(float dt) {
    State& s = s_state;
    if (!s.wild || s.now.kind != Weather::Calm) return;
    if (s.wild_wait <= 0.0f) s.wild_wait = 420.0f + 480.0f*rng_next_f01();
    s.wild_wait -= dt;
    if (s.wild_wait > 0.0f) return;
    const float pick = rng_next_f01();
    if (g_atmosphere > 85.0f) weather_request(Weather::Rain, 60.0f + 60.0f*rng_next_f01());
    else if (pick < 0.7f) weather_request(Weather::Wind, 50.0f + 50.0f*rng_next_f01());
    else weather_request(Weather::DustStorm, 45.0f + 45.0f*rng_next_f01());
}

float luminance(Vector3 c) { return 0.2126f*c.x + 0.7152f*c.y + 0.0722f*c.z; }

float hash(int i, int k) {
    uint32_t h = (uint32_t)i*374761393u ^ (uint32_t)k*668265263u;
    h = (h ^ h >> 13)*1274126177u;
    return (float)((h ^ h >> 16) & 0xFFFFFFu)/(float)0x1000000u;
}
float wrap(float v, float size) { return v - std::floor(v/size)*size; }

// Fios de areia correndo rente ao chao: fitas finas que acompanham o relevo e serpenteiam.
void draw_sand_snakes(float level) {
    constexpr int kCount = 150, kPieces = 6;
    constexpr float kBox = 44.0f;
    const Vec2 eye = get_player_render_pos(), go = s_state.now.heading, side{-go.y, go.x};
    rlSetTexture(rlGetTextureIdDefault());
    rlBegin(RL_QUADS);
    rlNormal3f(0.0f, 1.0f, 0.0f);
    for (int i = 0; i < kCount; ++i) {
        const float speed = 7.0f + 5.0f*hash(i, 1), length = 3.5f + 4.0f*hash(i, 2), width = 0.05f + 0.13f*hash(i, 3)*hash(i, 8);
        const float forward = wrap(hash(i, 4)*kBox + animation_cycle(speed, kBox) - along(eye, go), kBox) - 0.5f*kBox;
        const float across = wrap(hash(i, 5)*kBox - along(eye, side), kBox) - 0.5f*kBox;
        const float rim = std::max(std::fabs(forward), std::fabs(across))/(0.5f*kBox);
        const float gust = 0.5f + 0.5f*std::sin(animation_cycle(0.9) + 0.18f*across + 6.0f*hash(i, 6));
        const float alpha = level*0.42f*gust*(1.0f - smoothstep01(0.7f, 1.0f, rim));
        if (alpha < 0.02f) continue;
        Vec3 left[kPieces + 1], middle[kPieces + 1], right[kPieces + 1];
        for (int k = 0; k <= kPieces; ++k) {
            const float t = (float)k/(float)kPieces, f = forward + (t - 0.5f)*length;
            const float sway = across + 0.28f*std::sin(0.8f*(along(eye, go) + f) + 7.0f*hash(i, 7) - animation_cycle(1.5));
            const Vec2 p{eye.x + go.x*f + side.x*sway, eye.y + go.y*f + side.y*sway};
            const float y = terrain_surface_y(*g_world, p.x, p.y) + 0.05f, half = width*(1.0f - 0.6f*t);
            left[k] = {p.x - side.x*half, y, p.y - side.y*half};
            middle[k] = {p.x, y + 0.03f, p.y};
            right[k] = {p.x + side.x*half, y, p.y + side.y*half};
        }
        for (int k = 0; k < kPieces; ++k) {
            const float a0 = alpha*std::sin(kPi*(float)k/(float)kPieces), a1 = alpha*std::sin(kPi*(float)(k + 1)/(float)kPieces);
            for (const Vec3* edge : {left, right}) {    // forte no meio, some nas bordas
                rlColor4f(0.80f, 0.56f, 0.38f, 0.0f);
                rlVertex3f(edge[k + 1].x, edge[k + 1].y, edge[k + 1].z);
                rlVertex3f(edge[k].x, edge[k].y, edge[k].z);
                rlColor4f(0.80f, 0.56f, 0.38f, a0);
                rlVertex3f(middle[k].x, middle[k].y, middle[k].z);
                rlColor4f(0.80f, 0.56f, 0.38f, a1);
                rlVertex3f(middle[k + 1].x, middle[k + 1].y, middle[k + 1].z);
            }
        }
    }
    rlEnd();
    rlNormal3f(0.0f, 0.0f, 0.0f);
}

// Respingos: um anel que abre e some, num lugar novo a cada volta.
void draw_splashes(float level) {
    constexpr int kCount = 260;
    constexpr float kLife = 0.32f, kReach = 11.0f;
    const Vec2 eye = get_player_render_pos();
    rlSetTexture(rlGetTextureIdDefault());
    rlBegin(RL_QUADS);
    rlNormal3f(0.0f, 1.0f, 0.0f);
    for (int i = 0; i < kCount; ++i) {
        const float clock = animation_cycle(1.0/kLife, 4096.0) + hash(i, 1);
        const int turn = (int)std::floor(clock);
        const float t = clock - (float)turn, size = 0.015f + 0.055f*t, a = level*0.40f*(1.0f - t);
        const float x = std::floor(eye.x) + (hash(i, 2*turn) - 0.5f)*2.0f*kReach, z = std::floor(eye.y) + (hash(i, 2*turn + 1) - 0.5f)*2.0f*kReach;
        float y = 0.0f;
        if (!terrain_water_level(*g_world, x, z, y)) y = terrain_surface_y(*g_world, x, z);
        y += 0.02f;
        for (int k = 0; k < 8; ++k) {
            const float b0 = 0.25f*kPi*(float)k, b1 = b0 + 0.25f*kPi, thin = size*0.72f;
            rlColor4f(0.80f, 0.86f, 0.92f, a);
            rlVertex3f(x + std::cos(b0)*thin, y, z + std::sin(b0)*thin);
            rlVertex3f(x + std::cos(b0)*size, y, z + std::sin(b0)*size);
            rlVertex3f(x + std::cos(b1)*size, y, z + std::sin(b1)*size);
            rlVertex3f(x + std::cos(b1)*thin, y, z + std::sin(b1)*thin);
        }
    }
    rlEnd();
    rlNormal3f(0.0f, 0.0f, 0.0f);
}

// Cada gota corre a um passo proprio, multiplo de 1/20 (drops.vs): em 20 caixas todas fecham a volta.
void draw_drops(gfx::Drops& drops) {
    drops.travel = {animation_cycle(drops.velocity.x, 20.0f*drops.box.x), animation_cycle(drops.velocity.y, 20.0f*drops.box.y),
                    animation_cycle(drops.velocity.z, 20.0f*drops.box.z)};
    gfx::draw_drops(drops);
}

}  // namespace

void weather_request(Weather kind, float seconds) {
    State& s = s_state;
    if (kind == s.now.kind && kind != Weather::Calm) {      // o mesmo clima: so' prorroga
        s.seconds = std::max(s.seconds, s.age + seconds);
        return;
    }
    if (kind == Weather::DustStorm) {
        // Uma que ainda se dispersa continua de onde esta': a parede nao pula para longe.
        if (s.dust <= 0.0f) s.wall = along(g_player.pos, s.now.heading) - kWallStart;
        play_cue(Cue::StormSeen);
    }
    if (kind == Weather::Wind) play_cue(Cue::WindRises);
    if (kind == Weather::Rain) play_cue(Cue::RainStarts);
    if (kind == Weather::Calm && s.now.kind != Weather::Calm) play_cue(Cue::Clears);
    s.now.kind = kind;
    s.seconds = seconds;
    s.age = 0.0f;
    s.arrived = false;
}

const WeatherNow& weather_now() { return s_state.now; }
void weather_allow_wild(bool allowed) { s_state.wild = allowed; }

float weather_sight(float clear_range, float storm) {
    return lerp(clear_range, std::min(clear_range, 12.0f), smoothstep01(0.0f, 1.0f, storm));
}

void weather_reset() { s_state = State{}; }

void weather_update(float dt) {
    State& s = s_state;
    WeatherNow& now = s.now;
    update_wild(dt);

    const bool storm = now.kind == Weather::DustStorm;
    if (storm || s.dust > 0.0f) s.wall += kWallSpeed*dt;
    now.gap = s.dust > 0.0f || storm ? along(g_player.pos, now.heading) - s.wall : 1e6f;
    const float around = 1.0f - smoothstep01(-45.0f, 25.0f, now.gap);
    if (!s.arrived && (!storm || now.gap < 0.0f)) {
        s.arrived = true;
        if (storm) play_cue(Cue::StormHits);
    }
    if (s.arrived) s.age += dt;
    if (now.kind != Weather::Calm && s.arrived && s.age >= s.seconds) weather_request(Weather::Calm, 0.0f);

    s.dust = approach(s.dust, now.kind == Weather::DustStorm ? 1.0f : 0.0f, dt/(now.kind == Weather::DustStorm ? 6.0f : 16.0f));
    now.storm = s.dust*around;
    // O vento chega antes da poeira.
    const float gust = storm ? smoothstep01(500.0f, 60.0f, now.gap) : 0.0f;
    now.wind = approach(now.wind, now.kind == Weather::Wind ? 1.0f : gust, dt/5.0f);
    now.rain = approach(now.rain, now.kind == Weather::Rain ? 1.0f : 0.0f, dt/8.0f);
    now.wet = now.rain > now.wet ? approach(now.wet, now.rain, dt/14.0f) : approach(now.wet, now.rain, dt/kDrySeconds);
}

void weather_light(gfx::Environment& env) {
    const State& s = s_state;
    const WeatherNow& now = s.now;
    if (env.horizon > 1e5f) return;             // dentro da base
    const float phase = std::fmod(g_day_time, kDayLength)/kDayLength;
    const float day = smoothstep01(-0.10f, 0.45f, sky_sun_height(phase));
    gfx::Sky& sky = env.sky;

    env.fog_density *= 1.0f + 0.9f*now.wind;
    if (now.rain > 0.0f) {
        const float r = now.rain, grey = lerp(0.35f, 0.42f, day)*std::max(luminance(sky.horizon), 0.012f);
        const Vector3 lead = Vector3Scale({0.90f, 0.98f, 1.08f}, grey);
        sky.horizon = Vector3Lerp(sky.horizon, Vector3Scale(lead, 1.25f), 0.92f*r);
        sky.zenith = Vector3Lerp(sky.zenith, Vector3Scale(lead, 0.60f), 0.92f*r);
        for (Vector3* bright : {&sky.glow, &sky.halo, &sky.sun_disc}) *bright = Vector3Scale(*bright, 1.0f - r);
        sky.clouds = lerp(sky.clouds, 0.0f, smoothstep01(0.0f, 0.6f, r));   // ceu fechado: sem cumulo destacado
        sky.veil = lerp(sky.veil, 1.6f, r);
        sky.overcast = r;
        sky.haze_tint = Vector3Lerp(sky.haze_tint, {1.0f, 1.0f, 1.0f}, r);
        env.sun_color = Vector3Scale(env.sun_color, 1.0f - 0.90f*r);
        env.sky_ambient = Vector3Lerp(env.sky_ambient, Vector3Scale({0.92f, 1.0f, 1.10f}, lerp(0.20f, 0.62f, day)), r);
        env.fog_density *= 1.0f + 5.0f*r;
    }
    env.wet = now.wet;

    if (s.dust <= 0.0f) return;
    // De dia a poeira espalha luz laranja por todo lado; de noite sobra um marrom escuro.
    const Vector3 lit = gfx::from_display({0.80f, 0.53f, 0.31f}), dark = gfx::from_display({0.19f, 0.130f, 0.100f});
    env.storm.color = Vector3Lerp(dark, lit, day);
    env.storm.density = kDustDensity*s.dust*s.dust;
    env.storm.heading = {now.heading.x, now.heading.y};
    env.storm.gap = along({g_camera.position.x, g_camera.position.z}, now.heading) - s.wall;
    env.storm.top = kWallTop;
    const float in = now.storm;
    env.sun_color = Vector3Scale(env.sun_color, 1.0f - 0.97f*in);
    env.sky_ambient = Vector3Lerp(env.sky_ambient, Vector3Scale({1.18f, 0.82f, 0.52f}, lerp(0.30f, 0.62f, day)), in);
    env.ground_ambient = Vector3Lerp(env.ground_ambient, Vector3Scale({1.10f, 0.66f, 0.38f}, lerp(0.12f, 0.34f, day)), in);
}

void weather_draw(gfx::Pass pass) {
    const WeatherNow& now = s_state.now;
    if (pass != gfx::Pass::Transparent || !g_world) return;
    const Vec2 pos = get_player_render_pos();
    if (interior_at(pos.x, pos.y) >= 0) return;
    if (now.wind > 0.02f) draw_sand_snakes(now.wind);
    if (now.rain > 0.02f) draw_splashes(now.rain);

    const float phase = std::fmod(g_day_time, kDayLength)/kDayLength;
    const float day = smoothstep01(-0.10f, 0.45f, sky_sun_height(phase));
    const float blow = std::max(now.storm, 0.35f*now.wind);
    if (blow > 0.02f) {
        gfx::Drops grains;
        grains.count = (int)(1500.0f*blow);
        grains.box = {26.0f, 11.0f, 26.0f};
        grains.velocity = {now.heading.x*17.0f, -0.7f, now.heading.y*17.0f};
        grains.width = 0.022f;
        grains.length = 0.55f;
        grains.color = Vector3Scale({1.10f, 0.66f, 0.36f}, lerp(0.08f, 0.95f, day));
        grains.alpha = 0.50f*blow;
        draw_drops(grains);
    }
    if (now.rain > 0.02f) {
        gfx::Drops rain;
        rain.count = (int)(2600.0f*now.rain);
        rain.box = {24.0f, 14.0f, 24.0f};
        rain.velocity = {now.heading.x*1.6f, -15.0f, now.heading.y*1.6f};
        rain.width = 0.007f;
        rain.length = 0.62f;
        rain.color = Vector3Scale({0.86f, 0.94f, 1.04f}, lerp(0.10f, 0.75f, day));
        rain.alpha = 0.55f;
        draw_drops(rain);
    }
}
