#include "creatures/internal.h"

#include "audio.h"
#include "game_state.h"
#include "modules_building.h"
#include "player_physics.h"
#include "raymath.h"
#include "session_state.h"
#include "weather.h"

extern GameSettings g_settings;

// Sentidos e decisao. Um estado de espirito por vez (Mind::Mood); em combate, cada tipo tem a propria
// funcao. Nenhuma delas mexe em posicao: pedem a steer_to() e start_attack().
namespace creatures {
namespace {

using Mood = Mind::Mood;

constexpr float kRespawnGrace = 5.0f;
constexpr float kSearchSeconds = 7.0f;
constexpr float kWideView = -0.17f;         // cosseno: enxerga 200 graus

struct Noise { float x, z, radius; };
std::vector<Noise> s_noises;
float s_grace = 0.0f, s_time = 0.0f;
bool s_player_sheltered = false;
CreatureTarget s_target;
SESSION_STATE(s_target);
SESSION_STATE(s_noises);
SESSION_STATE(s_player_sheltered);
SESSION_STATE(s_grace);
SESSION_STATE(s_time);

Vector3 player_chest() { return {g_player.pos.x, g_player.pos_y + 0.95f, g_player.pos.y}; }
float player_distance(const Creature& c) { return distance_to(c, g_player.pos.x, g_player.pos.y); }
float yaw_to(const Creature& c, float x, float z) { return std::atan2(z - c.z, x - c.x); }
float yaw_to_player(const Creature& c) { return yaw_to(c, g_player.pos.x, g_player.pos.y); }

void set_mood(Creature& c, Mood mood) {
    if (c.mind.mood == mood) return;
    c.mind.mood = mood;
    c.mind.mood_time = 0.0f;
    c.mind.has_goal = c.mind.in_cover = false;
    c.mind.plan_time = 0.0f;
}

void perceive(Creature& c, float dt) {
    Mind& mind = c.mind;
    const EnemyArchetype& a = enemy_archetype(c.type);
    if (mind.leaving) {
        mind.sees = false;
        return;
    }
    const bool fighting = mind.mood == Mood::Hunt || mind.mood == Mood::Flee;
    if (player_hidden()) {
        mind.sees = false;
        mind.notice = 0.0f;
        mind.lost = 99.0f;
        if (mind.mood != Mood::Roam) set_mood(c, Mood::Roam);
        return;
    }
    // Na tempestade de poeira ela tambem enxerga pouco.
    const float sight = weather_sight(a.detect_range, weather_now().storm);
    const float d = player_distance(c), detect = sight*(fighting ? 1.4f : 1.0f);
    mind.look_wait -= dt;
    if (mind.look_wait <= 0.0f) {
        mind.look_wait = fighting ? 0.15f : 0.22f;
        const bool in_view = facing(c, g_player.pos.x, g_player.pos.y) > kWideView || d < 0.45f*detect;
        mind.sees = !s_player_sheltered && d < detect && in_view && sight_clear({c.x, c.y + habits_of(c.type).eye, c.z}, player_chest());
    }
    bool aware = mind.sees;
    if (mind.sees) {
        // De perto percebe na hora; no limite da vista, demora um pouco.
        mind.notice += dt/(0.12f + 0.95f*d/sight);
    } else {
        mind.notice = std::max(0.0f, mind.notice - 0.35f*dt);
        for (const Noise& noise : s_noises) {
            if (distance_to(c, noise.x, noise.z) > noise.radius) continue;
            if (fighting) {
                aware = true;
            } else {
                mind.known_x = noise.x;
                mind.known_z = noise.z;
                if (mind.mood != Mood::Investigate) set_mood(c, Mood::Investigate);
                else mind.mood_time = std::min(mind.mood_time, 2.0f);
            }
        }
    }
    if (c.hunting) aware = true;
    if (aware) {
        mind.lost = 0.0f;
        mind.known_x = g_player.pos.x;
        mind.known_z = g_player.pos.y;
    } else {
        mind.lost += dt;
    }
    if (!fighting && (mind.notice >= 1.0f || c.hunting)) alert_creature(c);
    if (mind.mood == Mood::Hunt && mind.lost > habits_of(c.type).memory) {
        mind.notice = 0.0f;
        set_mood(c, Mood::Search);
    }
}

void stand(Creature& c, float dt) { advance(c, 0.0f, 0.0f, dt); }

// Anda ate' o ponto olhando para onde vai.
bool walk_to(Creature& c, float x, float z, float speed, float dt) {
    const bool going = steer_to(c, x, z, speed, dt);
    if (going) turn_to(c, c.mind.way, enemy_archetype(c.type).turn_rate, dt);
    return going;
}

bool pick_goal(Creature& c, float x, float z, float radius) {
    for (int i = 0; i < 8; ++i) {
        const float a = random_between(0.0f, 2.0f*PI), r = radius*std::sqrt(random_between(0.05f, 1.0f));
        const float gx = x + r*std::cos(a), gz = z + r*std::sin(a);
        if (distance_to(c, gx, gz) < 1.5f || !place_free(c.type, gx, gz)) continue;
        c.mind.goal_x = gx;
        c.mind.goal_z = gz;
        c.mind.has_goal = true;
        c.mind.plan_time = 14.0f;
        c.mind.stuck = 0.0f;
        return true;
    }
    return false;
}

// Vaga pelo territorio: anda um pouco, para, olha em volta.
void roam(Creature& c, float dt) {
    Mind& mind = c.mind;
    const EnemyArchetype& a = enemy_archetype(c.type);
    if (!mind.has_goal) {
        stand(c, dt);
        c.wander_timer -= dt;
        if (c.wander_timer <= 0.0f && !pick_goal(c, mind.home_x, mind.home_z, mind.home_radius)) c.wander_timer = 1.5f;
        return;
    }
    mind.plan_time -= dt;
    const bool far_from_home = distance_to(c, mind.home_x, mind.home_z) > 1.8f*mind.home_radius;
    if (!walk_to(c, mind.goal_x, mind.goal_z, far_from_home ? 1.5f*a.wander_speed : a.wander_speed, dt) || mind.plan_time <= 0.0f || mind.stuck > 1.2f) {
        mind.has_goal = false;
        c.wander_timer = random_between(1.8f, 5.0f);
    }
}

// Ouviu algo ou perdeu o rastro: vai ate' la' e procura em volta.
void investigate(Creature& c, float dt) {
    Mind& mind = c.mind;
    const EnemyArchetype& a = enemy_archetype(c.type);
    const float pace = mind.mood == Mood::Search ? 0.75f*a.chase_speed : 1.4f*a.wander_speed;
    if (!mind.has_goal) {
        const bool first = mind.plan_time == 0.0f;
        if (first) {
            mind.goal_x = mind.known_x;
            mind.goal_z = mind.known_z;
            mind.has_goal = true;
            mind.plan_time = 10.0f;
            mind.stuck = 0.0f;
        } else {
            stand(c, dt);
            c.wander_timer -= dt;
            if (c.wander_timer <= 0.0f) pick_goal(c, mind.known_x, mind.known_z, 7.0f);
        }
    } else {
        mind.plan_time -= dt;
        if (!walk_to(c, mind.goal_x, mind.goal_z, std::max(pace, a.wander_speed), dt) || mind.plan_time <= 0.0f || mind.stuck > 1.0f) {
            mind.has_goal = false;
            mind.plan_time = -1.0f;
            c.wander_timer = random_between(0.6f, 1.4f);
        }
    }
    if (mind.mood_time > kSearchSeconds + (mind.mood == Mood::Investigate ? 3.0f : 0.0f)) {
        set_mood(c, Mood::Roam);
        c.wander_timer = random_between(0.5f, 2.0f);
    }
}

void flee(Creature& c, float dt) {
    Mind& mind = c.mind;
    const EnemyArchetype& a = enemy_archetype(c.type);
    if (!mind.has_goal) {
        const float away = yaw_to_player(c) + PI + 0.6f*mind.side;
        for (float turn : {0.0f, 0.6f, -0.6f, 1.2f, -1.2f}) {
            const float gx = c.x + 11.0f*std::cos(away + turn), gz = c.z + 11.0f*std::sin(away + turn);
            if (!place_free(c.type, gx, gz)) continue;
            mind.goal_x = gx;
            mind.goal_z = gz;
            mind.has_goal = true;
            break;
        }
    }
    const bool running = mind.has_goal && walk_to(c, mind.goal_x, mind.goal_z, a.chase_speed, dt);
    if (!mind.has_goal) stand(c, dt);
    if (mind.leaving) {
        // Chegou ou empacou: outro ponto, mais longe ainda.
        if (!running || mind.stuck > 0.6f) {
            mind.has_goal = false;
            mind.stuck = 0.0f;
            mind.side = -mind.side;
        }
        return;
    }
    if (!running || mind.mood_time > 3.2f || mind.stuck > 0.6f) set_mood(c, Mood::Hunt);
}

// ---- RASTEJADOR: cerca em anel, poucos atacam por vez, foge uma vez quando ferido. ----
void hunt_crawler(Creature& c, float dt) {
    Mind& mind = c.mind;
    const EnemyArchetype& a = enemy_archetype(c.type);
    int pack = 0, place = 0, leaping = 0;
    for (const Creature& other : g_creatures) {
        if (other.type != EnemyType::Crawler || other.mind.mood != Mood::Hunt) continue;
        if (&other == &c) place = pack;
        ++pack;
        if (other.attack.act == Act::Rush && other.attack.stage != Attack::Stage::Rest) ++leaping;
    }
    if (!mind.spooked && 2*c.hp <= c.max_hp && pack > 1) {
        mind.spooked = true;
        set_mood(c, Mood::Flee);
        return;
    }
    const float d = distance_to(c, mind.known_x, mind.known_z);
    const int turns = 1 + std::clamp(g_settings.difficulty, 0, 2);
    if (mind.sees && c.melee_wait <= 0.0f && d < 3.6f && d > 0.8f && leaping < turns && facing(c, g_player.pos.x, g_player.pos.y) > 0.6f &&
        path_clear(c.type, c.x, c.z, g_player.pos.x, g_player.pos.y)) {
        start_attack(c, Act::Rush, a.attack_windup, 0.36f, 0.42f);
        c.melee_wait = a.attack_cooldown + 1.2f + random_between(0.0f, 0.9f);
        return;
    }
    // O anel gira devagar: ninguem espera a vez parado.
    const float ring = c.melee_wait > 0.8f ? 4.2f : 2.9f, spread = std::clamp(0.45f*d, 0.0f, 1.0f);
    const float angle = 2.0f*PI*(float)place/(float)std::max(pack, 1) + 0.40f*s_time;
    const float reach = d > 8.0f ? 0.4f*d : ring;
    const float x = mind.known_x + reach*spread*std::cos(angle), z = mind.known_z + reach*spread*std::sin(angle);
    if (!steer_to(c, x, z, a.chase_speed, dt)) stand(c, dt);
    turn_to(c, d < 5.0f ? yaw_to(c, mind.known_x, mind.known_z) : mind.way, a.turn_rate, dt);
}

// ---- ESPREITADOR: procura altura e pedra, atira e troca de lugar; de perto, foge. ----
void choose_cover(Creature& c) {
    Mind& mind = c.mind;
    const float bearing = std::atan2(c.z - mind.known_z, c.x - mind.known_x);
    const float player_floor = ground_height(mind.known_x, mind.known_z);
    const Vector3 chest{mind.known_x, player_floor + 0.95f, mind.known_z};
    float best = -1.0e9f;
    mind.has_goal = false;
    for (int i = 0; i < 16; ++i) {
        const float a = bearing + random_between(-1.7f, 1.7f), r = random_between(7.0f, 13.0f);
        const float x = mind.known_x + r*std::cos(a), z = mind.known_z + r*std::sin(a);
        const float walk = distance_to(c, x, z);
        if (walk > 16.0f || !place_free(c.type, x, z)) continue;
        const float floor = ground_height(x, z), ux = std::cos(a), uz = std::sin(a);
        const float wall = std::max(ground_height(x - 1.1f*ux, z - 1.1f*uz), ground_height(x - 1.8f*ux, z - 1.8f*uz)) - floor;
        float score = 0.9f*std::clamp(floor - player_floor, -2.0f, 4.0f) - 0.16f*walk;
        if (wall > 0.45f && wall < 1.5f) score += 2.6f;             // pedra na frente, e da' para atirar por cima
        if (sight_clear({x, floor + 1.75f, z}, chest)) score += 3.0f;
        if (score <= best) continue;
        best = score;
        mind.goal_x = x;
        mind.goal_z = z;
        mind.has_goal = true;
    }
    mind.in_cover = false;
    mind.stuck = 0.0f;
    mind.plan_time = random_between(4.5f, 7.0f);
}

void hunt_stalker(Creature& c, float dt) {
    Mind& mind = c.mind;
    const EnemyArchetype& a = enemy_archetype(c.type);
    const float d = distance_to(c, mind.known_x, mind.known_z), front = facing(c, mind.known_x, mind.known_z);
    mind.plan_time -= dt;
    if (mind.sees && d < habits_of(c.type).reach + 0.1f && c.melee_wait <= 0.0f && front > 0.0f) {
        start_attack(c, Act::Strike, a.attack_windup, 0.14f, 0.40f);
        c.melee_wait = a.attack_cooldown;
        return;
    }
    if (mind.sees && c.ranged_wait <= 0.0f && d > std::max(a.ranged_min_range, 3.2f) && d < a.ranged_range && front > 0.8f && (mind.in_cover || d > 5.5f)) {
        start_attack(c, Act::Shoot, a.ranged_windup, 0.10f, 0.55f);
        c.ranged_wait = a.ranged_cooldown;
        if (rng_next_f01() < 0.55f) mind.plan_time = std::min(mind.plan_time, 0.9f);     // nao fica no mesmo lugar
        return;
    }
    if (d < a.keep_distance) {
        // Recua na diagonal, sem tirar os olhos do jogador.
        mind.has_goal = mind.in_cover = false;
        const float away = yaw_to(c, mind.known_x, mind.known_z) + PI + 0.7f*mind.side;
        if (mind.stuck > 0.35f) {
            mind.side = -mind.side;
            mind.stuck = 0.0f;
        }
        steer_to(c, c.x + 5.0f*std::cos(away), c.z + 5.0f*std::sin(away), a.chase_speed, dt);
        turn_to(c, yaw_to(c, mind.known_x, mind.known_z), a.turn_rate, dt);
        return;
    }
    if (!mind.has_goal || mind.plan_time <= 0.0f || mind.stuck > 1.0f || (mind.in_cover && mind.lost > 1.6f)) choose_cover(c);
    if (!mind.has_goal) {
        steer_to(c, mind.known_x, mind.known_z, d > 9.0f ? a.chase_speed : 0.0f, dt);
        turn_to(c, yaw_to(c, mind.known_x, mind.known_z), a.turn_rate, dt);
        return;
    }
    if (distance_to(c, mind.goal_x, mind.goal_z) < 0.6f) mind.in_cover = true;
    if (mind.in_cover) {
        stand(c, dt);
        turn_to(c, yaw_to(c, mind.known_x, mind.known_z), a.turn_rate, dt);
    } else {
        steer_to(c, mind.goal_x, mind.goal_z, a.chase_speed, dt);
        // Longe corre olhando o caminho; perto, vira-se para atirar.
        turn_to(c, c.ranged_wait < 0.5f || d < 7.0f ? yaw_to(c, mind.known_x, mind.known_z) : mind.way, a.turn_rate, dt);
    }
}

// ---- BRUTO: avanca atras dos paveses, investe em linha reta e fica exposto quando cansa. ----
void hunt_brute(Creature& c, float dt) {
    Mind& mind = c.mind;
    const EnemyArchetype& a = enemy_archetype(c.type);
    const float d = distance_to(c, mind.known_x, mind.known_z), front = facing(c, mind.known_x, mind.known_z);
    if (mind.sees && d < habits_of(c.type).reach && front > 0.35f && c.melee_wait <= 0.0f) {
        start_attack(c, Act::Strike, a.attack_windup, 0.18f, 0.85f);
        c.melee_wait = a.attack_cooldown;
        return;
    }
    if (mind.sees && d > 4.0f && d < 10.5f && front > 0.90f && c.rush_wait <= 0.0f && path_clear(c.type, c.x, c.z, mind.known_x, mind.known_z)) {
        start_attack(c, Act::Rush, a.attack_windup, 1.60f, 1.70f);
        c.rush_wait = random_between(7.0f, 9.5f);
        c.ranged_wait = std::max(c.ranged_wait, 3.5f);
        return;
    }
    if (mind.sees && d > a.ranged_min_range && d < a.ranged_range && front > 0.80f && c.ranged_wait <= 0.0f) {
        start_attack(c, Act::Shoot, a.ranged_windup, 0.18f, 0.80f);
        c.ranged_wait = a.ranged_cooldown + random_between(0.0f, 1.0f);
        return;
    }
    const bool near_by = d < 0.8f*habits_of(c.type).reach;
    if (near_by) stand(c, dt);
    else steer_to(c, mind.known_x, mind.known_z, a.chase_speed, dt);
    turn_to(c, mind.line_open ? yaw_to(c, mind.known_x, mind.known_z) : mind.way, a.turn_rate, dt);
}

// ---- ALFA: caca em circulos, chama a matilha e investe quando se vira para o jogador. ----
void hunt_alpha(Creature& c, float dt) {
    Mind& mind = c.mind;
    const EnemyArchetype& a = enemy_archetype(c.type);
    const float d = distance_to(c, mind.known_x, mind.known_z), front = facing(c, mind.known_x, mind.known_z);
    mind.plan_time -= dt;
    mind.howl_wait -= dt;
    if (mind.howl_wait <= 0.0f && mind.mood_time > 0.6f && d > 4.0f && d < 24.0f) {
        start_attack(c, Act::Howl, 0.70f, 1.30f, 0.50f);
        mind.howl_wait = 40.0f;
        c.rush_wait = std::max(c.rush_wait, 3.5f);
        return;
    }
    if (mind.sees && d < habits_of(c.type).reach && front > 0.2f && c.melee_wait <= 0.0f) {
        start_attack(c, Act::Strike, a.attack_windup, 0.18f, 0.55f);
        c.melee_wait = a.attack_cooldown;
        return;
    }
    const bool lining_up = c.rush_wait <= 0.7f && d < 11.0f;
    if (mind.sees && c.rush_wait <= 0.0f && d > 3.2f && d < 8.5f && front > 0.85f && path_clear(c.type, c.x, c.z, mind.known_x, mind.known_z)) {
        start_attack(c, Act::Rush, a.attack_windup, 0.55f, 0.85f);
        c.rush_wait = random_between(3.6f, 5.6f);
        mind.side = -mind.side;
        return;
    }
    if (d > 14.0f || !mind.line_open || mind.lost > 1.0f) {
        walk_to(c, mind.known_x, mind.known_z, a.chase_speed, dt);
        return;
    }
    if (lining_up) {
        steer_to(c, mind.known_x, mind.known_z, d > 7.5f ? 0.7f*a.chase_speed : 0.25f*a.chase_speed, dt);
        turn_to(c, yaw_to(c, mind.known_x, mind.known_z), a.turn_rate, dt);
        return;
    }
    if (mind.plan_time <= 0.0f || mind.stuck > 0.5f) {
        mind.plan_time = random_between(4.0f, 7.0f);
        if (mind.stuck > 0.5f || rng_next_f01() < 0.4f) mind.side = -mind.side;
        mind.stuck = 0.0f;
    }
    const float around = std::atan2(c.z - mind.known_z, c.x - mind.known_x) + 0.55f*mind.side, ring = 8.0f;
    walk_to(c, mind.known_x + ring*std::cos(around), mind.known_z + ring*std::sin(around), a.chase_speed, dt);
}

// ---- Objeto da missao: chega, encosta e bate ate' alguem impedir. ----
void hunt_object(Creature& c, float dt) {
    const EnemyArchetype& a = enemy_archetype(c.type);
    const float d = distance_to(c, s_target.x, s_target.z) - s_target.radius, reach = habits_of(c.type).radius + 0.9f;
    if (d < reach && c.melee_wait <= 0.0f && facing(c, s_target.x, s_target.z) > 0.5f) {
        start_attack(c, Act::Strike, a.attack_windup, 0.16f, 0.45f);
        c.attack.at_object = true;
        c.attack.aim_x = s_target.x;
        c.attack.aim_z = s_target.z;
        c.melee_wait = a.attack_cooldown + random_between(0.2f, 0.7f);
        return;
    }
    // Cada uma pelo seu lado, para nao se empilharem.
    const float side = std::atan2(c.z - s_target.z, c.x - s_target.x) + 0.15f*c.mind.side, ring = s_target.radius + 0.6f*reach;
    if (d < 0.8f*reach) stand(c, dt);
    else steer_to(c, s_target.x + ring*std::cos(side), s_target.z + ring*std::sin(side), a.chase_speed, dt);
    turn_to(c, d < 3.0f ? yaw_to(c, s_target.x, s_target.z) : c.mind.way, a.turn_rate, dt);
}

}  // namespace

const CreatureTarget& mission_target() { return s_target; }

bool after_object(const Creature& c) {
    if (!s_target.hit || !c.mission || c.mind.leaving || c.mind.angry > 0.0f) return false;
    return (c.type == EnemyType::Crawler || c.type == EnemyType::Brute) && (player_hidden() || player_distance(c) > 4.5f);
}

bool player_hidden() { return s_grace > 0.0f; }

void make_noise(float x, float z, float radius) { s_noises.push_back({x, z, radius}); }

void alert_creature(Creature& c) {
    Mind& mind = c.mind;
    if (player_hidden() || c.type == EnemyType::Guardian) return;
    if (mind.mood != Mood::Hunt && mind.mood != Mood::Flee) {
        set_mood(c, Mood::Hunt);
        mind.look_wait = 0.0f;
        c.rush_wait = std::max(c.rush_wait, random_between(1.2f, 2.8f));
        c.ranged_wait = std::max(c.ranged_wait, random_between(0.6f, 1.6f));
        c.melee_wait = std::max(c.melee_wait, random_between(0.0f, 0.5f));
    }
    mind.notice = 1.0f;
    mind.lost = 0.0f;
    mind.known_x = g_player.pos.x;
    mind.known_z = g_player.pos.y;
}

void send_away(Creature& c) {
    if (c.mind.leaving) return;
    cancel_attack(c);
    c.mission = c.hunting = false;
    c.mind.leaving = true;
    c.mind.sees = false;
    set_mood(c, Mood::Flee);
    c.mind.has_goal = false;
    c.mind.mood_time = 0.0f;
}

bool watch_trapped(Creature& c, float dt) {
    constexpr float kPatience = 20.0f, kBudged = 4.0f;
    Mind& mind = c.mind;
    if (mind.mood == Mood::Flee) return false;
    if (after_object(c) || mind.mood != Mood::Hunt || mind.sees || s_player_sheltered) {
        mind.trapped = 0.0f;
        return false;
    }
    if (mind.trapped <= 0.0f) {
        mind.trap_x = c.x;
        mind.trap_z = c.z;
    }
    mind.trapped += dt;
    if (mind.trapped < kPatience) return false;
    // Quem deu a volta num paredao andou bastante e tem por onde chegar: ganha outro prazo.
    if (distance_to(c, mind.trap_x, mind.trap_z) > kBudged && CreatureReach(c.type, g_player.pos.x, g_player.pos.y).from(c.x, c.z)) {
        mind.trapped = 0.0f;
        return false;
    }
    if (!player_sees(c)) return true;
    mind.trapped = kPatience - 0.5f;        // o jogador esta' olhando: espera ele virar
    return false;
}

void think(Creature& c, float dt) {
    Mind& mind = c.mind;
    if (!mind.settled) {
        mind.settled = true;
        mind.home_x = c.x;
        mind.home_z = c.z;
    }
    mind.mood_time += dt;
    mind.angry = std::max(0.0f, mind.angry - dt);
    perceive(c, dt);
    const bool fighting = !mind.leaving && (mind.mood == Mood::Hunt || mind.mood == Mood::Flee);
    c.state = fighting ? Creature::State::Chasing : Creature::State::Wandering;
    if (c.stun > 0.0f) {
        c.stun -= dt;
        stand(c, dt);
        return;
    }
    if (player_hidden() && !c.attack.at_object && c.attack.act != Act::None && c.attack.stage == Attack::Stage::Wind) cancel_attack(c);
    if (advance_attack(c, dt)) return;
    switch (mind.mood) {
        case Mood::Roam:        roam(c, dt); break;
        case Mood::Investigate:
        case Mood::Search:      investigate(c, dt); break;
        case Mood::Flee:        flee(c, dt); break;
        case Mood::Hunt:
            if (after_object(c)) {
                hunt_object(c, dt);
                break;
            }
            switch (c.type) {
                case EnemyType::Crawler: hunt_crawler(c, dt); break;
                case EnemyType::Stalker: hunt_stalker(c, dt); break;
                case EnemyType::Brute:   hunt_brute(c, dt); break;
                case EnemyType::Alpha:   hunt_alpha(c, dt); break;
                case EnemyType::Guardian: break;
            }
            break;
    }
}

void feed_body(Creature& c, float dt) {
    // Longe e fora da vista o corpo se atualiza a 15 quadros por segundo; ninguem nota e custa um quarto.
    c.body_time += dt;
    const float away = player_distance(c);
    if (away > 55.0f && c.type != EnemyType::Guardian && c.body.ready() && c.body_time < 1.0f/15.0f) return;
    const float step = std::min(c.body_time, 0.1f);
    c.body_time = 0.0f;

    const Mind& mind = c.mind;
    const Attack& attack = c.attack;
    BodyInput input;
    input.position = {c.x, c.y, c.z};
    input.yaw = 90.0f - c.yaw*RAD2DEG;
    input.hop = c.hop;
    input.ground = foothold_height;
    const bool fighting = c.state == Creature::State::Chasing;
    input.alert = fighting ? 1.0f : (mind.mood == Mood::Roam ? 0.0f : 0.5f);
    input.looking = fighting || mind.mood != Mood::Roam || mind.sees;
    input.look = mind.sees || fighting ? player_chest() : Vector3{mind.known_x, c.y + 0.6f, mind.known_z};
    if (c.type == EnemyType::Stalker) input.guard = fighting && mind.in_cover && attack.act == Act::None && c.ranged_wait > 0.35f ? 1.0f : 0.0f;
    if (c.type == EnemyType::Brute) input.guard = fighting && attack.act == Act::None ? 1.0f : 0.0f;
    input.act = attack.act;
    input.side = attack.side;
    if (attack.act != Act::None) {
        input.target = {attack.aim_x, ground_height(attack.aim_x, attack.aim_z), attack.aim_z};
        const float whole = std::max(attack.stage == Attack::Stage::Wind ? attack.wind : (attack.stage == Attack::Stage::Hit ? attack.hit : attack.rest), 0.001f);
        const float t = std::clamp(attack.time/whole, 0.001f, 1.0f);
        (attack.stage == Attack::Stage::Wind ? input.wind : (attack.stage == Attack::Stage::Hit ? input.hit : input.rest)) = t;
    }
    if (c.type == EnemyType::Guardian) boss_feed_body(c, input);
    c.body.update(step, input);

    // Passo pesado se ouve e levanta poeira.
    const int landed = c.body.landed();
    if (landed && (c.type == EnemyType::Brute || c.type == EnemyType::Alpha) && away < 30.0f) {
        const float weight = c.type == EnemyType::Brute ? 0.11f : 0.09f;
        for (int i = 0; i < 4; ++i)
            if (landed >> i & 1) fx_dust(c.body.gait().foot(i).plant, weight + 0.04f*c.body.gait().run(), 2, 0.35f);
        play_creature_stomp_sound(c.type == EnemyType::Brute ? 1.7f : 2.0f, 0.20f*std::clamp(1.0f - away/30.0f, 0.0f, 1.0f)*(0.4f + 0.6f*c.body.gait().run()));
    }
}

void brain_begin_frame(float dt) {
    s_grace = std::max(0.0f, s_grace - dt);
    s_time += dt;
    s_player_sheltered = player_in_base_complex();
    const float speed = std::hypot(g_player.vel.x, g_player.vel.y);
    if (g_player.jetpack_active) make_noise(g_player.pos.x, g_player.pos.y, 25.0f);
    else if (g_player.on_ground && speed > 3.2f) make_noise(g_player.pos.x, g_player.pos.y, 11.0f);
    else if (g_player.on_ground && speed > 0.6f) make_noise(g_player.pos.x, g_player.pos.y, 5.0f);
}

void brain_end_frame() { s_noises.clear(); }

void brain_reset() {
    s_noises.clear();
    s_grace = 0.0f;
}

}  // namespace creatures

void creatures_set_target(const CreatureTarget& target) { creatures::s_target = target; }
void creatures_scatter(float x, float z, float radius) {
    for (Creature& c : g_creatures)
        if (std::hypot(c.x - x, c.z - z) < radius) creatures::send_away(c);
}
void creatures_clear_target() { creatures::s_target = {}; }

void notify_player_respawned() { creatures::s_grace = creatures::kRespawnGrace; }

bool creatures_hunting_player(float radius) {
    if (creatures::player_hidden()) return false;
    return std::any_of(g_creatures.begin(), g_creatures.end(), [&](const Creature& c) {
        return !c.gone && c.state == Creature::State::Chasing && creatures::player_distance(c) < radius;
    });
}
