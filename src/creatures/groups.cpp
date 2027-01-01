#include "creatures/internal.h"

#include "audio.h"
#include "camera.h"
#include "campaign/campaign.h"
#include "game_state.h"
#include "interiors.h"
#include "physics/physics.h"
#include "player_physics.h"
#include "raymath.h"
#include "render_primitives.h"
#include "save_data.h"
#include "session_state.h"
#include "world.h"


std::vector<CreatureNest> g_creature_nests;
SESSION_STATE(g_creature_nests);

// De onde as criaturas saem: a fauna solta, os grupos que a campanha pede e os ninhos.
namespace creatures {
namespace {

// Intervalo pedido pelo jogador ("quero mais inimigos"); a noite continua sendo a hora delas.
constexpr float kSpawnMinInterval = 14.0f, kSpawnMaxInterval = 38.0f;
constexpr float kSpawnMinDist = 20.0f, kSpawnMaxDist = 45.0f;
constexpr float kNightSpawnGate = 0.15f;
constexpr float kBaseMargin = 30.0f;            // nasce longe da base, nao na porta dela
constexpr float kNestRadius = 1.45f;

float s_spawn_wait = -1.0f;
bool s_wild = true;
int s_next_group = 1;
SESSION_STATE(s_spawn_wait);
SESSION_STATE(s_wild);
SESSION_STATE(s_next_group);
CreatureKilledListener s_listener = nullptr;
SESSION_STATE(s_listener);

// A FAUNA ACOMPANHA A TERRAFORMACAO (pedido do jogador), e toda fase tem variedade desde o inicio: o que
// muda e' a proporcao. O Bruto em Congelado e' um encontro de FUGIR, nao de matar; o Alfa so' entra a
// partir de Aquecimento, quando o jogador ja' pode ter a Mk II.
EnemyType pick_wild_type() {
    static const int kWeights[5][kEnemyTypeCount] = {
        /* Frozen      */ { 60, 32,  8,  0 },
        /* Warming     */ { 46, 34, 18,  2 },
        /* Thawing     */ { 36, 33, 25,  6 },
        /* Habitable   */ { 26, 30, 32, 12 },
        /* Terraformed */ { 18, 26, 36, 20 },
    };
    const int* row = kWeights[std::clamp((int)g_phase, 0, 4)];
    int roll = (int)(rng_next_u32()%100u);
    for (int i = 0; i < kEnemyTypeCount; ++i) {
        roll -= row[i];
        if (roll < 0) return (EnemyType)i;
    }
    return EnemyType::Crawler;
}

void spawn_wild() {
    const EnemyType type = pick_wild_type();
    float x = 0.0f, z = 0.0f;
    if (!find_spawn_place(type, g_player.pos.x, g_player.pos.y, kSpawnMinDist, kSpawnMaxDist, true, x, z) || campaign::nest_ground(x, z)) return;
    // Rastejador anda em bando, dentro do mesmo teto de criaturas.
    int pack = type == EnemyType::Crawler ? 2 + (int)(rng_next_u32()%2u) : 1;
    pack = std::min(pack, std::max(1, (int)std::lround((float)kMaxCreatures*campaign::wild_share())) - (int)g_creatures.size());
    for (int i = 0; i < pack; ++i) {
        float px = x, pz = z;
        if (i > 0 && !find_spawn_place(type, x, z, 1.0f, 3.5f, true, px, pz)) break;
        Creature c = make_creature(type, px, pz);
        c.yaw = random_between(-PI, PI);
        g_creatures.push_back(c);
    }
}

void nest_falls(CreatureNest& nest) {
    nest.fallen = 0.001f;
    const Vector3 at{nest.x, nest.y + 0.7f, nest.z};
    fx_flash(at, 1.2f, {1.0f, 0.55f, 0.25f}, 0.20f);
    fx_chips(at, {0.0f, 1.0f, 0.0f}, 26, 0.11f, {0.30f, 0.20f, 0.17f});
    fx_dust({nest.x, nest.y, nest.z}, 0.9f, 12, 2.4f);
    fx_scorch({nest.x, nest.y, nest.z}, 1.7f);
    fx_shake(0.4f, at);
    sound_at(play_creature_death_sound, 0.5f, nest.x, nest.z);
    if (s_listener) s_listener({EnemyType::Crawler, nest.group, nest.group != 0, true, nest.x, nest.y, nest.z});
}

}  // namespace

bool player_could_see(float x, float z, float height) {
    const Vector3 to{x, ground_height(x, z) + height, z};
    Vector3 eye = v3(g_camera.position);
    if (std::hypot(eye.x - g_player.pos.x, eye.z - g_player.pos.y) > 100.0f) eye = {g_player.pos.x, g_player.pos_y + 1.7f, g_player.pos.y};
    const float fx = g_camera.target.x - g_camera.position.x, fz = g_camera.target.z - g_camera.position.z, f = std::hypot(fx, fz);
    const float dx = to.x - eye.x, dz = to.z - eye.z, d = std::hypot(dx, dz);
    // 62 graus para cada lado: a borda da tela em 16:9, com folga.
    if (f > 0.01f && d > 4.0f && (dx*fx + dz*fz)/(d*f) < 0.47f) return false;
    return sight_clear(eye, to);
}

bool player_sees(const Creature& c) {
    const float scale = enemy_archetype(c.type).scale;
    return player_could_see(c.x, c.z, 0.3f*scale) || player_could_see(c.x, c.z, 0.9f*scale);
}

bool find_spawn_place(EnemyType type, float x, float z, float near_radius, float far_radius, bool hidden, float& out_x, float& out_z) {
    for (int i = 0; i < 28; ++i) {
        const float a = random_between(0.0f, 2.0f*PI), r = random_between(near_radius, far_radius);
        const float px = x + r*std::cos(a), pz = z + r*std::sin(a);
        if (std::hypot(px - (float)g_base_x, pz - (float)g_base_y) < kBaseMargin || !place_free(type, px, pz)) continue;
        bool crowded = false;
        for (const Creature& other : g_creatures)
            crowded = crowded || distance_to(other, px, pz) < habits_of(type).radius + habits_of(other.type).radius;
        if (crowded) continue;
        const float height = 0.6f*enemy_archetype(type).scale;
        if (hidden && (std::hypot(px - g_player.pos.x, pz - g_player.pos.y) < 12.0f || player_could_see(px, pz, height))) continue;
        out_x = px;
        out_z = pz;
        return true;
    }
    return false;
}

void wild_spawns_update(float dt) {
    if (s_spawn_wait < 0.0f) s_spawn_wait = random_between(kSpawnMinInterval, kSpawnMaxInterval);
    s_spawn_wait -= dt;
    if (s_spawn_wait > 0.0f) return;
    // Com os ninhos destruidos a regiao fica mais vazia para sempre.
    const float share = campaign::wild_share();
    const int most = std::max(1, (int)std::lround((float)kMaxCreatures*share));
    s_spawn_wait = random_between(kSpawnMinInterval, kSpawnMaxInterval)/share;
    const float night = compute_night_alpha(std::fmod(g_day_time, kDayLength)/kDayLength);
    // Dentro de uma sala do distrito o surgimento cairia no proprio laboratorio ou dormitorio.
    const BossStage boss = boss_state().stage;
    if (s_wild && campaign::wild_creatures() && (boss == BossStage::None || boss == BossStage::Dead) && (int)g_creatures.size() < most && night > kNightSpawnGate &&
        interior_at(g_player.pos.x, g_player.pos.y) < 0)
        spawn_wild();
}

void report_kill(const Creature& c) {
    campaign::on_creature_killed(c);
    if (s_listener) s_listener({c.type, c.group, c.mission, false, c.x, c.y, c.z});
}

bool nest_ray(Vector3 origin, Vector3 way, float reach, float& distance, size_t& index) {
    bool found = false;
    distance = reach;
    for (size_t i = 0; i < g_creature_nests.size(); ++i) {
        const CreatureNest& nest = g_creature_nests[i];
        if (nest.hp <= 0) continue;
        const Vector3 rel = Vector3Subtract({nest.x, nest.y + 0.55f, nest.z}, origin);
        const float along = Vector3DotProduct(rel, way), gap = Vector3LengthSqr(rel) - along*along;
        if (along < 0.2f || gap > kNestRadius*kNestRadius) continue;
        const float enter = along - std::sqrt(kNestRadius*kNestRadius - gap);
        if (enter >= distance) continue;
        distance = std::max(enter, 0.1f);
        index = i;
        found = true;
    }
    return found;
}

void wound_nest(size_t index, int damage, Vector3 at) {
    CreatureNest& nest = g_creature_nests[index];
    if (nest.hp <= 0) return;
    nest.hp -= damage;
    nest.hurt = 0.25f;
    sound_at(play_creature_hit_light_sound, 0.7f, nest.x, nest.z);
    fx_chips(at, {0.0f, 0.7f, 0.0f}, 5, 0.05f, {0.30f, 0.20f, 0.17f});
    if (nest.hp <= 0) nest_falls(nest);
    // Mexer no ninho acorda quem mora perto.
    for (Creature& c : g_creatures)
        if (distance_to(c, nest.x, nest.z) < 25.0f) alert_creature(c);
}

void nests_update(float dt) {
    for (size_t i = 0; i < g_creature_nests.size();) {
        CreatureNest& nest = g_creature_nests[i];
        nest.hurt = std::max(0.0f, nest.hurt - dt);
        if (nest.fallen > 0.0f) nest.fallen += dt;
        if (nest.fallen > 30.0f) g_creature_nests.erase(g_creature_nests.begin() + (long)i);
        else ++i;
    }
}

// Monte de casulos meio enterrados, com as bocas acesas enquanto vive.
void draw_nests(gfx::Pass pass) {
    static const Vector3 kPods[] = {{0.0f, 0.42f, 0.0f}, {0.72f, 0.24f, 0.18f}, {-0.58f, 0.28f, 0.42f}, {-0.30f, 0.20f, -0.70f}, {0.46f, 0.16f, -0.60f}, {0.10f, 0.14f, 0.86f}};
    static const float kSize[] = {0.72f, 0.46f, 0.52f, 0.44f, 0.36f, 0.34f};
    for (const CreatureNest& nest : g_creature_nests) {
        if (nest.group < 0) continue;       // os da campanha tem modelo proprio (campaign_act3_draw.cpp)
        if (!gfx::visible({nest.x, nest.y + 0.5f, nest.z}, 1.8f)) continue;
        const bool alive = nest.hp > 0;
        const float sag = alive ? 1.0f : std::max(0.35f, 1.0f - 1.6f*nest.fallen);
        for (int i = 0; i < 6; ++i) {
            const float shade = 0.85f + 0.06f*(float)(i%3);
            render_sphere_3d(nest.x + kPods[i].x, nest.y + kPods[i].y*sag, nest.z + kPods[i].z, kSize[i]*(0.6f + 0.4f*sag),
                             0.23f*shade, 0.15f*shade, 0.13f*shade, 1.0f);
        }
        if (!alive || pass != gfx::Pass::Opaque) continue;
        gfx::Emissive bright(1.2f + 5.0f*nest.hurt);
        for (int i = 0; i < 6; ++i) {
            const float a = 1.1f*(float)i + 0.4f, r = 0.30f*kSize[i];
            render_sphere_3d(nest.x + kPods[i].x + 0.72f*kSize[i]*std::cos(a), nest.y + kPods[i].y + 0.55f*kSize[i], nest.z + kPods[i].z + 0.72f*kSize[i]*std::sin(a),
                             r, 1.0f, 0.42f, 0.16f, 1.0f);
        }
    }
}

void groups_reset() { g_creature_nests.clear(); }

}  // namespace creatures

