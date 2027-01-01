#include "verify_creatures.h"

#include "camera.h"
#include "creatures/internal.h"
#include "game_state.h"
#include "input.h"
#include "inventory_crafting.h"
#include "player_physics.h"
#include "raymath.h"
#include "terrain_surface.h"
#include "ui/hud.h"
#include "verify_places.h"
#include "world.h"

#include <algorithm>
#include <functional>

extern float g_day_time;
extern int g_base_x, g_base_y;

using namespace creatures;

namespace {

constexpr float kStep = 1.0f/60.0f;

// ============= Lugar =============

Spot clear_ground(int radius) { return nearest_open_ground({g_base_x, g_base_y + 150}, radius); }

// Campo de prova: chao liso, ou uma ladeira que sobe para +x.
Spot proving_ground(float degrees) {
    const Spot middle = clear_ground(8);
    const int base = g_world->height_at(middle.x, middle.z);
    for (int dz = -34; dz <= 34; ++dz)
        for (int dx = -60; dx <= 60; ++dx) {
            const int x = middle.x + dx, z = middle.z + dz;
            if (!g_world->in_bounds(x, z)) continue;
            g_world->set(x, z, Block::Air);
            g_world->set_ground(x, z, Block::Dirt);
            g_world->set_height(x, z, (int16_t)(base + (int)std::lround(std::tan(degrees*DEG2RAD)*(float)dx/kHeightScale)));
        }
    return middle;
}

void put_player(float x, float z) {
    g_player.pos = {x, z};
    g_player.pos_y = ground_height(x, z);
    g_player.vel = {};
    g_player.hp = 100;
}

void look(float x, float z, float heading, float pitch, float distance) {
    put_player(x, z);
    g_player.rotation = g_player.target_rotation = heading;
    teleport_player_to(world_to_tile(x), world_to_tile(z));
    g_camera.yaw = heading + 180.0f;
    g_camera.pitch = pitch;
    g_camera.distance = distance;
    g_day_time = 0.5f*kDayLength;
}

// ============= Folhas de quadros =============

enum class Film { Walk, Run, Climb, Strike, Rush, Shoot, Howl, Stomp, Sweep, Beam, Death };

struct Sheet {
    float spacing;              // entre um quadro e o seguinte
    float distance;             // da camera
};
// Rastejador, Espreitador, Bruto, Alfa, Guardiao.
constexpr Sheet kSheets[kAllEnemyTypes] = {{1.15f, 6.0f}, {2.4f, 11.0f}, {3.8f, 15.0f}, {5.4f, 22.0f}, {14.0f, 60.0f}};

Creature* only_one(EnemyType type) {
    for (Creature& c : g_creatures)
        if (c.type == type) return &c;
    return nullptr;
}

// Roda o jogo de verdade, so' com criaturas, ate' `done` ou o tempo acabar.
void run(float seconds, const std::function<bool()>& done) {
    for (float t = 0.0f; t < seconds && !done(); t += kStep) {
        g_player.hp = 100;
        g_player.vel = {};
        update_creatures(kStep);
    }
}

Creature& begin(EnemyType type, float x, float z, float yaw) {
    reset_creature_state();
    if (type == EnemyType::Guardian) {
        if (!boss_spawn(x, z)) throw SceneError("o Guardiao nao coube no campo de prova");
        run(12.0f, [] { return boss_state().stage == BossStage::Fighting; });
    } else {
        g_creatures.push_back(make_creature(type, x, z));
        g_creatures.back().group = 1;       // de um grupo: nao some com o jogador longe
    }
    Creature& c = *only_one(type);
    c.yaw = yaw;
    return c;
}

// Seis momentos de uma passada completa, ja' em ritmo.
std::vector<Creature> film_march(EnemyType type, Spot middle, bool running) {
    Creature& c = begin(type, (float)middle.x - 40.0f, (float)middle.z, 0.0f);
    std::vector<Creature> film;
    // O jogador fica longe na frente: a criatura vem na direcao dele; andando, so' passeia para la'.
    // O Guardiao so' persegue quem esta' na arena dele.
    if (type == EnemyType::Guardian) put_player(c.x + 27.0f, c.z);
    else put_player((float)middle.x + (running ? 45.0f : 400.0f), (float)middle.z);
    if (running && type != EnemyType::Guardian) {
        c.hunting = true;
        alert_creature(c);
    } else if (type != EnemyType::Guardian) {
        c.mind.settled = c.mind.has_goal = true;
        c.mind.goal_x = (float)middle.x + 40.0f;
        c.mind.goal_z = (float)middle.z;
        c.mind.home_x = c.x;
        c.mind.home_z = c.z;
        c.mind.home_radius = 200.0f;
        c.mind.plan_time = 60.0f;
    }
    run(running ? 2.0f : 3.0f, [] { return false; });
    float before = only_one(type)->body.gait().phase();
    run(8.0f, [&] {
        const float now = only_one(type)->body.gait().phase(), mark = (float)film.size()/6.0f;
        const bool crossed = film.empty() ? now < before : now >= mark && now > before - 0.5f;
        if (crossed && film.size() < 6) film.push_back(*only_one(type));
        before = now;
        return film.size() == 6;
    });
    return film;
}

std::vector<Creature> film_attack(EnemyType type, Spot middle, Act act) {
    Creature& c = begin(type, (float)middle.x, (float)middle.z, 0.0f);
    const bool boss = type == EnemyType::Guardian;
    float away = 0.7f*habits_of(type).reach;
    if (act == Act::Rush) away = type == EnemyType::Crawler ? 3.0f : (boss ? 14.0f : 7.5f);
    if (act == Act::Shoot || act == Act::Howl) away = 9.0f;
    if (act == Act::Stomp || act == Act::Beam) away = 9.0f;
    if (act == Act::Sweep) away = -7.0f;
    if (boss && act == Act::Beam) c.hp = c.max_hp*6/10;
    if (boss && act == Act::Rush) c.hp = c.max_hp*3/10;
    put_player(c.x + away, c.z);
    if (!boss) {
        c.hunting = true;
        alert_creature(c);
    }
    run(40.0f, [&] {
        const Creature* now = only_one(type);
        // O jogador fica sempre a' mesma distancia, na frente (ou atras, para a cauda).
        if (now->attack.act != act) put_player(now->x + away*std::cos(now->yaw), now->z + away*std::sin(now->yaw));
        return now->attack.act == act;
    });
    if (only_one(type)->attack.act != act) throw SceneError("o golpe nao aconteceu");
    // Preparar (2), bater (2), recompor (2).
    static const struct { Attack::Stage stage; float at; } kMoments[] = {
        {Attack::Stage::Wind, 0.35f}, {Attack::Stage::Wind, 0.92f}, {Attack::Stage::Hit, 0.30f},
        {Attack::Stage::Hit, 0.85f}, {Attack::Stage::Rest, 0.30f}, {Attack::Stage::Rest, 0.85f}};
    std::vector<Creature> film;
    run(12.0f, [&] {
        const Creature* now = only_one(type);
        while (film.size() < 6) {
            const auto& moment = kMoments[film.size()];
            const Attack& attack = now->attack;
            const float whole = attack.stage == Attack::Stage::Wind ? attack.wind : (attack.stage == Attack::Stage::Hit ? attack.hit : attack.rest);
            const bool past = attack.act != act || attack.stage > moment.stage || (attack.stage == moment.stage && attack.time >= moment.at*whole);
            if (!past) break;
            film.push_back(*now);
        }
        return film.size() == 6;
    });
    return film;
}

std::vector<Creature> film_death(EnemyType type, Spot middle) {
    film_march(type, middle, type != EnemyType::Guardian);
    for (size_t i = 0; i < g_creatures.size(); ++i)
        if (g_creatures[i].type == type) {
            const Creature& c = g_creatures[i];
            wound(i, 99999, {c.x, c.y + 0.5f, c.z}, Vector3Normalize({-0.8f, -0.1f, 0.6f}), 2.6f, Part::Body, -1);
            break;
        }
    const float pace = type == EnemyType::Guardian ? 2.6f : 1.0f;
    static const float kMoments[] = {0.10f, 0.35f, 0.60f, 0.90f, 1.30f, 2.6f};
    std::vector<Creature> film;
    float clock = 0.0f;
    run(12.0f, [&] {
        while (film.size() < 6 && clock >= kMoments[film.size()]*pace) film.push_back(g_corpses.front().creature);
        clock += kStep;
        return film.size() == 6;
    });
    return film;
}

template <EnemyType type, Film what, bool side>
void prepare_sheet() {
    const Spot middle = proving_ground(what == Film::Climb ? 22.0f : 0.0f);
    std::vector<Creature> film;
    switch (what) {
        case Film::Walk:   film = film_march(type, middle, false); break;
        case Film::Run:
        case Film::Climb:  film = film_march(type, middle, true); break;
        case Film::Strike: film = film_attack(type, middle, Act::Strike); break;
        case Film::Rush:   film = film_attack(type, middle, Act::Rush); break;
        case Film::Shoot:  film = film_attack(type, middle, Act::Shoot); break;
        case Film::Howl:   film = film_attack(type, middle, Act::Howl); break;
        case Film::Stomp:  film = film_attack(type, middle, Act::Stomp); break;
        case Film::Sweep:  film = film_attack(type, middle, Act::Sweep); break;
        case Film::Beam:   film = film_attack(type, middle, Act::Beam); break;
        case Film::Death:  film = film_death(type, middle); break;
    }
    if (film.size() != 6) throw SceneError("o movimento terminou antes dos 6 quadros");
    reset_creature_state();

    // Em fila entre a camera e o jogador, do primeiro momento (esquerda) ao ultimo.
    const Sheet& sheet = kSheets[(int)type];
    // A camera se poe de lado (ou a tres quartos) para onde a criatura olha.
    const float heading = 90.0f - film.front().yaw*RAD2DEG + (side ? 90.0f : 130.0f), s = std::sin(heading*DEG2RAD), c = std::cos(heading*DEG2RAD);
    const float behind = 0.45f*sheet.distance + 2.0f;
    look((float)middle.x + behind*s, (float)middle.z + behind*c, heading, (side ? 9.0f : 16.0f) + (type == EnemyType::Crawler ? 7.0f : 0.0f), sheet.distance + behind);
    for (int i = 0; i < 6; ++i) {
        Creature& one = film[(size_t)i];
        const float across = ((float)i - 2.5f)*sheet.spacing, x = (float)middle.x - across*c, z = (float)middle.z + across*s;
        const Vector3 from{one.x, one.y, one.z}, to{x, ground_height(x, z), z};
        one.body.carry(Vector3Subtract(to, from));
        one.x = to.x;
        one.y = to.y;
        one.z = to.z;
        g_statues.push_back(one);
    }
    g_player.hp = 100;
}

template <EnemyType type, Film what>
void add_sheet(std::vector<VerifyScene>& scenes, const char* side, const char* turned) {
    scenes.push_back({side, "folha de quadros, de lado", prepare_sheet<type, what, true>, nullptr, nullptr, 20});
    scenes.push_back({turned, "folha de quadros, de tres quartos", prepare_sheet<type, what, false>, nullptr, nullptr, 20});
}

// ============= Cenas de luta =============
// O jogador parado diante delas, em chao natural; a foto espera o momento que interessa.

constexpr float kFightHeading = 180.0f;     // de costas para a camera, olhando para -z

Spot fight_ground(int radius, float pitch, float distance, float orbit = 35.0f) {
    const Spot spot = clear_ground(radius);
    look((float)spot.x, (float)spot.z, kFightHeading, pitch, distance);
    g_camera.yaw -= orbit;                  // de lado, para o jogador nao tapar a criatura
    g_selected = Block::LaserPistol;
    g_inventory[(int)Block::LaserPistol] = 2;
    return spot;
}

void bring(EnemyType type, float forward, float right) {
    Creature c = make_creature(type, g_player.pos.x + right, g_player.pos.y - forward);
    c.yaw = 0.5f*PI;                        // de frente para o jogador
    c.hunting = true;
    g_creatures.push_back(c);
    alert_creature(g_creatures.back());
}

bool doing(EnemyType type, Act act, Attack::Stage stage, float at) {
    const Creature* c = only_one(type);
    return c && c->attack.act == act && c->attack.stage == stage && c->attack.time >= at;
}

void stay_alive() { g_player.hp = 100; }

void prepare_swarm() {
    fight_ground(8, 12.0f, 4.2f);
    for (int i = 0; i < 6; ++i) bring(EnemyType::Crawler, 8.0f + (float)(i%2)*1.6f, -3.0f + 1.2f*(float)i);
}
bool swarm_leaping() {
    int near_by = 0;
    bool flying = false;
    for (const Creature& c : g_creatures) {
        near_by += distance_to(c, g_player.pos.x, g_player.pos.y) < 5.5f;
        flying = flying || (c.hop > 0.35f && c.z < g_player.pos.y);
    }
    return flying && near_by >= 4;
}

void prepare_stalker_scene() {
    fight_ground(9, 9.0f, 3.4f);
    bring(EnemyType::Stalker, 8.0f, 1.2f);
}
bool stalker_aiming() { return doing(EnemyType::Stalker, Act::Shoot, Attack::Stage::Wind, 0.38f); }

void prepare_brute_scene() {
    fight_ground(9, 9.0f, 3.8f);
    bring(EnemyType::Brute, 9.5f, 1.0f);
}
bool brute_ramming() { return doing(EnemyType::Brute, Act::Rush, Attack::Stage::Hit, 0.45f); }

void prepare_alpha_scene() {
    fight_ground(9, 8.0f, 4.0f);
    bring(EnemyType::Alpha, 10.0f, 1.0f);
}
bool alpha_howling() { return doing(EnemyType::Alpha, Act::Howl, Attack::Stage::Hit, 0.40f); }

template <int phase>
void prepare_boss() {
    fight_ground(12, 5.0f, 6.5f, 12.0f);
    const Vec2 place = g_player.pos;
    bool placed = false;
    for (float away = 17.0f; away < 30.0f && !placed; away += 1.0f) placed = boss_spawn(place.x + 1.5f, place.y - away);
    if (!placed) throw SceneError("o Guardiao nao coube na cena");
    run(12.0f, [] { return boss_state().stage == BossStage::Fighting; });
    if (phase > 1) {
        Creature* boss = only_one(EnemyType::Guardian);
        boss->hp = (int)((float)boss->max_hp*(phase == 2 ? 0.60f : 0.30f));
        run(12.0f, [] { return boss_state().phase == phase && boss_state().stage == BossStage::Fighting; });
    }
}
bool boss_stomping() { return doing(EnemyType::Guardian, Act::Stomp, Attack::Stage::Hit, 0.45f); }
bool boss_beaming() { return doing(EnemyType::Guardian, Act::Beam, Attack::Stage::Hit, 0.90f); }
bool boss_lunging() { return doing(EnemyType::Guardian, Act::Rush, Attack::Stage::Hit, 0.40f); }

void prepare_dead() {
    fight_ground(9, 14.0f, 5.0f);
    const struct { EnemyType type; float forward, right; } kDead[] = {
        {EnemyType::Crawler, 3.5f, -3.0f}, {EnemyType::Stalker, 3.5f, -1.0f}, {EnemyType::Brute, 7.5f, -2.6f}, {EnemyType::Alpha, 9.5f, 3.4f}};
    for (const auto& one : kDead) bring(one.type, one.forward, one.right);
    run(0.1f, [] { return false; });
    while (!g_creatures.empty()) wound(0, 99999, {}, {0.3f, 0.0f, -0.9f}, 2.6f, Part::Body, -1);
}
bool all_down() {
    return !g_corpses.empty() && std::all_of(g_corpses.begin(), g_corpses.end(), [](const Corpse& corpse) { return corpse.time > 3.0f && corpse.creature.body.settled(); });
}

}  // namespace

