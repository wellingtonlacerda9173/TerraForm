// A Sementeira: a porta, a arena do Guardiao com as petalas que servem de abrigo, e a usina que muda o planeta.

#include "audio.h"
#include "camera.h"
#include "campaign/campaign_act4.h"
#include "math_core.h"
#include "player_physics.h"
#include "terrain_surface.h"
#include "vegetation.h"
#include "world.h"

#include <algorithm>
#include <cmath>

extern float g_atmosphere, g_co2_level, g_temperature;

namespace campaign {
namespace {

// O CO2 sozinho leva a temperatura a 26 graus (-60 + 1,2 por ponto); aqui ela so' chega mais depressa.
constexpr float kAirGoal = 94.0f, kCo2Goal = 72.0f, kCo2Most = 80.0f, kWarmGoal = 26.0f, kWarmLeast = 24.0f;
constexpr float kDoorSeconds = 5.0f, kWakeAt = 2.5f;
constexpr float kGreenReach = 320.0f;            // cobre os tres farois
constexpr int kGreenPatch = 3;                   // as de 0 a 2 sao dos farois
constexpr float kPetalSide = 11.5f, kPetalHalf = 1.7f;

bool petal_up(int index) { return has(kAct4Ready) && !(g_progress.petals >> index & 1u); }

void ease(float& value, float goal, float dt, float left) { value += (goal - value) * std::min(1.0f, dt / std::max(left, dt)); }

void change_planet(float dt, float left) {
    ease(g_atmosphere, std::max(g_atmosphere, kAirGoal), dt, left);
    ease(g_co2_level, std::clamp(g_co2_level, kCo2Goal, kCo2Most), dt, left);
    ease(g_temperature, std::max(g_temperature, kWarmGoal), dt, left);
}

// Ligada, a usina segura o clima: o que o jogador fizer depois nao congela o planeta de novo nem o cozinha.
void hold_planet() {
    g_atmosphere = std::max(g_atmosphere, kAirGoal);
    g_co2_level = std::clamp(g_co2_level, kCo2Goal, kCo2Most);
    g_temperature = std::max(g_temperature, kWarmLeast);
}

void move_door(float dt) {
    const float target = gate_open() ? 1.0f : 0.0f;
    if (g_run.door < 0.0f) g_run.door = target;
    if (g_run.door == target) return;
    const SitePos at = site(Site::Seeder);
    const bool near = std::hypot(at.x - g_player.pos.x, at.z - g_player.pos.y) < 120.0f;
    if (near && target > 0.0f && g_run.door == 0.0f) sound_from(Site::Seeder, WorldSound::Rumble);
    if (near) camera_shake_add(0.12f);
    g_run.door = std::clamp(g_run.door + (target > 0.0f ? dt : -dt) / kDoorSeconds, 0.0f, 1.0f);
    if (near && g_run.door == 1.0f) sound_from(Site::Seeder, WorldSound::RockFall);
}

}  // namespace

Vec2 arena_center() { return beside(Site::Seeder, 0.0f, kArenaFront); }

Petal arena_petal(int index) {
    const float right = index % 2 ? kPetalSide : -kPetalSide, front = index < 2 ? kPetalSide : -kPetalSide;
    const Vec2 at = beside(Site::Seeder, right, kArenaFront + front), center = arena_center();
    return {at.x, at.y, std::atan2(at.x - center.x, at.y - center.y)};
}

bool petal_stops(const Vec3& from, const Vec3& to, Vec3& hit) {
    float first = 1.0f;
    for (int i = 0; i < kPetals; ++i) {
        if (!petal_up(i)) continue;
        const Petal petal = arena_petal(i);
        const float nx = std::sin(petal.yaw), nz = std::cos(petal.yaw), dx = to.x - from.x, dz = to.z - from.z, across = dx * nx + dz * nz;
        if (std::fabs(across) < 1e-3f) continue;
        const float t = ((petal.x - from.x) * nx + (petal.z - from.z) * nz) / across;
        if (t <= 0.0f || t >= first) continue;
        const Vec3 at{from.x + t * dx, from.y + t * (to.y - from.y), from.z + t * dz};
        if (std::fabs((at.x - petal.x) * nz - (at.z - petal.z) * nx) > kPetalHalf) continue;
        if (at.y > terrain_surface_y(*g_world, petal.x, petal.z) + kPetalHeight) continue;
        first = t;
        hit = at;
    }
    return first < 1.0f;
}

bool petal_falls(float x, float z, float radius, Vec3& at) {
    for (int i = 0; i < kPetals; ++i) {
        const Petal petal = arena_petal(i);
        if (!petal_up(i) || std::hypot(petal.x - x, petal.z - z) > radius + 1.0f) continue;
        g_progress.petals |= 1u << i;
        g_run.petal_down[(size_t)i] = 0.0f;
        at = {petal.x, terrain_surface_y(*g_world, petal.x, petal.z), petal.z};
        return true;
    }
    return false;
}

std::vector<Vec2> arena_stones() {
    std::vector<Vec2> feet;
    for (int i = 0; i < kPetals && has(kAct4Ready); ++i) feet.push_back({arena_petal(i).x, arena_petal(i).z});
    return feet;
}

void raise_petals() { g_progress.petals = 0; }

bool gate_open() {
    if (g_progress.mission != kPlantMission) return g_progress.mission > kPlantMission;
    const std::vector<Step>& steps = mission_at(kPlantMission).steps;
    for (int i = 0; i < (int)steps.size(); ++i)
        if (steps[(size_t)i].kind == StepKind::Boss) return g_progress.step > i;
    return true;
}

void start_plant() {
    g_progress.flags |= kPlantOn;
    g_progress.plant = std::max(g_progress.plant, 0.01f);
    sound_from(Site::Seeder, WorldSound::Steam);
}

void update_plant(float dt) {
    move_door(dt);
    for (int i = 0; i < kPetals; ++i) {
        float& down = g_run.petal_down[(size_t)i];
        if (down < kPetalFallSeconds && down + dt >= kPetalFallSeconds) sound_from(arena_petal(i).x, arena_petal(i).z, WorldSound::RockFall);
        down += dt;
    }
    if (!has(kPlantOn)) return;
    const SitePos at = site(Site::Seeder);
    vegetation::spread_from(kGreenPatch, {(float)at.x, (float)at.z}, kGreenReach, kPlantSeconds, g_progress.plant);
    if (g_progress.plant >= kPlantSeconds) return hold_planet();
    const float before = g_progress.plant;
    g_progress.plant = std::min(kPlantSeconds, before + dt);
    change_planet(dt, kPlantSeconds - before);
    if (before < kWakeAt && g_progress.plant >= kWakeAt) {
        sound_from(Site::Seeder, WorldSound::Explosion);
        sound_from(Site::Seeder, WorldSound::Rumble);           // antes do tremor, que tambem ronca: vale o primeiro
        camera_shake_add(0.9f);
        play_music_cue(MusicCue::Beacon);
    }
}

}  // namespace campaign
