// As criaturas vivas: corpo no chao, por onde andam, quando batem e quanto custam. O modelo de cada uma
// e' conferido em test_criaturas.cpp; aqui elas rodam pelo mesmo update_creatures() do jogo.

#include "test_framework.h"

#include "camera.h"
#include "campaign/campaign.h"
#include "campaign/campaign_state.h"
#include "creatures/internal.h"
#include "game_clock.h"
#include "game_state.h"
#include "input.h"
#include "inventory_crafting.h"
#include "player_physics.h"
#include "raymath.h"
#include "save_load.h"
#include "terrain/cpu_clock.h"
#include "terrain_surface.h"
#include "ui/hud.h"
#include "ui/hud_interno.h"
#include "weather.h"
#include "win32_platform.h"
#include "world.h"
#include "world_slots.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <string>

extern int g_base_x, g_base_y;
extern float g_day_time;
extern GameSettings g_settings;

using namespace creatures;

namespace {

constexpr int kSize = 160, kMid = kSize/2, kFloor = 400;
constexpr float kDt = 1.0f/60.0f;
constexpr float kFar = 9000.0f;

const char* name_of(EnemyType type) { return enemy_archetype(type).name; }

// Planicie sem base por perto, com o jogador no meio, no ultimo instante do dia: nada nasce sozinho.
void plain(float degrees = 0.0f) {
    delete g_world;
    g_world = new World(kSize, kSize, 1, false);
    for (int z = 0; z < kSize; ++z)
        for (int x = 0; x < kSize; ++x) {
            g_world->set_ground(x, z, Block::Dirt);
            g_world->set_height(x, z, (int16_t)(kFloor + (int)std::lround(std::tan(degrees*DEG2RAD)*(float)(x - kMid)/kHeightScale)));
        }
    g_base_x = g_base_y = -4000;
    g_player = Player{};
    g_player.pos = {(float)kMid, (float)kMid};
    g_player.pos_y = ground_height(kMid, kMid);
    g_player.on_ground = true;
    g_player.hp = 100;
    g_day_time = 0.5f*kDayLength;
    // A camera atras do jogador, olhando para +x: o que ela ve decide onde o reforco pode surgir.
    g_camera.position = {(float)kMid - 6.0f, g_player.pos_y + 3.0f, (float)kMid};
    g_camera.target = {(float)kMid + 20.0f, g_player.pos_y + 1.5f, (float)kMid};
    reset_creature_state();
    creatures_set_wild_spawns(false);
}

void put_player(float x, float z) {
    g_player.pos = {x, z};
    g_player.pos_y = ground_height(x, z);
}

Creature& add(EnemyType type, float x, float z, bool hunting = true) {
    g_creatures.push_back(make_creature(type, x, z));
    Creature& c = g_creatures.back();
    c.hunting = hunting;
    if (hunting) alert_creature(c);
    return c;
}

// Um quadro sem o corpo do jogador responder: ele fica onde o teste o pos.
void tick() {
    game_clock_advance();
    update_creatures(kDt);
    g_player.vel = {};
}

// Onde a sola de um pe' esta' de verdade, pelos ossos ja' animados.
Vector3 sole_of(const Creature& c, const RigLeg& leg) {
    const Rig& rig = *c.body.rig();
    const int bone = leg.toe >= 0 ? leg.toe : leg.foot;
    const Vector3 local = anim::transform(anim::inverse(rig.rest[bone]), leg.contact);
    return Vector3Add(anim::transform(c.body.bones()[bone], local), c.body.origin());
}

struct Footing { float slip = 0.0f, gap = 0.0f, reach = 0.0f; int samples = 0; };

// Marcha em regime: quanto cada pe' apoiado sai do lugar em que pousou e quanto se afasta do chao.
Footing measure_march(EnemyType type, bool running, float degrees, bool curving) {
    plain(degrees);
    Creature& start = add(type, kMid - 45.0f, kMid, running);
    if (running) {
        put_player(kMid + 60.0f, kMid);
    } else {
        put_player(kFar, kFar);
        start.group = 1;                                // de um grupo: nao some por distancia
        start.mind.settled = start.mind.has_goal = true;
        start.mind.goal_x = kMid + 40.0f;
        start.mind.goal_z = kMid;
        start.mind.home_x = start.x;
        start.mind.home_z = start.z;
        start.mind.home_radius = 400.0f;
        start.mind.plan_time = 200.0f;
    }
    Footing worst;
    std::map<int, Vector3> planted;
    for (int frame = 0; frame < 60*7; ++frame) {
        if (curving) put_player(kMid + 30.0f*std::cos(0.02f*(float)frame), kMid + 30.0f*std::sin(0.02f*(float)frame));
        g_player.hp = 100;
        tick();
        REQUIRE(!g_creatures.empty());
        const Creature& c = g_creatures.front();
        if (!c.body.ready()) SKIP("sem os modelos das criaturas");
        if (c.attack.act != Act::None || c.hop > 0.0f) { planted.clear(); continue; }
        for (int i = 0; i < c.body.gait().spec().feet; ++i) {
            const anim::Foot& foot = c.body.gait().foot(i);
            if (!foot.planted) { planted.erase(i); continue; }
            const Vector3 at = sole_of(c, c.body.rig()->legs[(size_t)i]);
            const auto [first, fresh] = planted.try_emplace(i, at);
            if (frame < 60) continue;
            if (!fresh) worst.slip = std::max(worst.slip, std::hypot(at.x - first->second.x, at.z - first->second.z));
            ++worst.samples;
            worst.gap = std::max(worst.gap, std::fabs(at.y - terrain_support_y(*g_world, at.x, at.z)));
            worst.reach = std::max(worst.reach, c.body.shortfall(i));
        }
    }
    return worst;
}

// Dispara a pistola do jogador contra um ponto, pela mesma funcao do jogo.
void fire_at(Vector3 from, Vector3 to) {
    const Vector3 way = Vector3Normalize(Vector3Subtract(to, from));
    for (const bool down : {true, false}) {
        simulate_mouse_button(MOUSE_BUTTON_LEFT, down);
        try_fire_laser_pistol(v3(from), v3(way), kDt);
    }
}

void cool_down() { for (int i = 0; i < 40; ++i) combat_update(kDt); }

}  // namespace

// ============================================================================ corpo

