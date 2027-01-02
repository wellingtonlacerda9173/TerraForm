// O que as tres missoes do Ato IV tem em comum: preparar o mundo, o bloco do save, o que barra o corpo e as luzes.

#include "campaign/campaign_act4.h"

#include "lighting.h"
#include "math_core.h"
#include "player_physics.h"
#include "save_format.h"
#include "terrain_surface.h"
#include "world.h"

#include <algorithm>
#include <cmath>

namespace campaign {
namespace {

// Discos da porta, em metros a partir do pe' dela (frente para a base): os dois macicos, o fundo da camara e as
// folhas laterais. Altos: a porta tem 24 m e o jato nao passa por cima de parede.
struct Wall { float right, front, radius; };
constexpr float kWallHeight = 30.0f;
constexpr Wall kGateWalls[] = {
    {5.3f, -1.5f, 2.2f}, {5.3f, -4.4f, 2.2f}, {5.3f, -7.2f, 2.2f}, {8.0f, -1.5f, 2.2f}, {8.0f, -4.4f, 2.2f}, {8.0f, -7.2f, 2.2f},
    {10.9f, 0.3f, 1.5f}, {12.9f, 3.6f, 1.1f}, {10.3f, -6.6f, 1.7f}, {2.2f, -9.0f, 2.0f}, {0.0f, -8.7f, 1.9f}};
constexpr Wall kGateDoor[] = {{0.9f, -0.8f, 0.85f}, {2.5f, -0.8f, 0.85f}};
constexpr float kPetalDiscs[] = {-1.1f, 0.0f, 1.1f};

void gate_obstacles(std::vector<Obstacle>& out) {
    const auto mirrored = [&](const Wall& wall) {
        for (const float side : {1.0f, -1.0f}) {
            const Vec2 at = beside(Site::Seeder, side * wall.right, kGateFront + wall.front);
            out.push_back({at.x, at.y, wall.radius, kWallHeight});
            if (wall.right == 0.0f) return;
        }
    };
    for (const Wall& wall : kGateWalls) mirrored(wall);
    if (g_run.door < 0.6f)
        for (const Wall& wall : kGateDoor) mirrored(wall);
}

void petal_obstacles(std::vector<Obstacle>& out) {
    for (int i = 0; i < kPetals; ++i) {
        if (g_progress.petals >> i & 1u) continue;
        const Petal petal = arena_petal(i);
        for (const float along : kPetalDiscs)
            out.push_back({petal.x + along * std::cos(petal.yaw), petal.z - along * std::sin(petal.yaw), 0.85f, kPetalHeight});
    }
}

}  // namespace

// Uma vez por mundo, novo ou salvo antes do Ato IV: ninguem viu ainda a Sementeira nem os farois.
void prepare_act_four() {
    forget_landings();
    if (!g_world || has(kAct4Ready) || !has(kGroundReady) || !site(Site::Seeder).valid()) return;
    place_triangle();
    g_progress.flags |= kAct4Ready;
}

void update_act_four(float dt) {
    if (!g_world || !has(kAct4Ready)) return;
    update_beacons(dt);
    update_plant(dt);
    update_rain(dt);
}

void act_four_obstacles(std::vector<Obstacle>& out) {
    if (has(kThermalSuit) && site(Site::CoreStand).valid())
        for (const float right : {-0.75f, 0.0f, 0.75f}) {
            const Vec2 at = beside(Site::CoreStand, right, 0.0f);
            out.push_back({at.x, at.y, 0.55f});
        }
    if (!has(kAct4Ready)) return;
    for (int i = 0; i < kBeacons; ++i)
        if (beacon_lit(i)) out.push_back({(float)site(beacon_site(i)).x, (float)site(beacon_site(i)).z, 0.95f, 8.0f});
    gate_obstacles(out);
    petal_obstacles(out);
    constexpr float kPodsNear = 120.0f;        // as 312 virariam colunas na fisica do rover; bastam as que o jogador alcanca
    for (int i = 0; i < kPodGroups * kPodsPerGroup && g_progress.landing > 0.0f; ++i)
        if (Pod pod{}; pod_at(i, pod) && pod.burn <= 0.0f && player_distance(pod.at.x, pod.at.z) < kPodsNear) out.push_back({pod.at.x, pod.at.z, 1.95f});
}

void act_four_lights(std::vector<Light2D>& out) {
    if (!g_world || !site(Site::CoreStand).valid()) return;
    const auto lamp = [&](Vec2 at, float up, float radius, float level, float r, float g, float b) {
        if (level <= 0.0f || std::hypot(at.x - g_player.pos.x, at.y - g_player.pos.y) > 150.0f) return;
        out.push_back({at.x, at.y, terrain_surface_y(*g_world, at.x, at.y) + up, radius, level, r, g, b, false, 0.0f});
    };
    if (has(kThermalSuit) && !has(kBeaconsTaken)) lamp(beside(Site::CoreStand, 0.7f, 0.0f), 1.6f, 9.0f, 0.80f, 1.0f, 0.60f, 0.24f);
    if (!has(kAct4Ready)) return;
    for (int i = 0; i < kBeacons; ++i) {
        const float on = smoothstep01(kBeaconOpenSeconds - 0.3f, kBeaconOpenSeconds + 0.6f, g_progress.beacon[(size_t)i]);
        // A lampada fica a 8 m; a luz de ponto desce um pouco, para o chao em volta nao ficar escuro.
        lamp(beside(beacon_site(i), 0.0f, 1.8f), 5.2f, 34.0f, 1.25f * on, 0.50f, 1.0f, 0.78f);
    }
    if (beacons_lit() < kBeacons) return;
    const float power = has(kPlantOn) ? smoothstep01(0.0f, 4.0f, g_progress.plant) : 0.0f;
    lamp(beside(Site::Seeder, 0.0f, kGateFront + 5.0f), 7.0f, 26.0f, 0.85f + 0.5f * power, 0.45f, 1.0f, 0.78f);
    lamp(beside(Site::Seeder, 0.0f, 0.5f), 3.2f, 12.0f, 0.7f + 0.8f * power, 0.55f, 1.0f, 0.66f);
}

// ============================================================================ save

void write_act_four(SaveWriter& out) {
    for (const float lit : g_progress.beacon) out.put(lit);
    out.put(g_progress.plant);
    out.put(g_progress.landing);
    out.put(g_progress.petals);
}

void read_act_four(SaveReader& in, Progress& saved) {
    Progress read = saved;
    for (float& lit : read.beacon) in.get(lit);
    in.get(read.plant);
    in.get(read.landing);
    in.get(read.petals);
    if (!in.ok()) return;
    for (float* time : {&read.beacon[0], &read.beacon[1], &read.beacon[2], &read.plant, &read.landing})
        if (!(*time >= 0.0f && *time < 1e6f)) *time = 0.0f;
    saved = read;
}

}  // namespace campaign
