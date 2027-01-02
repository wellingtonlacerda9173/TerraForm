// A primeira chuva e as 312 capsulas da Aurora. O save nao guarda capsula: cada uma sai do tempo em Progress::landing e
// de um sorteio fixo pelo numero dela.

#include "audio.h"
#include "camera.h"
#include "campaign/campaign_act3.h"
#include "campaign/campaign_act4.h"
#include "math_core.h"
#include "player_physics.h"
#include "session_state.h"
#include "terrain_surface.h"
#include "weather.h"
#include "world.h"

#include <algorithm>
#include <cmath>

extern int g_base_x, g_base_y;

namespace campaign {
namespace {

// Apontam quase juntas e pousam aos poucos, ate' a ultima pagina dos creditos: o ultimo grupo leva
// 1,5 + 25 * 0,7 + 1,5 + 42 + 14 = 76,5 s.
constexpr float kFallSeconds = 42.0f, kFallMore = 14.0f, kGroupGap = 0.7f;
// A camera das cenas ve' ate' uns 40 graus acima do horizonte: dai' para longe e nao tao alto, para as 312 caberem juntas.
constexpr float kFallHeight = 620.0f, kDriftX = -260.0f, kDriftZ = 120.0f;
constexpr float kFieldAngle = 0.28f * 3.14159265f;           // o campo de pouso fica para o lado do primeiro poste
constexpr float kTrailBack = 0.09f;
constexpr float kThudGap = 1.2f;                             // entre um baque de pouso e o seguinte
static_assert(kPodGroups * kPodsPerGroup == 312);

constexpr float kPodGap = 5.0f;                              // entre duas do mesmo grupo: cada uma tem 4,6 m

// Chao firme e dentro do mapa: nem no lago, nem na lava, nem numa parede.
bool firm(float x, float z) {
    constexpr int kEdge = 8;
    const int tx = world_to_tile(x), tz = world_to_tile(z);
    return g_world->in_bounds(tx - kEdge, tz - kEdge) && g_world->in_bounds(tx + kEdge, tz + kEdge) && walkable(*g_world, tx, tz) &&
           g_world->get_ground(tx, tz) != Block::Ice;
}

// O sorteio se repete ate' servir; se nada servir, vale o ultimo.
template <typename Draw, typename Fits>
Vec2 drawn(Draw draw, Fits fits) {
    constexpr int kTries = 60;
    Vec2 at = draw(0);
    for (int i = 1; i < kTries && !fits(at); ++i) at = draw(i);
    return at;
}

std::vector<Vec3> find_landings() {
    std::vector<Vec3> feet;
    for (int group = 0; group < kPodGroups; ++group) {
        const Vec2 middle = drawn([&](int i) {
            const float angle = kFieldAngle + (place_hash(group, 211 + 1000 * i) - 0.5f) * 1.5f, away = 300.0f + 520.0f * place_hash(group, 223 + 1000 * i);
            return Vec2{(float)g_base_x + away * std::cos(angle), (float)g_base_y + away * std::sin(angle)};
        }, [](Vec2 at) { return firm(at.x, at.y); });
        const size_t first = feet.size();
        for (int k = 0; k < kPodsPerGroup; ++k) {
            const int index = group * kPodsPerGroup + k;
            const Vec2 at = drawn([&](int i) {
                const float turn = 2.0f * kPi * place_hash(index, 227 + 1000 * i), out = (30.0f + (float)i) * std::sqrt(place_hash(index, 229 + 1000 * i));
                return Vec2{middle.x + out * std::cos(turn), middle.y + out * std::sin(turn)};
            }, [&](Vec2 spot) {
                return firm(spot.x, spot.y) && std::none_of(feet.begin() + (long)first, feet.end(), [&](const Vec3& foot) { return std::hypot(foot.x - spot.x, foot.z - spot.y) < kPodGap; });
            });
            feet.push_back({at.x, terrain_surface_y(*g_world, at.x, at.y), at.y});
        }
    }
    return feet;
}

std::vector<Vec3> s_landings;              // o pe' de cada capsula pousada; vazio = mundo novo
SESSION_STATE(s_landings);

const Vec3& landing_spot(int index) {
    if (s_landings.empty()) s_landings = find_landings();
    return s_landings[(size_t)index];
}

float appears_at(int index) { return 1.5f + kGroupGap * (float)(index / kPodsPerGroup) + 1.5f * place_hash(index, 233); }
float fall_seconds(int index) { return kFallSeconds + kFallMore * (float)(index / kPodsPerGroup) / (float)(kPodGroups - 1); }

// Desce depressa, freia no fim: `u` vai de 0 a 1 na queda.
Vec3 falling(const Vec3& foot, float u) {
    const float left = 1.0f - std::clamp(u, 0.0f, 1.0f), drift = std::pow(left, 1.5f);
    return {foot.x + kDriftX * drift, foot.y + kPodRest + kFallHeight * std::pow(left, 1.7f), foot.z + kDriftZ * drift};
}

bool watching() { return g_progress.mission == kRainMission && in_scene(); }

// A primeira chuva e' a da historia: antes dela o ceu so' se enche de nuvens, e a luta com o Guardiao e' em dia limpo.
void hold_the_rain() {
    weather_allow_wild(false);
    const Weather now = weather_now().kind;
    if (now == Weather::Rain || (now == Weather::DustStorm && g_progress.mission >= kPlantMission)) weather_request(Weather::Calm, 0.0f);
}

// Um baque por grupo, com a primeira capsula dele, e nunca dois colados: sao 26 grupos em meio minuto.
void hear_landings(float before, float now) {
    g_run.pod_quiet -= now - before;
    for (int first = 0; first < kPodGroups * kPodsPerGroup; first += kPodsPerGroup) {
        const float lands = appears_at(first) + fall_seconds(first);
        if (before >= lands || now < lands || g_run.pod_quiet > 0.0f) continue;
        g_run.pod_quiet = kThudGap;
        const Vec3& foot = landing_spot(first);
        const Vec2 from = heard_from(foot.x, foot.z);
        const SoundFrom here(from.x, from.y);
        play_creature_stomp_sound(0.3f, 0.5f + 0.5f * place_hash(first, 239));
    }
}

float toward(float from, float to, float share) { return from + std::remainder(to - from, 360.0f) * share; }     // pelo lado mais curto

}  // namespace

void forget_landings() { s_landings.clear(); }

void call_pods() {
    if (!has(kPodsCalled)) audio_first_rain();
    g_progress.flags |= kPodsCalled;
    play_ui_sound(UiSound::Scan);
}

void update_rain(float dt) {
    if (!has(kPodsCalled)) {
        if (story() && g_progress.mission >= kBeaconMission) hold_the_rain();
        return;
    }
    const float before = g_progress.landing;
    if (before > 0.0f) g_progress.landing = std::min(kLandingSeconds, before + dt);
    else if (watching()) g_progress.landing = 0.01f;
    hear_landings(before, g_progress.landing);
    // O clima nao vai no save: quem abre o jogo no meio dos creditos, mesmo no fim deles, ainda ve' chover.
    if (g_progress.landing < kLandingSeconds || watching()) weather_request(Weather::Rain, 25.0f);
}

bool pod_at(int index, Pod& out) {
    const float u = (g_progress.landing - appears_at(index)) / fall_seconds(index);
    if (u <= 0.0f || !g_world) return false;
    const Vec3& foot = landing_spot(index);
    out.at = falling(foot, u);
    out.from = falling(foot, u - kTrailBack);
    out.above = out.at.y - foot.y;
    out.burn = u >= 1.0f ? 0.0f : 0.45f * smoothstep01(0.0f, 0.08f, u) + 0.55f * smoothstep01(0.50f, 0.85f, u);
    return true;
}

void watch_the_sky(float t, float dt) {
    const float x = std::cos(kFieldAngle), z = std::sin(kFieldAngle), share = std::min(1.0f, 2.5f * dt);
    g_player.rotation = g_player.target_rotation = toward(g_player.rotation, std::atan2(x, z) * (180.0f / kPi), share);
    g_camera.yaw = toward(g_camera.yaw, std::atan2(-x, -z) * (180.0f / kPi), share);
    // Mais para cima que isto, o chao atras dele encurta a camera, e o astronauta cobre o titulo da tela final.
    g_camera.pitch += (5.0f - 13.0f * smoothstep01(0.0f, 5.0f, t) - g_camera.pitch) * share;
    g_camera.distance = 4.6f + 1.4f * smoothstep01(0.0f, 20.0f, t);
    update_camera_for_frame();
}

}  // namespace campaign