TEST(bichos, pe_apoiado_nao_desliza_nem_flutua) {
    for (int t = 0; t < kAllEnemyTypes; ++t)
        for (const bool running : {false, true})
            for (const float degrees : {0.0f, 20.0f, -20.0f}) {
                const EnemyType type = (EnemyType)t;
                if (type == EnemyType::Guardian) continue;          // anda so' na luta; medido no teste dele
                CASE(name_of(type) << (running ? " correndo" : " andando") << " em " << degrees << " graus");
                const Footing f = measure_march(type, running, degrees, false);
                if (std::getenv("BICHOS_DIARIO")) std::printf("      %-12s %s %4.0f  desliza %.4f  chao %.4f  falta %.4f  (%d medidas)\n", name_of(type), running ? "corre" : "anda ", degrees, f.slip, f.gap, f.reach, f.samples);
                CHECK_GE(f.samples, 150);
                CHECK_LE(f.slip, 0.03f);
                CHECK_LE(f.gap, 0.06f);
                CHECK_LE(f.reach, 0.03f);
            }
}

TEST(bichos, pe_apoiado_nao_desliza_na_curva) {
    for (int t = 0; t < kEnemyTypeCount; ++t) {
        CASE(name_of((EnemyType)t));
        const Footing f = measure_march((EnemyType)t, true, 0.0f, true);
        if (std::getenv("BICHOS_DIARIO")) std::printf("      %-12s curva desliza %.4f  chao %.4f  falta %.4f  (%d medidas)\n", name_of((EnemyType)t), f.slip, f.gap, f.reach, f.samples);
        CHECK_GE(f.samples, 150);
        CHECK_LE(f.slip, 0.03f);
        CHECK_LE(f.gap, 0.06f);
    }
}

TEST(bichos, corpo_morto_assenta_no_terreno) {
    for (int t = 0; t < kAllEnemyTypes; ++t)
        for (const float degrees : {0.0f, 25.0f}) {
            CASE(name_of((EnemyType)t) << " em " << degrees << " graus");
            plain(degrees);
            put_player(kMid + 12.0f, kMid);
            g_creatures.push_back(make_creature((EnemyType)t, kMid, kMid));
            for (int i = 0; i < 30; ++i) for (Creature& c : g_creatures) feed_body(c, kDt);
            wound(0, 99999, {kMid, g_creatures[0].y + 0.5f, kMid}, {-1.0f, 0.0f, 0.2f}, 2.0f, Part::Body, -1);
            CHECK(g_creatures.empty());
            REQUIRE(g_corpses.size() == 1);
            for (int i = 0; i < 60*9; ++i) corpses_update(kDt);
            REQUIRE(g_corpses.size() == 1);
            const Creature& c = g_corpses.front().creature;
            CHECK(c.body.settled());
            // Encosta no chao, sem afundar nem pairar.
            float lowest = 1.0e9f, highest = -1.0e9f;
            for (const RigPoint& point : c.body.rig()->points) {
                if (point.leg) continue;
                const Vector3 at = Vector3Add(anim::transform(c.body.bones()[point.bone], point.at), c.body.origin());
                const float over = at.y - ground_height(at.x, at.z);
                lowest = std::min(lowest, over);
                highest = std::max(highest, over);
            }
            const float height = c.body.rig()->height;
            if (std::getenv("BICHOS_DIARIO")) std::printf("      %-12s morto: mais baixo %.2f mais alto %.2f (altura viva %.2f)\n", name_of((EnemyType)t), lowest, highest, height);
            CHECK_LE(lowest, 0.03f*height + 0.02f);
            CHECK_GE(lowest, -0.16f*height - 0.02f);
            CHECK_LE(highest, 0.95f*height);
            // Depois de um tempo a areia o leva.
            for (int i = 0; i < 60*90 && !g_corpses.empty(); ++i) corpses_update(kDt);
            CHECK(g_corpses.empty());
        }
}

// ============================================================================ por onde andam

// Labirinto de pedra, lava e agua funda, com a base num canto; o jogador corre em volta por um minuto.
TEST(bichos, nunca_atravessam_parede_nem_entram_na_lava_na_agua_ou_na_base) {
    for (int t = 0; t < kEnemyTypeCount; ++t) {
        const EnemyType type = (EnemyType)t;
        CASE(name_of(type));
        plain();
        for (int z = 6; z < kSize - 6; ++z)
            for (int x = 6; x < kSize - 6; ++x) {
                const int cell = (x/7)*31 + (z/7)*17;
                if (x%7 < 2 && z%7 < 4 && cell%5 == 0) g_world->set(x, z, Block::Stone);
                if (x%7 < 3 && z%7 < 3 && cell%11 == 3) g_world->set_ground(x, z, Block::Lava);
                if (x%7 < 4 && z%7 < 3 && cell%13 == 6) g_world->set_height(x, z, kFloor + 40);
            }
        g_base_x = kMid + 40;
        g_base_y = kMid;
        int placed = 0;
        for (int i = 0; i < 40 && placed < 5; ++i) {
            const float x = random_between(20.0f, kMid + 10.0f), z = random_between(20.0f, kSize - 20.0f);
            if (!place_free(type, x, z)) continue;
            add(type, x, z);
            ++placed;
        }
        REQUIRE(placed == 5);
        int inside_wall = 0, burnt = 0, in_base = 0;
        float travelled = 0.0f;
        for (int frame = 0; frame < 60*60; ++frame) {
            // Chega a ficar em cima da base: e' ai' que elas tentariam entrar.
            const float a = 0.0045f*(float)frame;
            put_player(kMid + 26.0f*std::cos(a), kMid + 26.0f*std::sin(1.7f*a));
            g_player.hp = 100;
            std::map<uint32_t, Vector2> before;
            for (const Creature& c : g_creatures) before[c.id] = {c.x, c.z};
            tick();
            for (const Creature& c : g_creatures) {
                const int x = world_to_tile(c.x), z = world_to_tile(c.z);
                inside_wall += get_block_height(object_block_at(*g_world, x, z)) > habits_of(c.type).step;
                burnt += g_world->get_ground(x, z) == Block::Lava;
                in_base += std::hypot(c.x - (float)g_base_x, c.z - (float)g_base_y) < 14.0f;
                const auto was = before.find(c.id);
                if (was == before.end()) continue;
                const float moved = std::hypot(c.x - was->second.x, c.z - was->second.y);
                travelled += moved;
                CHECK_LE(moved, 0.35f);                             // nada de teleporte
            }
        }
        CHECK_EQ(inside_wall, 0);
        CHECK_EQ(burnt, 0);
        CHECK_EQ(in_base, 0);
        CHECK_EQ(std::count_if(g_creatures.begin(), g_creatures.end(), [&](const Creature& c) { return c.type == type; }) >= 5, true);
        CHECK_GE(travelled, 100.0f);
    }
}