using namespace creatures;

bool creatures_can_appear(EnemyType type, float x, float z, bool unseen) {
    return place_free(type, x, z) && (!unseen || !player_could_see(x, z, 0.6f*enemy_archetype(type).scale));
}

int creatures_new_group() { return s_next_group++; }

int creatures_add_to_group(int group, EnemyType type, int count, float x, float z, float radius, bool alert) {
    if (!g_world || (int)type >= kEnemyTypeCount) return 0;     // o Guardiao so' vem por boss_spawn()
    int placed = 0;
    for (int i = 0; i < count; ++i) {
        float px = 0.0f, pz = 0.0f;
        // Fora da vista perto do ponto; se nao der, mais longe; em ultimo caso, onde couber.
        if (!find_spawn_place(type, x, z, 0.0f, radius, true, px, pz) && !find_spawn_place(type, x, z, radius, 2.0f*radius + 10.0f, true, px, pz) &&
            !find_spawn_place(type, x, z, 0.5f*radius, 2.0f*radius + 14.0f, false, px, pz)) break;
        Creature c = make_creature(type, px, pz);
        c.yaw = std::atan2(z - pz, x - px);
        c.group = group;
        c.hunting = alert;
        c.mind.settled = true;
        c.mind.home_x = x;
        c.mind.home_z = z;
        c.mind.home_radius = std::max(radius, 6.0f);
        g_creatures.push_back(c);
        if (alert) alert_creature(g_creatures.back());
        ++placed;
    }
    return placed;
}

