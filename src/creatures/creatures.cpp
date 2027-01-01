#include "creatures/internal.h"

#include "audio.h"
#include "player_physics.h"
#include "session_state.h"
#include "terrain_surface.h"
#include "world.h"

// O quadro das criaturas, na ordem em que as coisas acontecem.

std::vector<Creature> g_creatures;

namespace creatures {
namespace {

uint32_t s_next_id = 1;
SESSION_STATE(g_creatures);
SESSION_STATE(s_next_id);

// Dois corpos no mesmo lugar se afastam, o leve mais que o pesado; e ninguem fica dentro do jogador.
void keep_apart(float dt) {
    // A 60 quadros por segundo, 0,3 e 0,4 da sobreposicao por quadro.
    const float ease = 1.0f - std::exp(-21.4f*dt), ease_player = 1.0f - std::exp(-30.65f*dt);
    auto nudge = [](Creature& c, float dx, float dz) {
        if (c.hop > 0.0f || !place_free(c.type, c.x + dx, c.z + dz)) return;
        c.x += dx;
        c.z += dz;
    };
    for (size_t i = 0; i < g_creatures.size(); ++i) {
        Creature& a = g_creatures[i];
        const float ra = habits_of(a.type).radius;
        for (size_t k = i + 1; k < g_creatures.size(); ++k) {
            Creature& b = g_creatures[k];
            const float rb = habits_of(b.type).radius, dx = b.x - a.x, dz = b.z - a.z, d = std::hypot(dx, dz), overlap = 0.9f*(ra + rb) - d;
            if (overlap <= 0.0f) continue;
            const float ux = d > 0.01f ? dx/d : 1.0f, uz = d > 0.01f ? dz/d : 0.0f, share = rb*rb/(ra*ra + rb*rb);
            nudge(a, -ease*overlap*share*ux, -ease*overlap*share*uz);
            nudge(b, ease*overlap*(1.0f - share)*ux, ease*overlap*(1.0f - share)*uz);
        }
        const float dx = a.x - g_player.pos.x, dz = a.z - g_player.pos.y, d = std::hypot(dx, dz), overlap = 0.8f*ra + 0.35f - d;
        if (overlap > 0.0f && d > 0.01f && std::fabs(g_player.pos_y - a.y) < 1.5f) nudge(a, ease_player*overlap*dx/d, ease_player*overlap*dz/d);
    }
}

// Verdadeiro quando ela deve sair da lista sem ser abatida.
bool vanished(Creature& c, float dt) {
    if (c.gone) return true;
    const int tx = world_to_tile(c.x), tz = world_to_tile(c.z);
    if (!g_world->in_bounds(tx, tz)) return true;
    if (c.type == EnemyType::Guardian) return false;
    // Longe demais, some: a fauna renasce sozinha e a etapa da campanha repoe a que faltar.
    if (c.group == 0 && distance_to(c, g_player.pos.x, g_player.pos.y) > kDespawnDist) return true;
    if (c.mind.leaving) {
        const float away = distance_to(c, g_player.pos.x, g_player.pos.y);
        if (away > kDespawnDist || ((away > 40.0f || c.mind.mood_time > 30.0f) && !player_sees(c))) return true;
    }
    // Sem passagem ate' o jogador ela seguraria a etapa para sempre; a onda repoe outra.
    if (c.mission && watch_trapped(c, dt)) return true;
    // O chao mudou debaixo dela (degelo, lava que escorreu): tenta sair; se nao der, some.
    c.mind.hazard = tile_open(c.type, tx, tz) ? 0.0f : c.mind.hazard + dt;
    return c.mind.hazard > 4.0f;
}

}  // namespace
}  // namespace creatures

using namespace creatures;

Creature make_creature(EnemyType type, float x, float z) {
    Creature c;
    c.type = type;
    c.id = s_next_id++;
    c.x = x;
    c.z = z;
    c.y = ground_height(x, z);
    c.lift = c.y - terrain_surface_y(*g_world, x, z);
    c.max_hp = c.hp = enemy_archetype(type).max_hp;
    c.mind.side = c.id%2 == 0 ? 1.0f : -1.0f;
    c.body.reset(type);
    return c;
}

void update_creatures(float dt) {
    combat_update(dt);
    fx_update(dt);
    if (!g_world || dt <= 0.0f) return;
    g_creatures.reserve(64);
    nav_begin_frame();
    wild_spawns_update(dt);
    brain_begin_frame(dt);
    for (size_t i = 0; i < g_creatures.size();) {
        if (vanished(g_creatures[i], dt)) {
            g_creatures.erase(g_creatures.begin() + (long)i);
            continue;
        }
        Creature& c = g_creatures[i];           // think() pode chamar reforco e mover a lista: nao usar depois dele
        c.flinch = std::max(0.0f, c.flinch - dt);
        c.hp_bar_timer = std::max(0.0f, c.hp_bar_timer - dt);
        c.melee_wait = std::max(0.0f, c.melee_wait - dt);
        c.ranged_wait = std::max(0.0f, c.ranged_wait - dt);
        c.rush_wait = std::max(0.0f, c.rush_wait - dt);
        if (c.type == EnemyType::Guardian) boss_think(c, dt);
        else think(c, dt);
        ++i;
    }
    keep_apart(dt);
    for (Creature& c : g_creatures) {
        settle_height(c, dt);
        feed_body(c, dt);
    }
    boss_update(dt);
    projectiles_update(dt);
    corpses_update(dt);
    nests_update(dt);
    brain_end_frame();
}

void reset_creature_state() {
    g_creatures.clear();
    combat_reset();
    groups_reset();
    brain_reset();
    boss_clear();
    fx_reset();
    nav_reset();
}