TEST(bichos, penhasco_segura_e_a_volta_existe) {
    for (const EnemyType type : {EnemyType::Crawler, EnemyType::Brute, EnemyType::Alpha}) {
        CASE(name_of(type));
        plain();
        // Muro de 6 m com uma unica passagem larga, longe da linha reta.
        for (int z = 0; z < kSize; ++z)
            if (z < kMid + 9 || z > kMid + 16)
                for (int x = kMid - 1; x <= kMid + 1; ++x) g_world->set_height(x, z, kFloor + 24);
        put_player(kMid + 9.0f, kMid);
        add(type, kMid - 9.0f, kMid);
        bool crossed = false;
        for (int i = 0; i < 60*45 && !crossed; ++i) {
            g_player.hp = 100;
            tick();
            REQUIRE(!g_creatures.empty());
            crossed = g_creatures.front().x > kMid + 2.0f;
            CHECK_LE(g_creatures.front().y, 0.25f*kFloor + 2.0f);
        }
        CHECK(crossed);
    }
}

// Fechada num poco, sem passagem: para e tenta outra coisa, em vez de tremer contra o paredao.
TEST(bichos, sem_passagem_nao_treme_no_paredao) {
    for (int t = 0; t < kEnemyTypeCount; ++t) {
        CASE(name_of((EnemyType)t));
        plain();
        for (int z = kMid - 12; z <= kMid + 12; ++z)
            for (int x = kMid - 12; x <= kMid + 12; ++x)
                if (std::max(std::abs(x - kMid), std::abs(z - kMid)) > 8) g_world->set_height(x, z, kFloor + 40);
        put_player(kMid + 11.0f, kMid);
        add((EnemyType)t, kMid - 4.0f, kMid);
        int rubbing = 0, longest = 0;
        Vector2 anchor{kMid - 4.0f, kMid};
        for (int i = 0; i < 60*30; ++i) {
            g_player.hp = 100;
            tick();
            REQUIRE(!g_creatures.empty());
            const Creature& c = g_creatures.front();
            // Empurrando a mais de 0,4 m/s sem sair do lugar.
            const bool pushing = std::hypot(c.vel_x, c.vel_z) > 0.4f && std::hypot(c.x - anchor.x, c.z - anchor.y) < 0.35f;
            if (std::hypot(c.x - anchor.x, c.z - anchor.y) >= 0.35f) anchor = {c.x, c.z};
            rubbing = pushing ? rubbing + 1 : 0;
            longest = std::max(longest, rubbing);
            CHECK_LE(c.y, 0.25f*kFloor + 2.0f);
        }
        if (std::getenv("BICHOS_DIARIO")) std::printf("      %-12s empurrou o paredao por ate' %.1f s\n", name_of((EnemyType)t), (float)longest/60.0f);
        CHECK_LE(longest, 60*3);
    }
}

TEST(bichos, ninguem_surge_a_vista_nem_dentro_da_base) {
    plain();
    g_base_x = kMid - 30;
    g_base_y = kMid;
    // Morros para haver onde se esconder.
    for (int i = 0; i < 14; ++i) {
        const int cx = 20 + (i*37)%(kSize - 40), cz = 20 + (i*53)%(kSize - 40);
        if (std::hypot((float)(cx - kMid), (float)(cz - kMid)) < 12.0f) continue;
        for (int z = -3; z <= 3; ++z) for (int x = -3; x <= 3; ++x) g_world->set_height(cx + x, cz + z, kFloor + 14);
    }
    g_camera.position = {(float)kMid, g_player.pos_y + 3.0f, (float)kMid - 6.0f};
    g_camera.target = {(float)kMid, g_player.pos_y + 1.5f, (float)kMid + 20.0f};
    int seen = 0, near_base = 0;
    for (int round = 0; round < 30; ++round) {
        const int group = creatures_spawn_group((EnemyType)(round%kEnemyTypeCount), 3, kMid, kMid + 15.0f, 18.0f, false);
        CHECK_GE(creatures_alive(group), 1);
        for (const Creature& c : g_creatures) {
            seen += player_could_see(c.x, c.z, 0.6f*enemy_archetype(c.type).scale);
            near_base += in_base_zone(c.x, c.z);
        }
        g_creatures.clear();
    }
    CHECK_EQ(seen, 0);
    CHECK_EQ(near_base, 0);
}

// ============================================================================ sentidos

TEST(bichos, percebem_por_visao_e_som_e_perdem_o_rastro) {
    using Mood = Mind::Mood;
    // De costas e longe, nao ve; a pistola se ouve.
    plain();
    Creature& deaf = add(EnemyType::Alpha, kMid + 20.0f, kMid, false);
    deaf.yaw = 0.0f;                                    // olha para o outro lado
    for (int i = 0; i < 60; ++i) tick();
    CHECK(g_creatures[0].mind.mood == Mood::Roam);
    g_creatures[0].yaw = 0.0f;
    make_noise(g_player.pos.x, g_player.pos.y, 40.0f);
    tick();
    CHECK(g_creatures[0].mind.mood == Mood::Investigate);

    // De frente e com o caminho livre, ve e ataca.
    plain();
    Creature& facing_him = add(EnemyType::Alpha, kMid + 14.0f, kMid, false);
    facing_him.yaw = PI;
    for (int i = 0; i < 60*2; ++i) tick();
    CHECK(g_creatures[0].mind.mood == Mood::Hunt);
    // Ele some: procura por ali e desiste.
    put_player(kFar, kFar);
    float gave_up = 0.0f;
    bool searched = false;
    for (int i = 0; i < 60*40 && g_creatures[0].mind.mood != Mood::Roam; ++i) {
        g_creatures[0].group = 1;                       // de um grupo: nao some por distancia
        tick();
        searched = searched || g_creatures[0].mind.mood == Mood::Search;
        gave_up += kDt;
    }
    CHECK(searched);
    CHECK(g_creatures[0].mind.mood == Mood::Roam);
    CHECK_GE(gave_up, habits_of(EnemyType::Alpha).memory);

    // Atras de um muro, nao ve.
    plain();
    for (int z = kMid - 12; z <= kMid + 12; ++z) g_world->set_height(kMid + 7, z, kFloor + 24);
    Creature& walled = add(EnemyType::Stalker, kMid + 14.0f, kMid, false);
    walled.yaw = PI;
    walled.wander_timer = 100.0f;
    for (int i = 0; i < 60*2; ++i) tick();
    CHECK(!g_creatures[0].mind.sees);
}