int creatures_spawn_group(EnemyType type, int count, float x, float z, float radius, bool alert) {
    const int group = creatures_new_group();
    creatures_add_to_group(group, type, count, x, z, radius, alert);
    return group;
}

int creatures_alive(int group) {
    int alive = 0;
    for (const Creature& c : g_creatures) alive += c.group == group && !c.gone && c.hp > 0 ? 1 : 0;
    for (const CreatureNest& nest : g_creature_nests) alive += nest.group == group && nest.hp > 0 ? 1 : 0;
    return alive;
}

void creatures_remove_group(int group) {
    for (Creature& c : g_creatures) c.gone = c.gone || c.group == group;
    g_creature_nests.erase(std::remove_if(g_creature_nests.begin(), g_creature_nests.end(), [&](const CreatureNest& nest) { return nest.group == group; }),
                           g_creature_nests.end());
}

void creatures_dismiss_mission() {
    for (Creature& c : g_creatures)
        if (c.mission && c.type != EnemyType::Guardian) send_away(c);
}

void creatures_set_wild_spawns(bool enabled) { s_wild = enabled; }
void creatures_on_killed(CreatureKilledListener listener) { s_listener = listener; }

void creatures_spawn_nest(int group, float x, float z, int hp) {
    if (g_world) g_creature_nests.push_back({x, ground_height(x, z), z, hp, hp, group, 0.0f, 0.0f});
}

