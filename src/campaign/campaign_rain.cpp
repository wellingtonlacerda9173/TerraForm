// A primeira chuva e as 312 capsulas da Aurora. Nada guarda capsula: cada uma sai do tempo em Progress::landing e de
// um sorteio fixo pelo numero dela.

#include "camera.h"
#include "campaign/campaign_act3.h"
#include "campaign/campaign_act4.h"
#include "math_core.h"
#include "player_physics.h"
#include "terrain_surface.h"
#include "weather.h"
#include "world.h"

#include <algorithm>
#include <cmath>

extern int g_base_x, g_base_y;

namespace campaign {
namespace {

constexpr float kFallSeconds = 40.0f, kGroupGap = 1.2f;      // o ultimo grupo pousa em 1,5 + 25 * 1,2 + 1,5 + 40 = 73 s
constexpr float kFallHeight = 950.0f, kDriftX = -260.0f, kDriftZ = 120.0f;
constexpr float kFieldAngle = 0.28f * 3.14159265f;           // o campo de pouso fica para o lado do primeiro poste
constexpr float kTrailBack = 0.06f;
static_assert(kPodGroups * kPodsPerGroup == 312);

struct Ground { float x, z; };

Ground landing_spot(int index) {
    const int group = index / kPodsPerGroup;
    const float angle = kFieldAngle + (place_hash(group, 211) - 0.5f) * 1.5f, away = 190.0f + 430.0f * place_hash(group, 223);
    const float turn = 2.0f * kPi * place_hash(index, 227), out = 30.0f * std::sqrt(place_hash(index, 229));
    return {(float)g_base_x + away * std::cos(angle) + out * std::cos(turn), (float)g_base_y + away * std::sin(angle) + out * std::sin(turn)};
}

// Desce depressa, freia no fim: `u` vai de 0 a 1 na queda.
Vec3 falling(Ground spot, float floor, float u) {
    const float left = 1.0f - std::clamp(u, 0.0f, 1.0f), drift = std::pow(left, 1.5f);
    return {spot.x + kDriftX * drift, floor + 0.6f + kFallHeight * std::pow(left, 1.9f), spot.z + kDriftZ * drift};
}

bool watching() {
    const Step* step = current_step();
    return step && g_progress.mission == kRainMission && (step->kind == StepKind::Scene || step->kind == StepKind::Credits);
}

// A primeira chuva e' a da historia: antes dela o ceu so' se enche de nuvens, e a luta com o Guardiao e' em dia limpo.
void hold_the_rain() {
    weather_allow_wild(false);
    const Weather now = weather_now().kind;
    if (now == Weather::Rain || (now == Weather::DustStorm && g_progress.mission >= kPlantMission)) weather_request(Weather::Calm, 0.0f);
}

float toward(float from, float to, float share) { return from + std::remainder(to - from, 360.0f) * share; }     // pelo lado mais curto

}  // namespace

void call_pods() { g_progress.flags |= kPodsCalled; }

void update_rain(float dt) {
    if (!has(kPodsCalled)) {
        if (story() && g_progress.mission >= kBeaconMission) hold_the_rain();
        return;
    }
    if (g_progress.landing > 0.0f) g_progress.landing = std::min(kLandingSeconds, g_progress.landing + dt);
    else if (watching()) g_progress.landing = 0.01f;
    if (g_progress.landing < kLandingSeconds) weather_request(Weather::Rain, 25.0f);
}

bool pod_at(int index, Pod& out) {
    const float delay = 1.5f + kGroupGap * (float)(index / kPodsPerGroup) + 1.5f * place_hash(index, 233);
    const float u = (g_progress.landing - delay) / kFallSeconds;
    if (u <= 0.0f || !g_world) return false;
    const Ground spot = landing_spot(index);
    const float floor = terrain_surface_y(*g_world, spot.x, spot.z);
    out.at = falling(spot, floor, u);
    out.from = falling(spot, floor, u - kTrailBack);
    out.burn = u >= 1.0f ? 0.0f : 0.45f * smoothstep01(0.0f, 0.08f, u) + 0.55f * smoothstep01(0.50f, 0.85f, u);
    return true;
}

void watch_the_sky(float t, float dt) {
    const float x = std::cos(kFieldAngle), z = std::sin(kFieldAngle), share = std::min(1.0f, 2.5f * dt);
    g_player.rotation = g_player.target_rotation = toward(g_player.rotation, std::atan2(x, z) * (180.0f / kPi), share);
    g_camera.yaw = toward(g_camera.yaw, std::atan2(-x, -z) * (180.0f / kPi), share);
    g_camera.pitch += (5.0f - 27.0f * smoothstep01(0.0f, 5.0f, t) - g_camera.pitch) * share;
    g_camera.distance = 4.6f + 1.4f * smoothstep01(0.0f, 20.0f, t);
    update_camera_for_frame();
}

}  // namespace campaign