TEST(bichos, na_tempestade_enxergam_menos) {
    using Mood = Mind::Mood;
    for (const bool storm : {false, true}) {
        CASE((storm ? "na tempestade" : "em dia limpo"));
        plain();
        if (storm) {
            weather_request(Weather::DustStorm, 600.0f);
            for (int i = 0; i < 45*30; ++i) weather_update(1.0f/30.0f);
            REQUIRE(weather_now().storm > 0.99f);
        }
        Creature& watcher = add(EnemyType::Alpha, kMid + 16.0f, kMid, false);
        watcher.yaw = PI;
        watcher.wander_timer = 100.0f;
        bool saw = false;
        for (int i = 0; i < 60*3; ++i) {
            tick();
            saw = saw || g_creatures[0].mind.sees;
        }
        CHECK_EQ(saw, !storm);
        CHECK_EQ(g_creatures[0].mind.mood == Mood::Hunt, !storm);
        // De perto, ve com qualquer tempo.
        put_player(g_creatures[0].x + 6.0f*std::cos(g_creatures[0].yaw), g_creatures[0].z + 6.0f*std::sin(g_creatures[0].yaw));
        for (int i = 0; i < 60*2; ++i) { g_player.hp = 100; tick(); }
        CHECK(g_creatures[0].mind.mood == Mood::Hunt);
    }
}

// ============================================================================ luta

// O aviso (som e pose) comeca, e o dano so' chega depois do tempo da tabela.
TEST(bichos, aviso_vem_antes_do_golpe_pelo_tempo_da_tabela) {
    for (int t = 0; t < kEnemyTypeCount; ++t) {
        const EnemyType type = (EnemyType)t;
        const EnemyArchetype& a = enemy_archetype(type);
        std::map<int, float> earliest;                  // por golpe: do inicio do aviso ate' ferir
        std::map<int, int> started;
        for (const float away : {1.0f, 2.2f, 7.0f, 12.0f}) {
            plain();
            put_player(kMid, kMid);
            add(type, kMid + away, kMid).yaw = PI;
            Act act = Act::None;
            float since = 0.0f;
            for (int i = 0; i < 60*25; ++i) {
                g_player.hp = 100;
                const Act before = g_creatures[0].attack.act;
                tick();
                for (size_t k = g_creatures.size(); k-- > 1;) g_creatures[k].gone = true;     // so' ela: sem reforco
                const Attack& attack = g_creatures[0].attack;
                since += kDt;
                if (attack.act != Act::None && before == Act::None) {
                    act = attack.act;
                    since = kDt;
                    ++started[(int)act];
                    CHECK_GE(attack.wind, (act == Act::Shoot ? a.ranged_windup : a.attack_windup) - 0.001f);
                }
                if (g_player.hp < 100) {
                    REQUIRE(act != Act::None);
                    const auto [slot, fresh] = earliest.try_emplace((int)act, since);
                    if (!fresh) slot->second = std::min(slot->second, since);
                }
                if (away > 2.0f) put_player(g_creatures[0].x - away*std::cos(0.004f*(float)i), g_creatures[0].z + away*std::sin(0.004f*(float)i));
            }
        }
        CASE(a.name);
        CHECK(!earliest.empty());
        for (const auto& [act, seconds] : earliest) {
            if (std::getenv("BICHOS_DIARIO")) std::printf("      %-12s golpe %d: fere %.2f s depois do aviso (%d vezes)\n", a.name, act, seconds, started[act]);
            CHECK_GE(seconds, ((Act)act == Act::Shoot ? a.ranged_windup : a.attack_windup) - 0.02f);
        }
    }
}

TEST(bichos, ponto_fraco_multiplica_o_dano) {
    for (int t = 0; t < kEnemyTypeCount; ++t) {
        const EnemyType type = (EnemyType)t;
        CASE(name_of(type));
        plain();
        g_inventory[(int)Block::LaserPistol] = 2;
        Creature& c = add(type, kMid, kMid, false);
        c.hp = c.max_hp = 100000;
        put_player(kMid + 30.0f, kMid);
        for (int i = 0; i < 20; ++i) feed_body(g_creatures[0], kDt);
        if (!g_creatures[0].body.ready()) SKIP("sem os modelos das criaturas");
        // O melhor tiro possivel de cada parte, de todos os lados.
        int core = 0, body = 0;
        for (int side = 0; side < 16; ++side)
            for (const float rise : {-0.1f, 0.35f, 1.2f, 3.0f}) {
                const Creature& now = g_creatures[0];
                const float a = (float)side*PI/8.0f;
                for (const bool at_core : {true, false}) {
                    const Vector3 to = now.body.at(at_core ? now.body.rig()->core : now.body.rig()->hit).position;
                    const Vector3 from{to.x + 5.0f*std::cos(a), std::max(to.y + 5.0f*rise, now.y + 0.05f), to.z + 5.0f*std::sin(a)};
                    const int before = now.hp;
                    cool_down();
                    fire_at(from, to);
                    const int dealt = before - g_creatures[0].hp;
                    (g_creatures[0].flinch_weak ? core : body) = std::max(g_creatures[0].flinch_weak ? core : body, dealt);
                }
            }
        const int shot = 16, defended = shot - enemy_archetype(type).defense;
        if (std::getenv("BICHOS_DIARIO")) std::printf("      %-12s fraco %d corpo %d\n", name_of(type), core, body);
        CHECK_EQ(core, (int)std::lround(habits_of(type).weak_bonus*shot));
        CHECK_LE(body, (int)std::lround(habits_of(type).head_bonus*(float)defended));
        CHECK_GE(core, 3*body/2);
    }
}

TEST(bichos, bruto_protege_a_frente_e_sofre_pelas_costas) {
    plain();
    g_inventory[(int)Block::LaserPistol] = 2;
    Creature& c = add(EnemyType::Brute, kMid, kMid, false);
    c.hp = c.max_hp = 100000;
    c.yaw = 0.0f;
    put_player(kFar, kFar);
    for (int i = 0; i < 20; ++i) feed_body(g_creatures[0], kDt);
    if (!g_creatures[0].body.ready()) SKIP("sem os modelos das criaturas");
    const Vector3 middle = g_creatures[0].body.at(g_creatures[0].body.rig()->hit).position;
    auto dealt_from = [&](float x) {
        const int before = g_creatures[0].hp;
        cool_down();
        fire_at({middle.x + x, middle.y, middle.z + 0.45f}, {middle.x, middle.y, middle.z + 0.45f});
        return before - g_creatures[0].hp;
    };
    const int front = dealt_from(8.0f), back = dealt_from(-8.0f);
    CHECK_GE(front, 1);
    CHECK_GE(back, 2*front - 1);
}