float creatures_struck(float x, float z, float heading, float half_width, float half_length, float vel_x, float vel_z, int damage) {
    // Rastejador, Espreitador, Bruto, Alfa, Guardiao.
    constexpr float kWeight[kAllEnemyTypes] = {25.0f, 90.0f, 700.0f, 1100.0f, 20000.0f};
    const float s = std::sin(heading*DEG2RAD), co = std::cos(heading*DEG2RAD), fast = std::max(std::hypot(vel_x, vel_z), 0.01f);
    float weight = 0.0f;
    for (size_t i = g_creatures.size(); i-- > 0;) {
        Creature& c = g_creatures[i];
        const float dx = c.x - x, dz = c.z - z, side = std::fabs(dx*co - dz*s), front = std::fabs(dx*s + dz*co);
        const float away = std::hypot(std::max(0.0f, side - half_width), std::max(0.0f, front - half_length));
        if (c.gone || away > habits_of(c.type).radius || dx*vel_x + dz*vel_z <= 0.0f) continue;
        weight += kWeight[(int)c.type];
        const Vector3 at{c.x, c.y + 0.4f*enemy_archetype(c.type).scale, c.z}, way{vel_x/fast, 0.25f, vel_z/fast};
        fx_dust({c.x, c.y, c.z}, 0.35f, 8, 0.3f*fast);
        sound_at(play_creature_stomp_sound, 1.2f, c.x, c.z);
        float dealt = (float)damage;
        bool weak = false;
        if (c.type == EnemyType::Guardian) dealt = boss_damage(c, Part::Body, -1, dealt, weak);
        wound(i, std::max(1, (int)std::lround(dealt)), at, way, 0.9f*fast, Part::Body, -1);
    }
    if (weight > 0.0f) make_noise(x, z, 30.0f);
    return weight;
}

void creatures_explosion(float x, float y, float z, float radius, int damage) {
    const Vector3 at{x, y, z};
    physics::explosion({x, y, z}, 1.6f*radius, 90.0f*radius);
    fx_flash(at, 0.5f*radius, {1.0f, 0.70f, 0.35f}, 0.22f);
    fx_sparks(at, {0.0f, 0.8f, 0.0f}, 30, 9.0f, {1.0f, 0.65f, 0.28f});
    fx_dust({x, ground_height(x, z), z}, 0.3f*radius, 16, 0.9f*radius);
    fx_scorch({x, ground_height(x, z), z}, 0.4f*radius);
    fx_shake(0.9f, at);
    make_noise(x, z, 60.0f);
    for (size_t i = g_creatures.size(); i-- > 0;) {
        Creature& c = g_creatures[i];
        const float d = std::max(0.0f, distance_to(c, x, z) - habits_of(c.type).radius);
        if (d > radius || c.gone) continue;
        const Vector3 way = Vector3Normalize({c.x - x, 0.3f, c.z - z});
        float dealt = (float)damage*(1.0f - 0.6f*d/radius);
        bool weak = false;
        if (c.type == EnemyType::Guardian) dealt = boss_damage(c, Part::Body, -1, dealt, weak);
        wound(i, std::max(1, (int)std::lround(dealt)), {c.x, c.y + 0.4f*enemy_archetype(c.type).scale, c.z}, way, 7.0f, Part::Body, -1);
    }
    for (size_t i = 0; i < g_creature_nests.size(); ++i)
        if (std::hypot(g_creature_nests[i].x - x, g_creature_nests[i].z - z) < radius + kNestRadius)
            wound_nest(i, damage, {g_creature_nests[i].x, g_creature_nests[i].y + 0.6f, g_creature_nests[i].z});
}
