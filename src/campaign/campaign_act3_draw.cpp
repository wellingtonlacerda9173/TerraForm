// Desenho do Ato III. Nada guarda particula: tudo sai do tempo gravado em Progress e de um sorteio por lugar.

#include "campaign/campaign_act3.h"

#include "camera.h"
#include "creatures.h"
#include "game_clock.h"
#include "math_core.h"
#include "player_physics.h"
#include "prop_models.h"
#include "raymath.h"
#include "render_primitives.h"
#include "rlgl.h"
#include "terrain/lava_fx.h"
#include "terrain_surface.h"
#include "world.h"

#include <algorithm>
#include <cmath>

namespace campaign {
namespace {

struct Rgb { float r, g, b; };
constexpr Rgb kEmber{1.0f, 0.44f, 0.15f}, kAmber{1.0f, 0.62f, 0.20f}, kRed{1.0f, 0.20f, 0.14f}, kGreen{0.45f, 1.0f, 0.55f};

Vector3 eye() { return {g_camera.position.x, g_camera.position.y, g_camera.position.z}; }
float ground(float x, float z) { return terrain_surface_y(*g_world, x, z); }
bool near_eye(float x, float z, float reach) { return std::hypot(x - g_camera.position.x, z - g_camera.position.z) < std::min(reach, g_frame_terrain_horizon); }

void halo(Vector3 at, float radius, Rgb c, float alpha) { render_glow_disc_3d({at.x, at.y, at.z}, radius, c.r, c.g, c.b, alpha, 14); }

// Fio de espuma: transparente nas pontas, cheio no meio.
void foam_streak(float x, float y, float z, float dir_x, float dir_z, float length, float width, float alpha) {
    for (const float half : {0.0f, 0.5f}) {
        const float x0 = x + dir_x * length * half, z0 = z + dir_z * length * half, x1 = x0 + dir_x * length * 0.5f, z1 = z0 + dir_z * length * 0.5f;
        const float w0 = half > 0.0f ? width * 0.5f : 0.0f, w1 = width * 0.5f - w0;
        rlColor4f(0.86f, 0.95f, 1.0f, half > 0.0f ? alpha : 0.0f);
        rlVertex3f(x0 + dir_z * w0, y, z0 - dir_x * w0);
        rlVertex3f(x0 - dir_z * w0, y, z0 + dir_x * w0);
        rlColor4f(0.86f, 0.95f, 1.0f, half > 0.0f ? 0.0f : alpha);
        rlVertex3f(x1 - dir_z * w1, y, z1 + dir_x * w1);
        rlVertex3f(x1 + dir_z * w1, y, z1 - dir_x * w1);
    }
}

// Faixa deitada no chao, de (x0, z0) a (x1, z1).
void flat_strip(float x0, float z0, float x1, float z1, float y, float width) {
    const float dx = x1 - x0, dz = z1 - z0, d = std::max(0.001f, std::hypot(dx, dz)), sx = -dz / d * width * 0.5f, sz = dx / d * width * 0.5f;
    rlVertex3f(x0 - sx, y, z0 - sz);
    rlVertex3f(x0 + sx, y, z0 + sz);
    rlVertex3f(x1 + sx, y, z1 + sz);
    rlVertex3f(x1 - sx, y, z1 - sz);
}

// ============================================================================ degelo

// Quanto do gelo ja' rachou, em metros a partir da sonda.
float crack_reach() {
    if (has(kLakeThawed)) return 40.0f + 12.0f * g_progress.thaw;
    const Step* step = current_step();
    if (!story() || g_progress.mission != kThawMission || !step || step->kind != StepKind::Protect) return 0.0f;
    return 34.0f * std::pow(std::clamp(g_progress.timer / step->seconds, 0.0f, 1.0f), 0.8f);
}

// Uma camada das rachaduras: `spread` larguras de cada uma, `lift` acima do gelo.
void crack_layer(float reach, float spread, float lift, Rgb c, float alpha) {
    const float y = lake_height() + lift, open = has(kLakeThawed) ? 1.8f : 1.1f;
    for (const Crack& crack : lake_cracks()) {
        const float grown = std::clamp((reach - crack.away) / 2.6f, 0.0f, 1.0f);
        const float x1 = Lerp(crack.x0, crack.x1, grown), z1 = Lerp(crack.z0, crack.z1, grown);
        if (grown <= 0.0f || !near_eye(crack.x0, crack.z0, 75.0f) || !lake_solid(crack.x0, crack.z0) || !lake_solid(x1, z1)) continue;
        // De longe engorda e sobe: linha fina some e, rente ao gelo, pisca.
        const float far = std::hypot(crack.x0 - g_camera.position.x, crack.z0 - g_camera.position.z);
        const float width = crack.width * open * (1.0f + 0.018f * far), over = 0.35f * width / 2.6f;
        rlColor4f(c.r, c.g, c.b, alpha * (1.0f - smoothstep01(28.0f, 72.0f, far)));
        flat_strip(crack.x0, crack.z0, x1 + (x1 - crack.x0) * over, z1 + (z1 - crack.z0) * over, y + 0.0035f * far, spread * width);
    }
}

void draw_cracks() {
    const float reach = crack_reach();
    if (reach <= 0.0f || g_progress.thaw > kThawSeconds) return;
    rlSetTexture(rlGetTextureIdDefault());
    rlNormal3f(0.0f, 1.0f, 0.0f);
    rlBegin(RL_QUADS);
    // Todo o gelo moido antes de toda a fenda: trecho a trecho, a borda de um cobria o fundo do outro.
    crack_layer(reach, 1.9f, 0.035f, {0.90f, 0.97f, 1.0f}, 0.35f);
    crack_layer(reach, 1.0f, 0.045f, {0.03f, 0.12f, 0.17f}, 0.90f);
    rlEnd();
}

void draw_floes(gfx::Pass pass) {
    if (!has(kLakeThawed) || g_progress.thaw >= kFloeSeconds) return;
    const float left = 1.0f - smoothstep01(0.45f * kFloeSeconds, kFloeSeconds, g_progress.thaw), y = lake_height();
    for (const Floe& floe : lake_floes()) {
        if (g_progress.thaw < floe.freed || !near_eye(floe.x, floe.z, 130.0f) || !gfx::visible({floe.x, y, floe.z}, 2.5f)) continue;
        const float bob = animation_cycle(0.9) + 6.28f * floe.turn, age = g_progress.thaw - floe.freed;
        PropPlace place = prop_place({floe.x + 0.03f * age * std::cos(floe.turn), y - 0.03f + 0.03f * std::sin(bob), floe.z + 0.03f * age * std::sin(floe.turn)}, floe.turn + 0.004f * age);
        place.scale = floe.size * std::max(0.05f, left);
        prop_draw(pass, "ice_floe", place);
    }
}

// Espuma que desce a correnteza, so' perto de quem olha: fios finos, sem piscar.
void draw_current() {
    const int front = river_front();
    if (front < 4) return;
    const std::vector<RiverNode>& river = g_progress.river;
    const float slide = animation_cycle(0.30, 1.0);
    rlSetTexture(rlGetTextureIdDefault());
    rlNormal3f(0.0f, 1.0f, 0.0f);
    rlBegin(RL_QUADS);
    constexpr int kSpan = 6;
    for (int i = 0; i + kSpan + 2 < front; ++i) {
        const RiverNode& n = river[(size_t)i];
        if (!near_eye(n.x, n.z, 60.0f)) continue;
        const float phase = std::fmod(slide + place_hash(i, 61), 1.0f), side = (place_hash(i, 67) - 0.5f) * 4.6f;
        const float at = (float)i + phase * (float)kSpan;
        const int k = (int)at;
        const RiverNode &a = river[(size_t)k], &b = river[(size_t)k + 2];
        if (std::abs(a.level - b.level) > 1) continue;
        const float dx = (float)(b.x - a.x), dz = (float)(b.z - a.z), d = std::max(0.5f, std::hypot(dx, dz)), t = at - (float)k;
        const float x = a.x + dx * 0.5f * t - dz / d * side, z = a.z + dz * 0.5f * t + dx / d * side, length = 1.1f + 1.6f * place_hash(i, 71);
        foam_streak(x, river_foam_y(a), z, dx / d, dz / d, length, 0.10f + 0.16f * place_hash(i, 73), 0.24f * std::sin(phase * kPi));
    }
    rlEnd();
}

void draw_probe(gfx::Pass pass) {
    const Step* step = current_step();
    if (!story() || g_progress.mission != kThawMission || !step) return;
    const SitePos at = site(Site::FrozenLake);
    if (!near_eye(at.x, at.z, 220.0f)) return;
    const bool placing = step->kind == StepKind::Interact, working = step->kind == StepKind::Protect;
    const float hold = placing ? (g_run.hold_site == Site::FrozenLake ? g_run.hold : 0.0f) : 1.0f;
    if (hold <= 0.02f) return;
    // Com o gelo aberto ela afunda no lugar em que trabalhou.
    const float sunk = std::max(0.0f, g_progress.thaw - 0.75f * kMeltGrace), y = lake_height() - 0.55f * sunk;
    if (sunk > 9.0f) return;
    PropPlace place = prop_place({(float)at.x, y, (float)at.z}, 0.6f);
    place.built = hold;
    place.look.dust = 0.12f;
    place.look.frost = 0.25f;
    place.look.scorch = working ? 0.7f * (1.0f - g_run.object_life) : 0.0f;
    const float warm = working ? 0.8f + 0.25f * std::sin(animation_cycle(3.0)) : 0.4f;
    const bool hurt = working && g_run.object_life < 0.35f;
    place.look.glow = 1.6f * warm;
    if (sunk > 0.0f) place.at.rotation = QuaternionMultiply(QuaternionFromAxisAngle({1.0f, 0.0f, 0.3f}, 0.05f * sunk), place.at.rotation);
    const float depth = working ? -0.8f * std::clamp(g_progress.timer / step->seconds, 0.0f, 1.0f) : 0.0f;
    prop_draw(pass, "thermal_probe", place, {{"drill", {0.0f, working ? animation_cycle(540.0, 360.0) : 0.0f, 0.0f}, {0.0f, depth, 0.0f}},
                                             {"light_green", {}, hurt ? kPropHidden : Vector3{}}, {"light_red", {}, hurt ? Vector3{} : kPropHidden}});
    if (pass != gfx::Pass::Transparent || sunk > 0.0f || placing) return;
    gfx::begin_glow();
    halo({(float)at.x, y + 0.5f, (float)at.z}, 1.5f, kEmber, 0.34f * warm);
    halo({(float)at.x, y + 3.33f, (float)at.z}, 0.5f, hurt ? kRed : kGreen, 0.5f);
    gfx::end_glow();
}

// Vapor do furo e, na abertura, uma cortina baixa em volta dele.
void add_steam(std::vector<terrain::Puff>& puffs) {
    const Step* step = current_step();
    const bool working = story() && g_progress.mission == kThawMission && step && step->kind == StepKind::Protect;
    const float opening = has(kLakeThawed) ? 1.0f - smoothstep01(20.0f, 60.0f, g_progress.thaw) : 0.0f;
    const float level = working ? 0.5f : opening;
    const SitePos at = site(Site::FrozenLake);
    if (level <= 0.0f || !near_eye(at.x, at.z, 160.0f)) return;
    const float spread = working ? 0.4f : 4.0f + 0.35f * g_progress.thaw, y = lake_height();
    for (int i = 0; i < 22; ++i) {
        const float t = std::fmod(animation_cycle(0.12, 1.0) + (float)i / 22.0f, 1.0f), a = 6.28f * place_hash(i, 83), out = spread * std::sqrt(place_hash(i, 89));
        terrain::Puff puff{};
        puff.at = {(float)at.x + out * std::cos(a) + 1.6f * t, y + 0.2f + 5.0f * t, (float)at.z + out * std::sin(a) + 0.6f * t};
        puff.size = 0.35f + 1.9f * t;
        puff.turn = 6.28f * place_hash(i, 97) + 0.4f * t;
        puff.grey = 0.88f;
        puff.alpha = 0.26f * level * std::sin(t * kPi);
        puffs.push_back(puff);
    }
}

// ============================================================================ ninho

// Ovos que incham cada um no seu tempo e a boca que respira.
void draw_live_nest(gfx::Pass pass, const PropPlace& place, int index) {
    const float hurt = [&] {
        for (const CreatureNest& nest : g_creature_nests)
            if (std::hypot(nest.x - place.at.position.x, nest.z - place.at.position.z) < 1.0f) return nest.hurt;
        return 0.0f;
    }();
    const float breath = 0.5f + 0.5f * std::sin(animation_cycle(1.6) + 1.7f * (float)index);
    const auto swell = [&](int egg) { return Vector3{0.0f, 0.045f * std::sin(animation_cycle(2.0) + 2.1f * (float)egg + (float)index), 0.0f}; };
    PropPlace at = place;
    at.look.glow = 0.20f + 0.34f * breath + 6.0f * hurt;
    prop_draw(pass, "creature_nest", at, {{"egg0", {}, swell(0)}, {"egg1", {}, swell(1)}, {"egg2", {}, swell(2)}, {"egg3", {}, swell(3)}, {"egg4", {}, swell(4)},
                                          {"maw", {0.0f, 4.0f * breath, 0.0f}, {0.0f, 0.05f * breath, 0.0f}}});
    if (pass != gfx::Pass::Transparent) return;
    const Vector3 p = place.at.position;
    gfx::begin_glow();
    halo({p.x, p.y + 1.6f, p.z}, 1.5f, kEmber, 0.16f + 0.16f * breath);
    gfx::end_glow();
}

void draw_nest(gfx::Pass pass) {
    const SitePos center = site(Site::Nest);
    if (!near_eye(center.x, center.z, 260.0f)) return;
    for (int i = 0; i < kNests; ++i) {
        const NestSpot spot = nest_spot(i);
        PropPlace place = prop_place({spot.x, ground(spot.x, spot.z), spot.z}, spot.turn);
        if (!gfx::visible({spot.x, place.at.position.y + 1.0f, spot.z}, 3.2f)) continue;
        place.look.dust = 0.25f;
        if (!nest_down(i)) {
            draw_live_nest(pass, place, i);
            continue;
        }
        place.look.glow = 0.0f;
        prop_draw(pass, "creature_nest_burnt", place);
    }
    if (g_progress.fuse <= 0.0f || has(kNestsBlown)) return;
    const float hurry = g_progress.fuse > kFuseSeconds - 4.0f ? 2.0f : 1.0f, blink = std::fmod(g_progress.fuse * hurry, 1.0f) < 0.3f ? 1.0f : 0.15f;
    PropPlace charge = prop_place({(float)center.x, ground(center.x, center.z), (float)center.z}, 0.0f);
    charge.look.glow = 3.0f * blink;
    prop_draw(pass, "blast_charge", charge);
    if (pass != gfx::Pass::Transparent) return;
    gfx::begin_glow();
    halo({(float)center.x, charge.at.position.y + 1.21f, (float)center.z}, 0.6f, kRed, 0.65f * blink);
    gfx::end_glow();
}

void add_nest_blast(std::vector<terrain::Puff>& puffs) {
    const float t = g_progress.fuse - kFuseSeconds;
    const SitePos at = site(Site::Nest);
    if (t <= 0.0f || t >= kSmokeSeconds || !near_eye(at.x, at.z, 700.0f)) return;
    const float y = ground(at.x, at.z);
    for (int i = 0; i < 40; ++i) {
        const float h = place_hash(i, 101), a = 6.28f * place_hash(i, 103), up = std::sqrt(((float)i + 0.5f) / 40.0f);
        const bool fire = i % 2 == 0 && t < 2.6f;
        const float open = 1.0f - std::exp(-t / (fire ? 0.35f : 1.6f)), out = (3.0f + 11.0f * (1.0f - 0.5f * up)) * std::sqrt(h) * open;
        terrain::Puff puff{};
        puff.at = {(float)at.x + out * std::cos(a) + 0.5f * t, y + 1.0f + (fire ? 9.0f : 26.0f) * up * open, (float)at.z + out * std::sin(a) + 0.2f * t};
        puff.size = 2.0f + 5.0f * open * (0.6f + 0.6f * h) + 0.12f * t;
        puff.turn = 6.28f * h + 0.1f * t;
        puff.grey = 0.26f + 0.16f * h;
        puff.fire = fire ? std::max(0.02f, 1.0f - t / 2.6f) : 0.0f;
        puff.alpha = fire ? 0.95f * (1.0f - smoothstep01(1.2f, 2.6f, t)) : 0.62f * smoothstep01(0.2f, 1.6f, t) * (1.0f - smoothstep01(0.35f * kSmokeSeconds, kSmokeSeconds, t));
        puffs.push_back(puff);
    }
}

// ============================================================================ vulcao

void draw_core(gfx::Pass pass) {
    const SitePos at = site(Site::Volcano);
    if (!near_eye(at.x, at.z, 260.0f)) return;
    const float y = ground(at.x, at.z);
    if (!gfx::visible({(float)at.x, y + 1.0f, (float)at.z}, 3.0f)) return;
    const bool taken = has(kHasCore);
    PropPlace cradle = prop_place({(float)at.x, y, (float)at.z}, 0.4f);
    cradle.look.glow = taken ? 0.15f : 1.6f;
    prop_draw(pass, "core_cradle", cradle);
    if (taken) return;
    // Enquanto o jogador puxa, ele sobe e treme.
    const float pull = g_run.hold_site == Site::Volcano ? g_run.hold : 0.0f, shiver = 0.02f * pull * std::sin(animation_cycle(24.0));
    PropPlace core = prop_place({(float)at.x + shiver, y + 1.45f + 0.35f * pull + 0.03f * std::sin(animation_cycle(1.4)), (float)at.z}, animation_cycle(0.6));
    core.look.glow = 1.6f + 1.6f * pull;
    prop_draw(pass, "thermal_core", core, {{"rings", {animation_cycle(40.0, 360.0), 0.0f, animation_cycle(70.0, 360.0)}}});
    if (pass != gfx::Pass::Transparent) return;
    gfx::begin_glow();
    halo(core.at.position, 1.3f + 0.8f * pull, kAmber, 0.42f + 0.3f * pull);
    gfx::end_glow();
}

// Coluna de cinza com fogo no pe'.
void add_eruption(std::vector<terrain::Puff>& puffs) {
    const float t = g_progress.eruption;
    float cx = 0.0f, cz = 0.0f;
    if (t <= 0.0f || t >= kEruptionSeconds || !crater_center(cx, cz) || !near_eye(cx, cz, 1700.0f)) return;
    const float y = ground(cx, cz), level = smoothstep01(0.0f, 5.0f, t) * (1.0f - smoothstep01(0.75f * kEruptionSeconds, kEruptionSeconds, t));
    for (int i = 0; i < 38; ++i) {
        const float s = std::fmod(animation_cycle(0.055, 1.0) + (float)i / 38.0f, 1.0f);
        if (s * 18.0f > t) continue;                            // a coluna ainda nao subiu ate' aqui
        const float h = place_hash(i, 107), a = 6.28f * place_hash(i, 109), rise = 230.0f * s, out = (7.0f + 0.16f * rise) * std::sqrt(h);
        terrain::Puff puff{};
        puff.at = {cx + out * std::cos(a) + 50.0f * s * s, y + 6.0f + rise, cz + out * std::sin(a) + 18.0f * s * s};
        puff.size = 9.0f + 0.15f * rise;
        puff.turn = 6.28f * h + 0.5f * s;
        puff.grey = 0.20f + 0.16f * s;
        puff.alpha = 0.80f * level * smoothstep01(0.0f, 0.06f, s) * (1.0f - smoothstep01(0.60f, 1.0f, s));
        puffs.push_back(puff);
    }
    for (int i = 0; i < 16; ++i) {
        const float s = std::fmod(animation_cycle(0.45, 1.0) + (float)i / 16.0f, 1.0f), h = place_hash(i, 113), a = 6.28f * place_hash(i, 127);
        terrain::Puff puff{};
        puff.at = {cx + (2.0f + 9.0f * s) * h * std::cos(a), y + 2.0f + 34.0f * s, cz + (2.0f + 9.0f * s) * h * std::sin(a)};
        puff.size = 5.0f + 5.0f * s;
        puff.turn = 6.28f * h;
        puff.fire = std::max(0.02f, 1.0f - s);
        puff.alpha = 0.9f * level * (1.0f - smoothstep01(0.5f, 1.0f, s));
        puffs.push_back(puff);
    }
}

// Pedra em arco: a marca no chao aparece no lancamento e fecha ate' a hora da queda.
void draw_bomb(const Bomb& bomb) {
    const float y = ground(bomb.x, bomb.z), t = bomb.time / kBombFlight;
    if (t < 1.0f) {
        const Vector3 at{Lerp(bomb.from_x, bomb.x, t), Lerp(bomb.from_y, y, t) + 4.0f * 42.0f * t * (1.0f - t), Lerp(bomb.from_z, bomb.z, t)};
        halo(at, 2.6f, kEmber, 0.55f);
        halo(at, 1.0f, {1.0f, 0.85f, 0.55f}, 0.95f);
        const float ring = kBombRadius * (1.9f - 0.9f * t), level = 0.55f + 0.45f * t;
        // Contas de luz, e nao uma faixa no chao: na encosta a faixa sumia dentro do relevo.
        for (int i = 0; i < 20; ++i) {
            const float a = 0.31416f * (float)i, x = bomb.x + ring * std::cos(a), z = bomb.z + ring * std::sin(a);
            halo({x, ground(x, z) + 0.40f, z}, 0.62f, {kRed.r, kRed.g + 0.18f, kRed.b}, level);
        }
        // E um facho no meio, que se ve' por cima das pedras.
        for (int i = 0; i < 5; ++i) halo({bomb.x, y + 0.6f + 0.9f * (float)i, bomb.z}, 1.5f - 0.18f * (float)i, kEmber, level * (0.6f - 0.1f * (float)i));
        return;
    }
    const float fade = 1.0f - (bomb.time - kBombFlight) / kBombGlow;
    halo({bomb.x, y + 0.6f, bomb.z}, 2.2f + 2.4f * (1.0f - fade), kEmber, 0.9f * fade);
    for (int i = 0; i < 9; ++i) {
        const float a = 0.698f * (float)i, s = bomb.time - kBombFlight, out = (2.0f + 3.0f * place_hash(i, 131)) * s, up = 6.0f * s - 7.0f * s * s;
        if (up > 0.0f) halo({bomb.x + out * std::cos(a), y + up, bomb.z + out * std::sin(a)}, 0.22f, kAmber, fade);
    }
}

// Brasas que o vento traz enquanto o vulcao fala.
void draw_embers() {
    const float t = g_progress.eruption;
    const SitePos rim = site(Site::Volcano);
    if (t < 3.0f || t >= kEruptionSeconds || !near_eye(rim.x, rim.z, 260.0f)) return;
    const float level = smoothstep01(3.0f, 10.0f, t) * (1.0f - smoothstep01(0.8f * kEruptionSeconds, kEruptionSeconds, t));
    const Vector3 from = eye();
    for (int i = 0; i < 46; ++i) {
        const float s = std::fmod(animation_cycle(0.16, 1.0) + place_hash(i, 137), 1.0f);
        // Presas a uma malha do mundo, para nao andarem com a camera.
        const auto wrap = [&](float base, float middle) { return middle - 14.0f + std::fmod(std::fmod(base - middle, 28.0f) + 28.0f, 28.0f); };
        const float x = wrap(28.0f * place_hash(i, 139) + 5.0f * s, from.x), z = wrap(28.0f * place_hash(i, 149) + 2.0f * s, from.z);
        halo({x, ground(x, z) + 7.0f * (1.0f - s) + 0.1f, z}, 0.05f + 0.05f * place_hash(i, 151), kAmber, 0.9f * level * std::sin(s * kPi));
    }
}

}  // namespace

// A coluna com água guarda a altura da superfície; terrain_surface_y daria o fundo do leito.
float river_foam_y(const RiverNode& node) { return (float)node.level * kHeightScale + 0.05f; }

void draw_act_three(gfx::Pass pass) {
    if (!g_world || !has(kAct3Ready)) return;
    draw_probe(pass);
    draw_floes(pass);
    draw_nest(pass);
    draw_core(pass);
    if (pass != gfx::Pass::Transparent) return;
    draw_cracks();
    draw_current();
    std::vector<terrain::Puff> puffs;
    add_steam(puffs);
    add_nest_blast(puffs);
    add_eruption(puffs);
    if (!puffs.empty()) terrain::draw_puffs(puff_texture(), puffs, eye());
    gfx::begin_glow();
    for (const Bomb& bomb : lava_bombs()) draw_bomb(bomb);
    draw_embers();
    gfx::end_glow();
}

}  // namespace campaign