TEST(bichos, espreitador_mantem_distancia_e_alfa_chama_reforco) {
    plain();
    add(EnemyType::Stalker, kMid + 2.0f, kMid);
    float closest_later = 99.0f;
    int shots = 0;
    for (int i = 0; i < 60*20; ++i) {
        g_player.hp = 100;
        const size_t before = g_creature_projectiles.size();
        tick();
        shots += g_creature_projectiles.size() > before;
        if (i > 60*5) closest_later = std::min(closest_later, distance_to(g_creatures[0], g_player.pos.x, g_player.pos.y));
    }
    CHECK_GE(closest_later, 3.0f);
    CHECK_GE(shots, 3);

    plain();
    add(EnemyType::Alpha, kMid + 12.0f, kMid);
    for (int i = 0; i < 60*8; ++i) { g_player.hp = 100; tick(); }
    CHECK(std::count_if(g_creatures.begin(), g_creatures.end(), [](const Creature& c) { return c.type == EnemyType::Crawler; }) >= 1);
}

TEST(bichos, rastejador_ferido_recua_e_o_enxame_reveza) {
    plain();
    for (int i = 0; i < 5; ++i) add(EnemyType::Crawler, kMid + 6.0f*std::cos((float)i), kMid + 6.0f*std::sin((float)i));
    int most = 0;
    for (int i = 0; i < 60*12; ++i) {
        g_player.hp = 100;
        tick();
        most = std::max(most, (int)std::count_if(g_creatures.begin(), g_creatures.end(), [](const Creature& c) {
            return c.attack.act == Act::Rush && c.attack.stage != Attack::Stage::Rest; }));
    }
    CHECK_LE(most, 2);
    CHECK_GE(most, 1);
    wound(0, 12, {g_creatures[0].x, g_creatures[0].y + 0.2f, g_creatures[0].z}, {1.0f, 0.0f, 0.0f}, 2.0f, Part::Body, -1);
    bool fled = false;
    for (int i = 0; i < 60*2; ++i) { g_player.hp = 100; tick(); fled = fled || g_creatures[0].mind.mood == Mind::Mood::Flee; }
    CHECK(fled);
}

// Dois corpos encavalados se afastam no mesmo tempo, seja qual for a taxa de quadros.
TEST(bichos, afastamento_nao_depende_da_taxa_de_quadros) {
    float apart[2];
    for (int k = 0; k < 2; ++k) {
        plain();
        put_player(kFar, kFar);
        for (const float x : {0.0f, 0.3f}) {
            Creature& c = add(EnemyType::Brute, kMid + x, kMid, false);
            c.group = 1;
            c.wander_timer = 100.0f;
        }
        const int fps = k == 0 ? 30 : 120;
        for (int i = 0; i < fps/10; ++i) update_creatures(1.0f/(float)fps);
        apart[k] = std::hypot(g_creatures[1].x - g_creatures[0].x, g_creatures[1].z - g_creatures[0].z);
    }
    CHECK_GE(apart[0], 0.6f);
    CHECK_NEAR(apart[0], apart[1], 0.03f);
}

// ============================================================================ campanha

namespace {

// Um poco sem saida em volta de (kMid, kMid), com uma criatura da missao dentro e o jogador fora, longe.
void trap_one(EnemyType type) {
    plain();
    for (int z = kMid - 12; z <= kMid + 12; ++z)
        for (int x = kMid - 12; x <= kMid + 12; ++x)
            if (std::max(std::abs(x - kMid), std::abs(z - kMid)) > 8) g_world->set_height(x, z, kFloor + 40);
    put_player(kMid + 34.0f, kMid);
    g_camera.position = {(float)kMid + 40.0f, g_player.pos_y + 3.0f, (float)kMid};
    g_camera.target = {(float)kMid + 34.0f, g_player.pos_y + 1.5f, (float)kMid};
    add(type, kMid, kMid).mission = true;
}

}  // namespace

TEST(bichos, da_missao_e_sem_passagem_sai_sem_contar_como_abate) {
    for (int t = 0; t < kEnemyTypeCount; ++t) {
        CASE(name_of((EnemyType)t));
        trap_one((EnemyType)t);
        const uint32_t id = g_creatures[0].id;
        const int kills = creature_kills();
        auto there = [&] { return std::any_of(g_creatures.begin(), g_creatures.end(), [&](const Creature& c) { return c.id == id; }); };
        float seconds = 0.0f;
        while (there() && seconds < 60.0f) {
            g_player.hp = 100;
            tick();
            seconds += kDt;
        }
        CHECK_GE(seconds, 19.0f);
        CHECK_LE(seconds, 45.0f);
        CHECK_EQ(creature_kills(), kills);
    }
    // Com o jogador olhando para dentro do poco ela nao some; quando ele vira, sim.
    trap_one(EnemyType::Brute);
    g_camera.position = {(float)kMid - 30.0f, g_player.pos_y + 120.0f, (float)kMid};
    g_camera.target = {(float)kMid, g_player.pos_y, (float)kMid};
    for (int i = 0; i < 60*40; ++i) {
        g_player.hp = 100;
        tick();
        REQUIRE(!g_creatures.empty());
    }
    g_camera.position = {(float)kMid + 40.0f, g_player.pos_y + 3.0f, (float)kMid};
    g_camera.target = {(float)kMid + 60.0f, g_player.pos_y + 1.5f, (float)kMid};
    for (int i = 0; i < 60*3; ++i) tick();
    CHECK(g_creatures.empty());
}

// O Bruto leva mais de 20 s entre dois muros de passagens opostas: esta' avancando, nao se tira.
TEST(bichos, da_missao_dando_a_volta_longa_continua) {
    plain();
    for (int z = 0; z < kSize; ++z)
        for (int x = 0; x < 3; ++x) {
            if (z < kMid + 9 || z > kMid + 15) g_world->set_height(kMid - 1 + x, z, kFloor + 24);
            if (z > kMid - 9 || z < kMid - 15) g_world->set_height(kMid + 9 + x, z, kFloor + 24);
        }
    put_player(kMid + 18.0f, kMid + 6.0f);
    add(EnemyType::Brute, kMid - 8.0f, kMid - 4.0f).mission = true;
    const uint32_t id = g_creatures[0].id;
    bool crossed = false;
    int frames = 0;
    for (; frames < 60*90 && !crossed; ++frames) {
        g_player.hp = 100;
        tick();
        REQUIRE(!g_creatures.empty());
        CHECK_EQ(g_creatures[0].id, id);
        crossed = g_creatures[0].x > kMid + 12.0f;
    }
    CHECK(crossed);
    CHECK_GE(frames, 60*20);
}

namespace {
std::vector<CreatureKilled> s_killed;
}

