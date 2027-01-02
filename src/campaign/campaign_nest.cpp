// O ninho: quatro ninhos em volta de um centro, a carga com contagem e o que muda na fauna depois deles.

#include "campaign/campaign_act3.h"

#include "audio.h"
#include "camera.h"
#include "campaign/death.h"
#include "creatures.h"
#include "math_core.h"
#include "player_physics.h"
#include "terrain_surface.h"
#include "vehicle/rover.h"
#include "world.h"

#include <algorithm>
#include <cmath>

extern int g_base_x, g_base_y;

namespace campaign {
namespace {

constexpr int kNestGroup = -77;            // fora da numeracao dos grupos sorteados
constexpr int kNestHp = 420;               // a tiro cai, mas a carga e' muito melhor
constexpr float kNestRing = 6.4f, kNestAwake = 130.0f;
constexpr float kBlastReach = 19.0f;
constexpr uint32_t kAllNests = (1u << kNests) - 1u;

float away(SitePos at) { return std::hypot(at.x - g_player.pos.x, at.z - g_player.pos.y); }
// Os ninhos aparecem e barram o jogador desde que o chao deles fica pronto: valem como alvo desde ai'.
bool in_act() { return has(kAct3Ready) && site(Site::Nest).valid(); }

CreatureNest* nest_at(const NestSpot& spot) {
    for (CreatureNest& nest : g_creature_nests)
        if (nest.group == kNestGroup && std::hypot(nest.x - spot.x, nest.z - spot.z) < 1.0f) return &nest;
    return nullptr;
}

// Os alvos vivem na lista das criaturas; quem lembra qual ja' caiu e' o save.
void keep_nests() {
    for (int i = 0; i < kNests; ++i) {
        if (nest_down(i)) continue;
        const NestSpot spot = nest_spot(i);
        const CreatureNest* nest = nest_at(spot);
        if (!nest) creatures_spawn_nest(kNestGroup, spot.x, spot.z, kNestHp);
        else if (nest->hp <= 0) g_progress.nests |= 1u << i;
    }
    // O destrocado tem modelo proprio: o monte generico sai na hora.
    g_creature_nests.erase(std::remove_if(g_creature_nests.begin(), g_creature_nests.end(),
                                          [](const CreatureNest& nest) { return nest.group == kNestGroup && nest.hp <= 0; }),
                           g_creature_nests.end());
}

void hurt_by_blast(SitePos at) {
    const float d = away(at);
    if (d >= kBlastReach || g_player.hp <= 0) return;
    const int damage = scaled_damage((int)(135.0f * (1.0f - d / kBlastReach) + 6.0f));
    if (rover::driving()) {
        rover::damage((float)damage);
        return;
    }
    g_player.hp = std::max(0, g_player.hp - damage);
    if (g_player.hp == 0) player_died(DeathCause::Blast);
}

void blow() {
    const SitePos at = site(Site::Nest);
    const float x = (float)at.x, z = (float)at.z;
    creatures_explosion(x, terrain_surface_y(*g_world, x, z) + 0.6f, z, 13.0f, 5000);
    creatures_scatter(x, z, 70.0f);        // as que guardavam o ninho; a revoada vem em seguida
    sound_from(x, z, WorldSound::Explosion);
    camera_shake_add(0.8f);
    g_progress.flags |= kNestsBlown;
    g_progress.nests = kAllNests;
    keep_nests();
    refresh_map();
    hurt_by_blast(at);
}

}  // namespace

NestSpot nest_spot(int index) {
    const SitePos at = site(Site::Nest);
    // Nenhum fica na direcao da base, por onde o jogador chega.
    const float turn = std::atan2((float)(g_base_x - at.x), (float)(g_base_y - at.z)) + kPi * (0.25f + 0.5f * (float)index);
    return {(float)at.x + kNestRing * std::sin(turn), (float)at.z + kNestRing * std::cos(turn), turn + 0.8f * (float)index};
}

bool nest_down(int index) { return (g_progress.nests >> index & 1u) != 0; }

void plant_charge() { g_progress.fuse = 0.01f; }

void update_nests(float dt) {
    if (!in_act()) return;
    if (away(site(Site::Nest)) < kNestAwake) keep_nests();
    if (g_progress.fuse > 0.0f && g_progress.fuse < kFuseSeconds + kSmokeSeconds) {
        const float before = g_progress.fuse;
        g_progress.fuse += dt;
        // O bipe aperta no fim da contagem.
        const float beep = before > kFuseSeconds - 4.0f ? 0.5f : 1.0f;
        if (g_progress.fuse < kFuseSeconds && std::floor(before / beep) != std::floor(g_progress.fuse / beep)) sound_from(Site::Nest, WorldSound::FuseBeep);
        if (!has(kNestsBlown) && g_progress.fuse >= kFuseSeconds) blow();
    }
    // Quem mora ali: dormindo na cratera ate' o jogador chegar.
    if (story() && g_progress.mission == kNestMission && !has(kNestsBlown) && !g_run.nest_guard && away(site(Site::Nest)) < 70.0f) {
        g_run.nest_guard = true;
        creatures_spawn_group(EnemyType::Crawler, 3, (float)site(Site::Nest).x, (float)site(Site::Nest).z, 16.0f, false);
    }
}

float wild_share() { return has(kNestsBlown) ? 0.42f : 1.0f; }

bool nest_ground(float x, float z) {
    const SitePos at = site(Site::Nest);
    return has(kNestsBlown) && at.valid() && std::hypot(at.x - x, at.z - z) < 200.0f;
}

}  // namespace campaign