#define SHEET(type, what, name) add_sheet<EnemyType::type, Film::what>(scenes, "folha_" name "_lado", "folha_" name "_quarto")

void add_creature_scenes(std::vector<VerifyScene>& scenes) {
    SHEET(Crawler, Walk, "rastejador_anda");
    SHEET(Crawler, Run, "rastejador_corre");
    SHEET(Crawler, Climb, "rastejador_ladeira");
    SHEET(Crawler, Rush, "rastejador_bote");
    SHEET(Crawler, Death, "rastejador_morte");
    SHEET(Stalker, Walk, "espreitador_anda");
    SHEET(Stalker, Run, "espreitador_corre");
    SHEET(Stalker, Climb, "espreitador_ladeira");
    SHEET(Stalker, Strike, "espreitador_golpe");
    SHEET(Stalker, Shoot, "espreitador_tiro");
    SHEET(Stalker, Death, "espreitador_morte");
    SHEET(Brute, Walk, "bruto_anda");
    SHEET(Brute, Climb, "bruto_ladeira");
    SHEET(Brute, Strike, "bruto_golpe");
    SHEET(Brute, Rush, "bruto_ariete");
    SHEET(Brute, Shoot, "bruto_tiro");
    SHEET(Brute, Death, "bruto_morte");
    SHEET(Alpha, Walk, "alfa_anda");
    SHEET(Alpha, Run, "alfa_corre");
    SHEET(Alpha, Climb, "alfa_ladeira");
    SHEET(Alpha, Strike, "alfa_golpe");
    SHEET(Alpha, Rush, "alfa_investida");
    SHEET(Alpha, Howl, "alfa_uivo");
    SHEET(Alpha, Death, "alfa_morte");
    SHEET(Guardian, Run, "guardiao_anda");
    SHEET(Guardian, Stomp, "guardiao_pisao");
    SHEET(Guardian, Sweep, "guardiao_cauda");
    SHEET(Guardian, Beam, "guardiao_feixe");
    SHEET(Guardian, Rush, "guardiao_investida");
    SHEET(Guardian, Death, "guardiao_morte");
    scenes.push_back({"cri_enxame", "Rastejadores em volta do jogador, um no bote", prepare_swarm, stay_alive, swarm_leaping});
    scenes.push_back({"cri_espreitador", "Espreitador de cabeca aberta, prestes a disparar", prepare_stalker_scene, stay_alive, stalker_aiming});
    scenes.push_back({"cri_bruto", "Bruto no meio do ariete", prepare_brute_scene, stay_alive, brute_ramming});
    scenes.push_back({"cri_alfa", "Alfa uivando", prepare_alpha_scene, stay_alive, alpha_howling});
    scenes.push_back({"cri_morte", "os quatro tipos caidos no terreno", prepare_dead, stay_alive, all_down});
    scenes.push_back({"chefe_fase1", "Guardiao: pisao e onda de choque", prepare_boss<1>, stay_alive, boss_stomping});
    scenes.push_back({"chefe_fase2", "Guardiao: petalas abertas e feixe no chao", prepare_boss<2>, stay_alive, boss_beaming});
    scenes.push_back({"chefe_fase3", "Guardiao: sem placas, na investida", prepare_boss<3>, stay_alive, boss_lunging});
}