TEST(bichos, grupo_conta_certo_e_avisa_cada_abate) {
    plain();
    s_killed.clear();
    creatures_on_killed([](const CreatureKilled& dead) { s_killed.push_back(dead); });
    const int group = creatures_spawn_group(EnemyType::Crawler, 4, kMid + 20.0f, kMid, 8.0f, true);
    CHECK_EQ(creatures_add_to_group(group, EnemyType::Brute, 1, kMid + 20.0f, kMid, 8.0f, false), 1);
    creatures_spawn_nest(group, kMid + 26.0f, kMid, 60);
    const int other = creatures_spawn_group(EnemyType::Stalker, 2, kMid - 20.0f, kMid, 8.0f, false);
    CHECK_EQ(creatures_alive(group), 6);
    CHECK_EQ(creatures_alive(other), 2);
    const int kills = creature_kills();
    wound(0, 9999, {}, {1.0f, 0.0f, 0.0f}, 0.0f, Part::Body, -1);
    CHECK_EQ(creatures_alive(group), 5);
    REQUIRE(s_killed.size() == 1);
    CHECK(s_killed[0].type == EnemyType::Crawler);
    CHECK_EQ(s_killed[0].group, group);
    CHECK(!s_killed[0].nest);
    // O ninho cai com explosao e conta uma vez so'.
    creatures_explosion(kMid + 26.0f, 100.0f, kMid, 1.0f, 100);
    creatures_explosion(kMid + 26.0f, 100.0f, kMid, 1.0f, 100);
    CHECK_EQ(std::count_if(s_killed.begin(), s_killed.end(), [](const CreatureKilled& k) { return k.nest; }), 1);
    CHECK_EQ(creature_kills(), kills + (int)std::count_if(s_killed.begin(), s_killed.end(), [](const CreatureKilled& k) { return !k.nest; }));
    // Tirar o grupo nao e' abate.
    const size_t told = s_killed.size();
    creatures_remove_group(group);
    CHECK_EQ(creatures_alive(group), 0);
    tick();
    CHECK_EQ(creatures_alive(other), 2);
    CHECK_EQ(s_killed.size(), told);
    creatures_on_killed(nullptr);
}

TEST(bichos, ninho_cai_a_tiro_e_acorda_os_vizinhos) {
    plain();
    g_inventory[(int)Block::LaserPistol] = 2;
    const int group = creatures_new_group();
    creatures_spawn_nest(group, kMid + 10.0f, kMid, 64);
    add(EnemyType::Crawler, kMid + 16.0f, kMid + 3.0f, false).yaw = 0.0f;
    const CreatureNest& nest = g_creature_nests.front();
    int shots = 0;
    while (creatures_alive(group) > 0 && shots < 20) {
        cool_down();
        fire_at({(float)kMid, nest.y + 1.5f, (float)kMid}, {nest.x, nest.y + 0.5f, nest.z});
        ++shots;
    }
    CHECK_EQ(shots, 4);
    CHECK(g_creatures[0].mind.mood == Mind::Mood::Hunt);
}

// ============================================================================ o Guardiao

namespace {

// Jogador de pistola Mk II: corre em volta, pula a onda, sai do feixe e da investida e atira sempre que pode.
struct Fighter {
    float x, z, y = 0.0f, vy = 0.0f, side = 1.0f, wait = 0.0f, dodge = 0.0f;
    int taken = 0, deaths = 0;

    void frame(float seconds) {
        const Creature* boss = nullptr;
        const Creature* near_by = nullptr;
        float nearest = 7.0f;
        for (const Creature& c : g_creatures) {
            if (c.type == EnemyType::Guardian) boss = &c;
            else if (distance_to(c, x, z) < nearest) { nearest = distance_to(c, x, z); near_by = &c; }
        }
        if (!boss) return;
        const float dx = x - boss->x, dz = z - boss->z, d = std::max(std::hypot(dx, dz), 0.1f), ux = dx/d, uz = dz/d;
        // Mantem uns 12 m e circula; no aviso da investida, atravessa para o lado.
        const Attack& attack = boss->attack;
        if (std::fmod(seconds, 11.0f) < kDt) side = -side;
        const BossStatus status = boss_state();
        float out = (12.0f - d)*0.5f, along = side*3.4f;
        if (attack.act == Act::Rush && attack.stage != Attack::Stage::Rest) { out = 0.0f; along = side*4.8f; }
        if (attack.act == Act::Beam && attack.stage == Attack::Stage::Hit) along = side*4.8f;
        float vx = ux*out - uz*along, vz = uz*out + ux*along;
        // Nao sai da arena.
        const float cx = x - status.x, cz = z - status.z, from_center = std::hypot(cx, cz);
        if (from_center > 24.0f) { vx -= 4.0f*cx/from_center; vz -= 4.0f*cz/from_center; }
        const float v = std::hypot(vx, vz), top = 4.6f;
        if (v > top) { vx *= top/v; vz *= top/v; }
        x += (vx + g_player.vel.x*0.1f)*kDt;
        z += (vz + g_player.vel.y*0.1f)*kDt;
        // Pula a cada pisao, com um atraso humano.
        if (attack.act == Act::Stomp && attack.stage == Attack::Stage::Hit) wait = std::max(wait, 0.001f);
        if (wait > 0.0f) wait += kDt;
        if (wait > 0.75f + 0.05f*d && y <= 0.0f) { vy = 5.2f; wait = 0.0f; }
        vy -= 9.8f*0.5f*kDt;
        y = std::max(0.0f, y + vy*kDt);
        if (y <= 0.0f) vy = std::max(vy, 0.0f);
        g_player.pos = {x, z};
        g_player.pos_y = ground_height(x, z) + y;
        g_player.vel = {};
        // Mira com erro: um tiro em cada quatro passa.
        if (laser_cooldown_fraction() > 0.0f || !boss->body.ready() || status.stage != BossStage::Fighting) return;
        const Vector3 eye{x, g_player.pos_y + 1.6f, z};
        Vector3 at = boss->body.at(status.core_open ? boss->body.rig()->core : boss->body.rig()->hit).position;
        if (near_by) at = {near_by->x, near_by->y + 0.18f, near_by->z};
        if (rng_next_f01() < 0.25f) at.y += 6.0f;
        fire_at(eye, at);
    }
};

}  // namespace

