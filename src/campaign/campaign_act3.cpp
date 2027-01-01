// O que as tres missoes do Ato III tem em comum: preparar o mundo, escapar do perigo e o medidor no alto da tela.

#include "campaign/campaign_act3.h"

#include "campaign/campaign_act4.h"
#include "game_clock.h"
#include "lighting.h"
#include "math_core.h"
#include "player_physics.h"
#include "terrain_surface.h"
#include "ui/hud.h"
#include "world.h"

#include <algorithm>
#include <cmath>

namespace campaign {
namespace {

float away(SitePos at) { return std::hypot(at.x - g_player.pos.x, at.z - g_player.pos.y); }

// O lugar gravado e' a margem; a sonda vai para o gelo mais perto que a sustente por todos os lados.
SitePos place_on_ice(SitePos shore) {
    const World& world = *g_world;
    const auto solid = [&](int x, int z) {
        for (int dz = -6; dz <= 6; dz += 2)
            for (int dx = -6; dx <= 6; dx += 2)
                if (world.get_ground(x + dx, z + dz) != Block::Ice || std::abs(world.height_at(x + dx, z + dz) - world.height_at(x, z)) > 1) return false;
        return walkable(world, x, z);
    };
    SitePos best = shore;
    int best2 = 1 << 20;
    for (int dz = -45; dz <= 45; ++dz)
        for (int dx = -45; dx <= 45; ++dx)
            if (dx * dx + dz * dz < best2 && solid(shore.x + dx, shore.z + dz)) {
                best2 = dx * dx + dz * dz;
                best = shore;
                best.x = (int16_t)(shore.x + dx);
                best.z = (int16_t)(shore.z + dz);
            }
    return best;
}

std::string meters(float distance) { return std::to_string((int)std::ceil(distance)) + " m"; }

// Um medidor por vez: a vida da sonda ou do farol, ou o calor do traje.
void show_gauge() {
    const Step* step = current_step();
    const bool beacon = defending_beacon(), protecting = beacon || (step && step->kind == StepKind::Protect);
    const float heat = g_run.heat;
    if (!protecting && heat < 0.02f) {
        if (g_run.gauge) ui::campanha_medidor(nullptr);
        g_run.gauge = false;
        return;
    }
    ui::Medidor m;
    const float level = std::clamp(protecting ? g_run.object_life : heat, 0.0f, 1.0f);
    m.icone = beacon ? "farol" : protecting ? "sonda" : "calor";
    m.rotulo = beacon ? "FAROL" : protecting ? "SONDA TÉRMICA" : "CALOR NO TRAJE";
    m.v = level;
    m.alarme = protecting ? level < 0.35f : level >= 0.6f;
    m.texto = std::to_string((int)std::lround(level * 100.0f)) + "%";
    if (!protecting && level >= 1.0f) m.texto = "afaste-se";
    ui::campanha_medidor(&m);
    g_run.gauge = true;
}

}  // namespace

static void place_act_three() {
    if (!g_world || !story() && g_progress.mission <= kFireMission && !has(kAct3Ready)) return;
    if (has(kAct3Ready) || !has(kGroundReady) || !site(Site::FrozenLake).valid()) return;
    g_progress.sites[(size_t)Site::FrozenLake] = place_on_ice(site(Site::FrozenLake));
    g_progress.sites[(size_t)Site::Volcano] = place_on_rim(site(Site::Volcano));
    level_ground(site(Site::Nest), 0.0f, 10.0f, 24.0f);
    level_ground(site(Site::Volcano), 0.0f, 3.5f, 11.0f);
    g_progress.flags |= kAct3Ready;
}

void prepare_act_three() {
    forget_lake();
    forget_crater();
    place_act_three();
    lake_floes();                          // levanta o lago inteiro ja' na carga, e nao no primeiro quadro da sonda
}

void update_act_three(float dt) {
    if (!g_world || !site(Site::Panel).valid()) return;
    update_thaw(dt);
    update_nests(dt);
    update_volcano(dt);
    show_gauge();
}

bool escaped(const Step& step) {
    switch (g_progress.mission) {
        case kThawMission: return g_progress.thaw >= 24.0f && !on_lake(g_player.pos.x, g_player.pos.y);
        case kNestMission: return has(kNestsBlown);
        default:           return step.leave == Site::None || away(site(step.leave)) >= step.leave_by;
    }
}

std::string escape_counter(const Step& step) {
    if (g_progress.mission == kThawMission) return on_lake(g_player.pos.x, g_player.pos.y) ? "corra para a margem" : "olhe para o lago";
    if (g_progress.mission == kNestMission) return "explode em " + std::to_string((int)std::ceil(std::max(0.0f, kFuseSeconds - g_progress.fuse))) + " s";
    return step.leave == Site::None ? std::string() : "faltam " + meters(std::max(0.0f, step.leave_by - away(site(step.leave))));
}

bool act_three_calm() {
    if (g_progress.fuse > 0.0f && !has(kNestsBlown)) return false;
    if (has(kLakeThawed) && g_progress.thaw < kThawSeconds && on_lake(g_player.pos.x, g_player.pos.y)) return false;
    if (g_run.heat > 0.5f) return false;
    return g_progress.eruption <= 0.0f || g_progress.eruption >= kEruptionSeconds || away(site(Site::Volcano)) > 150.0f;
}

void act_three_obstacles(std::vector<Obstacle>& out) {
    if (!has(kAct3Ready)) return;
    const auto disc = [&](SitePos at, float radius) { out.push_back({(float)at.x, (float)at.z, radius}); };
    const Step* step = current_step();
    if (g_progress.mission == kThawMission && !has(kLakeThawed) && step && step->kind == StepKind::Protect) disc(site(Site::FrozenLake), 0.9f);
    disc(site(Site::Volcano), 1.05f);
    for (int i = 0; i < kNests; ++i) {
        const NestSpot spot = nest_spot(i);
        out.push_back({spot.x, spot.z, nest_down(i) ? 1.2f : 1.8f});
    }
    if (g_progress.fuse > 0.0f && !has(kNestsBlown)) disc(site(Site::Nest), 0.35f);
}

void act_three_lights(std::vector<Light2D>& out) {
    if (!has(kAct3Ready)) return;
    const auto lamp = [&](float x, float z, float up, float radius, float level, float r, float g, float b) {
        if (std::hypot(x - g_player.pos.x, z - g_player.pos.y) > 150.0f) return;
        out.push_back({x, z, terrain_surface_y(*g_world, x, z) + up, radius, level, r, g, b, false, 0.0f});
    };
    const SitePos lake = site(Site::FrozenLake), rim = site(Site::Volcano), nest = site(Site::Nest);
    if (story() && g_progress.mission == kThawMission && g_progress.step > 0 && g_progress.thaw < kMeltGrace) lamp((float)lake.x, (float)lake.z, 0.9f, 9.0f, 0.75f, 1.0f, 0.55f, 0.22f);
    if (!has(kHasCore)) lamp((float)rim.x, (float)rim.z, 1.6f, 9.0f, 0.85f, 1.0f, 0.52f, 0.18f);
    for (int i = 0; i < kNests; i += 2)
        if (const NestSpot spot = nest_spot(i); !nest_down(i)) lamp(spot.x, spot.z, 0.9f, 7.0f, 0.55f, 1.0f, 0.50f, 0.20f);
    const float after = g_progress.fuse - kFuseSeconds;
    if (after > 0.0f && after < 5.0f) lamp((float)nest.x, (float)nest.z, 3.0f, 34.0f, 2.2f * std::exp(-0.9f * after), 1.0f, 0.62f, 0.28f);
    // O clarao da erupcao na encosta. Luz de ponto so' vale perto do jogador: ela fica do lado da cratera, a' vista dele.
    float cx = 0.0f, cz = 0.0f;
    const float t = g_progress.eruption;
    if (t <= 0.0f || t >= kEruptionSeconds || !crater_center(cx, cz)) return;
    const float dx = cx - g_player.pos.x, dz = cz - g_player.pos.y, d = std::max(1.0f, std::hypot(dx, dz)), beside = std::min(d, 15.0f) / d;
    const float level = smoothstep01(0.0f, 4.0f, t) * (1.0f - smoothstep01(0.75f * kEruptionSeconds, kEruptionSeconds, t)) * (1.0f - smoothstep01(220.0f, 420.0f, d));
    lamp(g_player.pos.x + dx * beside, g_player.pos.y + dz * beside, 8.0f, 40.0f, level * (2.6f + 0.5f * std::sin(animation_cycle(7.0))), 1.0f, 0.55f, 0.26f);
}

}  // namespace campaign