TEST(bichos, guardiao_percorre_as_tres_fases_e_cai_com_a_mk2_em_2_a_5_minutos) {
    plain();
    g_inventory[(int)Block::LaserPistol] = 2;
    put_player(kMid - 16.0f, kMid);
    REQUIRE(boss_spawn(kMid, kMid));
    CHECK(!boss_spawn(kMid + 10.0f, kMid));
    if (!g_creatures.front().body.rig()->ready) SKIP("sem os modelos das criaturas");
    Fighter fighter{kMid - 16.0f, (float)kMid};
    std::vector<int> phases;
    std::map<int, float> phase_at;
    std::map<int, int> attacks;
    float seconds = 0.0f, worst_slip = 0.0f;
    int plates_before = 6, called = 0;
    std::map<int, Vector3> planted;
    Act last = Act::None;
    while (boss_state().stage != BossStage::Dead && seconds < 420.0f) {
        const int hp = g_player.hp;
        fighter.frame(seconds);
        tick();
        seconds += kDt;
        const BossStatus status = boss_state();
        if (status.phase > 0 && (phases.empty() || phases.back() != status.phase)) {
            phases.push_back(status.phase);
            phase_at[status.phase] = seconds;
        }
        CHECK_LE(status.plates, plates_before);
        plates_before = status.plates;
        if (g_player.hp < hp) fighter.taken += hp - g_player.hp;
        if (g_player.hp <= 0) ++fighter.deaths;
        g_player.hp = 100;
        g_state = GameState::Playing;
        called = std::max(called, (int)std::count_if(g_creatures.begin(), g_creatures.end(), [](const Creature& c) { return c.type == EnemyType::Crawler; }));
        for (const Creature& c : g_creatures) {
            if (c.type != EnemyType::Guardian) continue;
            if (c.attack.act != last && c.attack.act != Act::None) ++attacks[c.attack.act == Act::Howl ? 99 : (int)c.attack.act];
            last = c.attack.act;
            CHECK_LE(std::hypot(c.x - status.x, c.z - status.z), status.arena_radius + 2.0f);
            if (!c.body.ready() || status.stage != BossStage::Fighting || c.attack.act != Act::None) { planted.clear(); continue; }
            for (int i = 0; i < 4; ++i) {
                const anim::Foot& foot = c.body.gait().foot(i);
                if (!foot.planted) { planted.erase(i); continue; }
                const Vector3 at = sole_of(c, c.body.rig()->legs[(size_t)i]);
                const auto [first, fresh] = planted.try_emplace(i, at);
                if (!fresh) worst_slip = std::max(worst_slip, std::hypot(at.x - first->second.x, at.z - first->second.z));
            }
        }
    }
    if (std::getenv("BICHOS_DIARIO")) {
        std::printf("      caiu em %.0f s; fases em %.0f / %.0f / %.0f s; dano levado %d, mortes %d, rastejadores %d, desliza %.3f\n", seconds, phase_at[1], phase_at[2],
                    phase_at[3], fighter.taken, fighter.deaths, called, worst_slip);
        for (const auto& [act, times] : attacks) std::printf("      golpe %d: %d vezes\n", act, times);
    }
    CHECK(boss_state().stage == BossStage::Dead);
    CHECK((phases == std::vector<int>{1, 2, 3}));
    CHECK_GE(seconds, 120.0f);
    CHECK_LE(seconds, 300.0f);
    CHECK_EQ(plates_before, 0);
    CHECK_GE(called, 2);
    CHECK_LE(called, 4);
    CHECK_LE(worst_slip, 0.03f);
    CHECK_GE(attacks[(int)Act::Stomp], 3);
    CHECK_GE(attacks[(int)Act::Beam], 1);
    CHECK_GE(attacks[(int)Act::Rush], 1);
}

namespace {
Creature* the_guardian() {
    for (Creature& c : g_creatures) if (c.type == EnemyType::Guardian) return &c;
    return nullptr;
}

void run_fight_until(BossStage stage) {
    for (int i = 0; i < 60*20 && boss_state().stage != stage; ++i) {
        g_player.hp = 100;
        tick();
    }
    REQUIRE(boss_state().stage == stage);
}
}  // namespace

TEST(bichos, guardiao_de_longe_quase_nao_se_fere_e_o_jogador_e_avisado) {
    plain();
    g_inventory[(int)Block::LaserPistol] = 3;
    put_player(kMid - 16.0f, kMid);
    REQUIRE(boss_spawn(kMid, kMid));
    if (!the_guardian()->body.rig()->ready) SKIP("sem os modelos das criaturas");
    run_fight_until(BossStage::Fighting);
    auto shoot = [](int shots) {
        const int before = the_guardian()->hp;
        for (int i = 0; i < shots; ++i) {
            cool_down();
            const Creature& c = *the_guardian();
            const Vector3 to = c.body.at(c.body.rig()->hit).position;
            fire_at({to.x - 14.0f, to.y + 1.0f, to.z}, to);
        }
        return before - the_guardian()->hp;
    };
    const int close = shoot(8);
    CHECK_GE(close, 8*10);
    ui::hud_reiniciar();
    put_player(kMid - 46.0f, kMid);
    const int far = shoot(8);
    CHECK_LE(far, 8);
    REQUIRE(ui::g_hud.avisos.atual() != nullptr);
    CHECK(ui::g_hud.avisos.atual()->texto.find("Longe demais") != std::string::npos);
}

TEST(bichos, guardiao_recebe_a_forca_da_carga) {
    plain();
    g_inventory[(int)Block::LaserPistol] = 2;
    put_player(kMid - 16.0f, kMid);
    REQUIRE(boss_spawn(kMid, kMid));
    if (!the_guardian()->body.rig()->ready) SKIP("sem os modelos das criaturas");
    run_fight_until(BossStage::Fighting);
    const auto dealt = [](bool core, bool charged) {
        cool_down();
        const Creature& c = *the_guardian();
        const Vector3 to = c.body.at(core ? c.body.rig()->core : c.body.rig()->hit).position;
        const Vector3 from = Vector3Add(to, Vector3Scale(Vector3Normalize({g_player.pos.x - to.x, 0.0f, g_player.pos.y - to.z}), 12.0f));
        const int before = c.hp;
        if (charged) {                                  // o tiro do aperto vai para o alto
            simulate_mouse_button(MOUSE_BUTTON_LEFT, true);
            for (int i = 0; i < 70; ++i) try_fire_laser_pistol(v3(from), {0.0f, 1.0f, 0.0f}, kDt);
            simulate_mouse_button(MOUSE_BUTTON_LEFT, false);
            try_fire_laser_pistol(v3(from), v3(Vector3Normalize(Vector3Subtract(to, from))), kDt);
        } else fire_at(from, to);
        return before - the_guardian()->hp;
    };
    const int click = dealt(false, false);
    CHECK_GE(click, 1);
    CHECK_GE(dealt(false, true), 4*click);              // casco ou petala: 4,9 vezes o dano puro
    the_guardian()->hp = the_guardian()->max_hp/2;      // so' abre o nucleo da segunda fase em diante
    for (int i = 0; i < 60*90; ++i) {
        g_player.hp = 100;
        tick();
        if (!boss_state().core_open) continue;
        const int weak = dealt(true, false);
        if (!the_guardian()->flinch_weak) continue;
        CHECK_GE(dealt(true, true), 4*weak);
        return;
    }
    REQUIRE(false);                                     // o nucleo nunca se abriu
}

TEST(bichos, explosao_no_guardiao_passa_pelas_regras_dele) {
    plain();
    put_player(kMid - 16.0f, kMid);
    REQUIRE(boss_spawn(kMid, kMid));
    for (int i = 0; i < 10; ++i) tick();
    const int whole = the_guardian()->hp;
    creatures_explosion(kMid, the_guardian()->y, kMid, 6.0f, 500);
    CHECK_EQ(the_guardian()->hp, whole - 1);            // ainda subindo da areia: intocavel
    run_fight_until(BossStage::Fighting);
    const int before = the_guardian()->hp;
    creatures_explosion(the_guardian()->x, the_guardian()->y, the_guardian()->z, 6.0f, 500);
    CHECK_EQ(before - the_guardian()->hp, 500 - enemy_archetype(EnemyType::Guardian).defense);
}

TEST(bichos, sem_o_guardiao_os_rastejadores_fogem_de_vez) {
    plain();
    put_player(kMid - 16.0f, kMid);
    REQUIRE(boss_spawn(kMid, kMid));
    run_fight_until(BossStage::Fighting);
    the_guardian()->hp = the_guardian()->max_hp/2;
    auto crawlers = [] { return std::count_if(g_creatures.begin(), g_creatures.end(), [](const Creature& c) { return c.type == EnemyType::Crawler; }); };
    for (int i = 0; i < 60*20 && crawlers() == 0; ++i) {
        g_player.hp = 100;
        tick();
    }
    REQUIRE(crawlers() > 0);
    for (size_t i = 0; i < g_creatures.size(); ++i)
        if (g_creatures[i].type == EnemyType::Guardian) { wound(i, 99999, {}, {1.0f, 0.0f, 0.0f}, 0.0f, Part::Core, -1); break; }
    REQUIRE(!the_guardian());
    int fighting = 0;
    for (int i = 0; i < 60*15; ++i) {
        g_player.hp = 100;
        tick();
        for (const Creature& c : g_creatures) fighting += c.state == Creature::State::Chasing || c.attack.act != Act::None;
        if (i > 60*8) for (const Creature& c : g_creatures) CHECK_GE(distance_to(c, g_player.pos.x, g_player.pos.y), 15.0f);
    }
    CHECK_EQ(fighting, 0);
    put_player(kFar, kFar);
    tick();
    CHECK(g_creatures.empty());
}

// Salvar no meio da luta: ao carregar, a etapa recomeca inteira, sem barra nem criatura perdida.
TEST(bichos, salvar_no_meio_do_guardiao_recomeca_a_luta) {
    start_world_from_copy(World(kWorldWidth, kWorldHeight, 42));
    campaign::start_new_game();
    int boss_step = -1;
    for (int i = 0; i < (int)campaign::missions()[12].steps.size(); ++i)
        if (campaign::missions()[12].steps[(size_t)i].kind == campaign::StepKind::Boss) boss_step = i;
    REQUIRE(boss_step >= 0);
    campaign::jump_to(12, boss_step);
    const campaign::SitePos door = campaign::site(campaign::Site::Seeder);
    REQUIRE(door.valid());
    put_player((float)door.x + 18.0f, (float)door.z);
    g_player.on_ground = true;
    for (int i = 0; i < 60*8; ++i) {
        game_clock_advance();
        update_game(kDt);
        g_player.hp = 100;
    }
    CHECK(boss_state().stage == BossStage::Fighting);
    REQUIRE(!g_creatures.empty());
    for (Creature& c : g_creatures) if (c.type == EnemyType::Guardian) c.hp /= 2;
    const std::string path = test_data_dir() + "guardiao.tf3d";
    REQUIRE(save_game(path.c_str()));
    REQUIRE(load_game(path.c_str()));
    CHECK(boss_state().stage == BossStage::None);
    CHECK(g_creatures.empty());
    CHECK_EQ(campaign::progress().mission, 12);
    CHECK_EQ(campaign::progress().step, boss_step);
    g_state = GameState::Playing;
    for (int i = 0; i < 60*8; ++i) {
        game_clock_advance();
        update_game(kDt);
        g_player.hp = 100;
    }
    CHECK(boss_state().stage == BossStage::Fighting || boss_state().stage == BossStage::Changing);
    CHECK_GE(boss_state().life, 0.99f);
    // Vencido, a etapa anda.
    for (size_t i = 0; i < g_creatures.size(); ++i)
        if (g_creatures[i].type == EnemyType::Guardian) { wound(i, 99999, {}, {1.0f, 0.0f, 0.0f}, 0.0f, Part::Core, -1); break; }
    for (int i = 0; i < 60*12 && campaign::progress().step == boss_step; ++i) {
        game_clock_advance();
        update_game(kDt);
        g_player.hp = 100;
    }
    CHECK_GE(campaign::progress().step, boss_step + 1);
}

// ============================================================================ custo

TEST(bichos, doze_ativas_cabem_em_um_milissegundo_e_meio) {
    plain();
    for (int i = 0; i < 60; ++i) g_world->set(20 + (i*37)%(kSize - 40), 20 + (i*53)%(kSize - 40), Block::Stone);
    for (int i = 0; i < 12; ++i) add((EnemyType)(i%kEnemyTypeCount), kMid + (12.0f + (float)(i%3)*4.0f)*std::cos(0.52f*(float)i), kMid + (12.0f + (float)(i%3)*4.0f)*std::sin(0.52f*(float)i));
    for (int i = 0; i < 60; ++i) { g_player.hp = 100; tick(); }
    constexpr int kFrames = 60*30;
    const double start = terrain::thread_cpu_ms();
    for (int i = 0; i < kFrames; ++i) {
        put_player(kMid + 14.0f*std::sin(0.01f*(float)i), kMid + 10.0f*std::cos(0.007f*(float)i));
        g_player.hp = 100;
        tick();
        while (g_creatures.size() > 12) g_creatures.pop_back();
    }
    const double each = (terrain::thread_cpu_ms() - start)/kFrames;
    std::printf("      12 criaturas: %.3f ms de CPU por quadro\n", each);
    CHECK_GE((int)g_creatures.size(), 12);
#ifdef NDEBUG
    CHECK_LE(each, 1.5);
#endif
}
