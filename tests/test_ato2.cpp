// O Ato II jogado de verdade (missoes 5 a 8) e o que ele muda no mundo.

#include "robo_campanha.h"

#include "loose_objects.h"
#include "minimap.h"
#include "motorista_rover.h"
#include "physics/simulation.h"
#include "vehicle/rover.h"

extern float g_atmosphere, g_temperature, g_co2_level;

namespace {

constexpr int kVoice = 4, kVesper = 5, kBreathe = 6, kSand = 7;

// Como o Ato I deixa o jogador: base acesa, postes ligados, Mk II, extrator e gerador construidos, manha.
void begin_act_two(unsigned seed, int level) {
    g_settings.difficulty = level;
    begin(seed);
    for (const Block b : {Block::SolarPanel, Block::WaterExtractor, Block::OxygenGenerator}) colony::note_built(b);
    apply(Effect::PistolMk2, Site::Supplies);
    for (int i = 0; i < 3; ++i) apply(Effect::LightPost, (Site)((int)Site::Post1 + i));
    g_progress.flags |= kHasPostParts | kBlackBox;
    g_player.hp = 100;
    g_player_oxygen = 100.0f;
    g_day_time = kDayLength * 0.30f;
    teleport_player_to(g_base_x, g_base_y + 38);
    jump_to(kVoice, 0);
}

int step_of(int mission, StepKind kind, int skip = 0) {
    const auto& steps = missions()[(size_t)mission].steps;
    for (int i = 0; i < (int)steps.size(); ++i)
        if (steps[(size_t)i].kind == kind && skip-- == 0) return i;
    return -1;
}

void stand(SitePos at, int dx = 0, int dz = 0) { teleport_player_to(at.x + dx, at.z + dz); }

void play_act_two(unsigned seed, int level, int choice) {
    CASE("semente " << seed << " dificuldade " << level << " escolha " << choice + 1);
    begin_act_two(seed, level);
    Robot robot;
    robot.choice = choice;
    robot.wrong_first = true;
    float ends[4] = {};
    for (int m = 0; m < 4; ++m) {
        const int components = g_inventory[(size_t)Block::Components];
        robot.play_until(kVoice + m + 1, 0, 1500.0f);
        ends[m] = robot.played;
        if (m != 1) continue;
        CHECK(has(kHelenaHome));
        CHECK_EQ(has(kLabData), choice == 0);
        CHECK(colony::ever_built(Block::Habitat));
        // 6 do premio, mais 4 de quem voltou pelos dados; o Habitat nao gasta componentes.
        CHECK_EQ(g_inventory[(size_t)Block::Components], components + (choice == 0 ? 10 : 6));
    }
    std::printf("      semente %u nivel %d escolha %d: Voz %.0f s, Vesper %.0f s, Respirar %.0f s, Areia %.0f s; mortes %d, menor O2 %.0f\n", seed, level,
                choice + 1, ends[0], ends[1] - ends[0], ends[2] - ends[1], ends[3] - ends[2], robot.deaths, robot.lowest_oxygen);
    CHECK(!robot.wrong_first);                 // errou a ordem uma vez e a sequencia recomecou
    CHECK(!story());                           // o Ato III ainda nao existe: jogo livre
    CHECK_EQ(progress().mission, 8);
    CHECK(has(kAntennaAligned) && has(kRegionRevealed) && has(kChargesBlown) && has(kRuinsOpen) && has(kHasSeed));
    CHECK(colony::ever_built(Block::CO2Factory));
    CHECK_GE(g_atmosphere, 45.0f);
    CHECK(g_temperature < 0.0f);               // o gelo do Ato III continua gelo
    CHECK_LE(robot.deaths, level == 2 ? 8 : 4);
}

}  // namespace

TEST(ato2, do_comeco_ao_fim_semente_42_normal) { play_act_two(42, 1, 0); }
TEST(ato2, do_comeco_ao_fim_semente_42_normal_partindo) { play_act_two(42, 1, 1); }
TEST(ato2, do_comeco_ao_fim_semente_42_facil) { play_act_two(42, 0, 1); }
TEST(ato2, do_comeco_ao_fim_semente_42_dificil) { play_act_two(42, 2, 0); }
TEST(ato2, do_comeco_ao_fim_semente_7) { play_act_two(7, 1, 0); }
TEST(ato2, do_comeco_ao_fim_semente_1337) { play_act_two(1337, 1, 1); }

// Morre no meio de cada missao, volta ao ultimo ponto e termina.
TEST(ato2, morrer_no_meio_de_cada_missao) {
    begin_act_two(42, 1);
    Robot robot;
    robot.choice = 0;
    const std::pair<int, int> deaths[] = {{kVoice, step_of(kVoice, StepKind::Kill)},
                                          {kVesper, step_of(kVesper, StepKind::Kill)},
                                          {kBreathe, step_of(kBreathe, StepKind::GoTo)},
                                          {kSand, step_of(kSand, StepKind::Boss)}};
    for (const auto& [mission, step] : deaths) {
        CASE("missao " << mission + 1 << " etapa " << step + 1);
        robot.play_until(mission, step, 1500.0f);
        REQUIRE(progress().mission == mission && progress().step == step);
        for (int i = 0; i < 60 * 4 && progress().step == step; ++i) robot.play_one_frame();
        const int before = robot.deaths;
        const uint32_t flags = progress().flags;
        player_died(DeathCause::Creature, "Espreitador");
        robot.come_back();
        CHECK_EQ(robot.deaths, before + 1);
        CHECK(story());
        CHECK_EQ(progress().mission, mission);
        CHECK_GE(progress().step, step - 1);                // no maximo uma etapa perdida
        CHECK_EQ(progress().flags & kHelenaMet, flags & kHelenaMet);
        robot.play_until(mission + 1, 0, 1500.0f);          // e da' para terminar
    }
    CHECK(!story());
    CHECK(has(kHasSeed));
}

// ============================================================================ saves de antes do Ato II

TEST(ato2, save_do_ato_1_ganha_os_lugares_novos_em_volta_dos_seus) {
    begin(42);
    Progress old = progress();
    old.mode = Mode::Free;                     // terminou o Ato I numa versao que parava ali
    old.mission = 4;
    old.step = 0;
    old.flags = (old.flags | kBaseLit) & ~(uint32_t)kGroundReady;
    // As ruinas que ele tem gravadas nao sao as que o mundo de hoje daria.
    old.sites[(size_t)Site::Ruins] = old.sites[(size_t)Site::Nest];
    for (int i = (int)Site::Obelisk1; i < kSiteCount; ++i) old.sites[(size_t)i] = {};
    // O bloco como aquela versao escrevia: 26 lugares e nada depois deles.
    SaveWriter out;
    out.put((uint8_t)old.mode);
    out.put(old.mission); out.put(old.step); out.put(old.count); out.put(old.wave);
    out.put(old.timer); out.put(old.intro);
    out.put(old.used); out.put(old.flags); out.put(old.choices); out.put(old.collectibles);
    out.put((uint8_t)old.killed.size());
    for (const int32_t n : old.killed) out.put(n);
    out.put((uint8_t)26);
    for (int i = 0; i < 26; ++i) out.put(old.sites[(size_t)i]);
    SaveReader in(out.bytes.data(), out.bytes.size());
    const std::optional<Progress> read_back = read(in);
    REQUIRE(read_back.has_value());
    CHECK_EQ(read_back->burst, 0.0f);
    restore(*read_back);
    CHECK(story());
    CHECK_EQ(progress().mission, 4);
    const SitePos ruins = site(Site::Ruins);
    CHECK_EQ(ruins.x, old.sites[(size_t)Site::Ruins].x);
    for (int i = 0; i < 3; ++i) {
        const SitePos at = site((Site)((int)Site::Obelisk1 + i));
        REQUIRE(at.valid());
        const float away = std::hypot((float)(at.x - ruins.x), (float)(at.z - ruins.z));
        CHECK(away >= 12.0f && away <= 20.0f);
    }
    // No meio do Ato I tambem abre, na mesma etapa.
    old.mode = Mode::Story;
    old.mission = 2;
    old.step = 1;
    restore(old);
    CHECK_EQ(progress().mission, 2);
    CHECK_EQ(progress().step, 1);
    CHECK(site(Site::VesperLab).valid());
}

// ============================================================================ lugares

// O chao aplainado nao vira parede: chega-se andando a cada lugar do Ato II, e os objetos nao barram a mao.
TEST(ato2, lugares_alcancaveis_depois_de_aplainar) {
    for (const unsigned seed : {42u, 7u, 1337u, 100u, 137u}) {
        begin(seed);
        const WalkField walk = walk_from(*g_world, g_base_x, g_base_y + 34);
        for (const Site s : {Site::Peak, Site::Vesper, Site::VesperLab, Site::Fissure1, Site::Fissure2, Site::Fissure3, Site::Ruins,
                             Site::Obelisk1, Site::Obelisk2, Site::Obelisk3}) {
            const SitePos at = site(s);
            CASE("semente " << seed << " " << site_name(s) << " em " << at.x << "," << at.z);
            CHECK(walk.at(at.x, at.z) != WalkField::kFar);
            if (s == Site::Peak) CHECK_LE((int)walk.at(at.x, at.z), 1600);
            // De algum lado, um ponto livre de disco ao alcance da mao.
            int reachable = 0;
            const std::vector<Obstacle> solids = obstacles();
            for (int dz = -3; dz <= 3; ++dz)
                for (int dx = -3; dx <= 3; ++dx) {
                    if (std::hypot((float)dx, (float)dz) > 2.9f || walk.at(at.x + dx, at.z + dz) == WalkField::kFar) continue;
                    reachable += std::none_of(solids.begin(), solids.end(), [&](const Obstacle& o) {
                        return std::hypot(o.x - (float)(at.x + dx), o.z - (float)(at.z + dz)) < o.radius + 0.3f;
                    });
                }
            CHECK_GE(reachable, 4);
        }
    }
}

// Com a mochila, em linha quase reta: sobe e desce como quem voa, sem seguir o caminho a pe'.
TEST(ato2, pico_alcancavel_com_o_jato) {
    begin_act_two(42, 1);
    const SitePos peak = site(Site::Peak);
    const WalkField walk = walk_from(*g_world, peak.x, peak.z);
    Vec2 from{};
    for (int i = 0; i < 64 && from.x == 0.0f; ++i) {
        const float a = (float)i * 0.0982f;
        const int x = peak.x + (int)std::lround(std::cos(a) * 70.0f), z = peak.z + (int)std::lround(std::sin(a) * 70.0f);
        if (walk.at(x, z) != WalkField::kFar) from = {(float)x, (float)z};
    }
    REQUIRE(from.x != 0.0f);
    teleport_player_to((int)from.x, (int)from.y);
    Robot robot;
    robot.release();
    for (int i = 0; i < 60 * 150 && progress().step == 0; ++i) {
        robot.look_toward((float)peak.x, (float)peak.z);
        simulate_key(KEY_W, true);
        simulate_key(KEY_SPACE, g_player.jetpack_fuel > 5.0f && i % 260 > 20);
        robot.frame();
    }
    robot.release();
    CHECK_EQ(progress().step, 1);
}

// ============================================================================ mapa, scanner, obeliscos

TEST(ato2, mapa_mostra_a_regiao_so_depois_da_missao_5) {
    begin_act_two(42, 1);
    const auto shown = [](Site s) {
        const auto& places = ui::locais_do_mapa();
        return std::any_of(places.begin(), places.end(), [&](const ui::LocalMapa& p) { return p.x == site(s).x && p.y == site(s).z; });
    };
    CHECK(!shown(Site::Vesper));
    CHECK(!shown(Site::Fissure2));
    jump_to(kVoice, step_of(kVoice, StepKind::GoTo, 1));
    Robot robot;
    stand(site(Site::Panel), 2, 6);
    for (int i = 0; i < 30; ++i) robot.frame();
    CHECK_EQ(progress().mission, kVesper);
    for (const Site s : {Site::Peak, Site::Vesper, Site::Fissure1, Site::Fissure2, Site::Fissure3}) CHECK(shown(s));
    CHECK(!shown(Site::Ruins));                // essas quem acha e' o scanner
}

TEST(ato2, ruinas_se_acham_com_o_scanner_na_tempestade) {
    begin_act_two(42, 1);
    jump_to(kSand, 0);
    Robot robot;
    robot.frame();
    CHECK_EQ(objective_site(), Site::None);
    CHECK(!ui::objetivo_atual().com_alvo);
    CHECK(weather_now().kind == Weather::DustStorm);
    robot.press(KEY_T);
    CHECK_EQ(objective_site(), Site::Ruins);
    CHECK(ui::objetivo_atual().com_alvo);
    for (int i = 0; i < 60 * 26; ++i) robot.frame();
    CHECK_EQ(objective_site(), Site::None);    // o marcador se apaga; o scanner responde de novo na hora
    robot.press(KEY_T);
    CHECK_EQ(objective_site(), Site::Ruins);
    for (int i = 0; i < 60 * 20; ++i) robot.frame();
    CHECK_GE(weather_now().storm, 0.5f);
}

TEST(ato2, ordem_dos_obeliscos_esta_na_parede) {
    begin_act_two(42, 1);
    std::vector<int> orders;
    for (const unsigned seed : {1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 10u, 11u, 12u}) {
        g_world->seed = seed;
        int seen = 0;
        for (int i = 0; i < 3; ++i) seen |= 1 << obelisk_symbol(i) | 8 << mural_symbol(i);
        CHECK_EQ(seen, 63);                    // cada simbolo uma vez, nos obeliscos e na parede
        orders.push_back((int)next_obelisk());
    }
    CHECK(std::adjacent_find(orders.begin(), orders.end(), std::not_equal_to<>()) != orders.end());
    g_world->seed = 42;
    jump_to(kSand, 1);
    for (int i = 0; i < 3; ++i) {
        const Site next = next_obelisk();
        CHECK_EQ(obelisk_symbol((int)next - (int)Site::Obelisk1), mural_symbol(i));
        g_progress.used |= 1u << (int)next;
    }
    CHECK(next_obelisk() == Site::None);
}

// ============================================================================ o ceu

TEST(ato2, ceu_muda_em_um_minuto_e_continua_depois_de_carregar) {
    begin_act_two(42, 1);
    jump_to(kBreathe, step_of(kBreathe, StepKind::Interact, 1));
    stand(site(Site::Panel), 0, 2);
    Robot robot;
    const float before = g_atmosphere;
    for (int i = 0; i < 60 * 6 && !has(kChargesBlown); ++i) robot.use(Site::Panel);
    REQUIRE(has(kChargesBlown));
    robot.release();
    for (int i = 0; i < 60 * 30; ++i) robot.frame();
    const float half = g_atmosphere;
    CHECK(half > before + 12.0f && half < before + 30.0f);
    reopen("ceu");
    CHECK(progress().burst > 25.0f && progress().burst < 40.0f);
    for (int i = 0; i < 60 * 36; ++i) robot.frame();
    CHECK_GE(g_atmosphere, 45.0f);
    CHECK(g_temperature < 0.0f);
    // Com o ceu novo, o clima passa a mudar sozinho.
    bool wild = false;
    for (int i = 0; i < 60 * 60 * 20 && !wild; ++i) {
        weather_update(kDt);
        wild = weather_now().kind != Weather::Calm && progress().burst >= kBurstSeconds;
        if (progress().burst < kBurstSeconds) robot.frame();
    }
    CHECK(wild);
}

TEST(ato2, fabrica_nao_derrete_o_planeta_antes_do_ato_3) {
    begin_act_two(42, 1);
    g_atmosphere = 47.0f;
    g_co2_level = 39.5f;
    Robot robot;
    for (int i = 0; i < 60 * 3; ++i) {
        g_co2_level += 0.5f;
        g_atmosphere += 0.5f;
        robot.frame();
    }
    CHECK_LE(g_co2_level, 41.0f);
    CHECK_LE(g_atmosphere, 61.0f);
}

// ============================================================================ Helena

TEST(ato2, helena_acompanha_a_pe_embarca_e_fica_na_base) {
    begin_act_two(42, 1);
    CHECK(!helena_visible());
    g_progress.flags |= kHelenaMet;
    g_progress.choices |= 2u << (kVesper * 2);
    jump_to(kVesper, step_of(kVesper, StepKind::Drive, 1));
    stand(site(Site::Vesper), 2, 2);
    Robot robot;
    robot.frame();
    REQUIRE(helena_visible());
    const auto away = [] { return std::hypot(helena_position().x - g_player.pos.x, helena_position().z - g_player.pos.y); };
    CHECK_LE(away(), 6.0f);
    float farthest = 0.0f;
    for (int i = 0; i < 60 * 40; ++i) {
        robot.play_one_frame();
        farthest = std::max(farthest, away());
        CHECK_GE(helena_position().y, terrain_support_y(*g_world, helena_position().x, helena_position().z) - 0.3f);
    }
    CHECK_LE(farthest, 14.0f);
    robot.release();
    // No rover, no banco do lado.
    rover::place_at(g_player.pos.x + 2.4f, g_player.pos.y, 0.0f);
    REQUIRE(rover::enter());
    robot.frame();
    CHECK(helena_aboard());
    rover::leave();
    for (int i = 0; i < 5; ++i) robot.frame();
    CHECK(!helena_aboard());
    CHECK_LE(away(), 7.0f);
    // Carregar no meio do caminho: ela aparece ao lado, nao some.
    reopen("helena");
    robot.frame();
    CHECK(helena_visible());
    CHECK_LE(away(), 7.0f);
    // H leva os dois.
    spawn_player_at_base();
    robot.frame();
    robot.frame();
    CHECK_LE(away(), 14.0f);
    stand(site(Site::Panel), 1, 5);
    for (int i = 0; i < 60 * 3; ++i) robot.frame();
    CHECK(has(kHelenaHome));
    stand(site(Site::Post1));
    for (int i = 0; i < 60 * 60; ++i) robot.frame();
    CHECK(helena_visible());
    CHECK_LE(std::hypot(helena_position().x - g_base_x, helena_position().z - g_base_y), 60.0f);
}

TEST(ato2, posto_enche_o_tanque) {
    begin_act_two(42, 1);
    jump_to(kVesper, 0);
    stand(site(Site::Vesper), 1, 1);
    g_player_oxygen = 20.0f;
    Robot robot;
    for (int i = 0; i < 60 * 10; ++i) robot.frame();
    CHECK_GE(g_player_oxygen, 95.0f);
}

// Atropelar o Guardiao passa pela mesma conta dos tiros: emergindo, ele quase nao se fere.
TEST(ato2, atropelar_o_guardiao_respeita_as_placas) {
    begin_act_two(42, 1);
    const SitePos at = site(Site::Seeder);
    stand(at, 20, 0);
    REQUIRE(boss_spawn((float)at.x, (float)at.z, true));
    REQUIRE(!g_creatures.empty());
    const auto boss = std::find_if(g_creatures.begin(), g_creatures.end(), [](const Creature& c) { return c.type == EnemyType::Guardian; });
    REQUIRE(boss != g_creatures.end());
    const int life = boss->hp;
    CHECK(creatures_struck(boss->x - 1.0f, boss->z, 90.0f, 1.1f, 1.7f, 12.0f, 0.0f, 400) > 0.0f);
    const auto after = std::find_if(g_creatures.begin(), g_creatures.end(), [](const Creature& c) { return c.type == EnemyType::Guardian; });
    REQUIRE(after != g_creatures.end());
    CHECK_LE(life - after->hp, 2);
}

// ============================================================================ ao volante

TEST(ato2, ao_volante_o_E_nao_instala_carga) {
    begin_act_two(42, 1);
    jump_to(kBreathe, 0);
    const SitePos at = site(Site::Fissure1);
    const float length = distance_to(at), dx = (g_player.pos.x - at.x) / length, dz = (g_player.pos.y - at.z) / length;
    stand(at, (int)std::lround(6.0f * dx), (int)std::lround(6.0f * dz));
    rover::place_at(at.x + 1.6f * dx, at.z + 1.6f * dz, std::atan2(dz, -dx) * (180.0f / kPi));
    REQUIRE(rover::enter());
    Robot robot;
    simulate_key(KEY_E, true);
    for (int i = 0; i < 60 * 4; ++i) robot.frame();
    simulate_key(KEY_E, false);
    CHECK(rover::driving());
    CHECK(!site_used(Site::Fissure1));
    REQUIRE(prompt() != nullptr);
    CHECK_EQ(std::string(prompt()->action), "Sair do rover");
    CHECK_EQ(prompt()->progress, 0.0f);
    robot.press(KEY_V);
    CHECK(!rover::driving());
    REQUIRE(distance_to(at) < 8.0f);
    for (int i = 0; i < 60 * 40 && !site_used(Site::Fissure1); ++i) robot.use(Site::Fissure1);
    robot.release();
    CHECK(site_used(Site::Fissure1));
}

// O corpo de quem dirige e' a lataria: os objetos nao o arrancam do banco.
TEST(ato2, objeto_colado_nao_tira_o_jogador_do_volante) {
    begin_act_two(42, 1);
    const SitePos panel = site(Site::Panel);
    rover::place_at(panel.x + 0.15f, panel.z, 0.0f);
    REQUIRE(rover::enter());
    Robot robot;
    for (int i = 0; i < 60; ++i) robot.frame();
    CHECK(rover::driving());
}

// A missao 6 com o rover: ida ao Posto Vesper, e a volta com Helena no banco do lado.
TEST(ato2, vesper_de_rover_ida_e_volta) {
    begin_act_two(42, 1);
    jump_to(kVesper, 0);
    Robot robot;
    robot.choice = 1;
    robot.frame();
    rover::bring_home();
    const auto board = [&] {
        for (int i = 0; i < 60 * 120 && !rover::in_reach(); ++i) {
            const Vec3 at = rover::state().pose.position;
            robot.walk({(int16_t)std::lround(at.x), (int16_t)std::lround(at.z)});
        }
        robot.release();
        REQUIRE(rover::in_reach());
        robot.press(KEY_V);
        REQUIRE(rover::driving());
    };
    const auto drive = [&](Site where, float near) {
        const int step = progress().step;
        const Vec3 at = rover::state().pose.position;
        const std::vector<Vec2> path = motorista::plan({at.x, at.z}, {(float)site(where).x, (float)site(where).z}, near);
        REQUIRE(path.size() > 20);
        const motorista::Trip trip = motorista::follow(path, 420.0f, [&] {
            robot.frame();
            return progress().step == step && rover::driving();
        });
        std::printf("      ate' %s: %.0f m em %.0f s, casco %.0f, bateria %.0f\n", site_name(where), trip.length, trip.seconds, trip.hull, rover::state().battery);
        CHECK(rover::driving());
        CHECK_EQ(progress().step, step + 1);
        CHECK_GE(trip.hull, 30.0f);
        for (int i = 0; i < 60 * 10 && std::fabs(rover::speed()) > 1.0f; ++i) {
            simulate_key(KEY_SPACE, true);
            robot.frame();
        }
        robot.release();
    };
    board();
    drive(Site::Vesper, 16.0f);
    robot.press(KEY_V);
    CHECK(!rover::driving());
    robot.play_until(kVesper, step_of(kVesper, StepKind::Drive, 1), 900.0f);
    CHECK(has(kHelenaMet));
    board();
    std::printf("      Helena a %.1f m do rover na partida\n", std::hypot(helena_position().x - g_player.pos.x, helena_position().z - g_player.pos.y));
    drive(Site::Panel, 8.0f);
    CHECK(helena_aboard());                    // de longe, ela embarca com o rover ja' andando
    CHECK(has(kHelenaHome));
    robot.press(KEY_V);
    for (int i = 0; i < 5; ++i) robot.frame();
    CHECK(!helena_aboard());
    rover::bring_home();                       // o caminho do robo nao contorna rover largado na frente da caixa
    robot.play_until(kVesper + 1, 0, 600.0f);
    CHECK_EQ(progress().mission, kBreathe);
}

// ============================================================================ recarregar no meio

TEST(ato2, recarregar_com_um_obelisco_aceso) {
    begin_act_two(42, 1);
    jump_to(kSand, 1);
    const Site first = next_obelisk();
    stand(site(first), 1, 3);
    Robot robot;
    for (int i = 0; i < 60 * 30 && !site_used(first); ++i) robot.use(first);
    robot.release();
    REQUIRE(site_used(first));
    const Site second = next_obelisk();
    reopen("obelisco");
    CHECK_EQ(progress().mission, kSand);
    CHECK_EQ(progress().step, 1);
    CHECK_EQ(progress().count, 1);
    CHECK(site_used(first));
    CHECK(next_obelisk() == second);
    CHECK(!has(kRuinsOpen));
    robot.play_until(kSand, 2, 200.0f);
    CHECK(has(kRuinsOpen));
}

TEST(ato2, recarregar_com_uma_carga_instalada) {
    begin_act_two(42, 1);
    jump_to(kBreathe, 0);
    const SitePos at = site(Site::Fissure1);
    stand(at, 1, 2);
    Robot robot;
    for (int i = 0; i < 60 * 30 && !site_used(Site::Fissure1); ++i) robot.use(Site::Fissure1);
    robot.release();
    REQUIRE(site_used(Site::Fissure1));
    reopen("carga");
    CHECK_EQ(progress().mission, kBreathe);
    CHECK_EQ(progress().step, 0);
    CHECK_EQ(progress().count, 1);
    CHECK(site_used(Site::Fissure1) && !site_used(Site::Fissure2) && !site_used(Site::Fissure3));
    const std::vector<Obstacle> solids = obstacles();
    CHECK(std::any_of(solids.begin(), solids.end(), [&](const Obstacle& o) { return std::hypot(o.x - at.x, o.z - at.z) < 0.1f; }));
    robot.play_until(kBreathe, 1, 900.0f);     // faltam duas, e so' duas
    CHECK_EQ(progress().step, 1);
}

TEST(ato2, recarregar_entre_os_estouros_da_detonacao) {
    begin_act_two(42, 1);
    jump_to(kBreathe, step_of(kBreathe, StepKind::Interact, 1));
    stand(site(Site::Panel), 0, 2);
    Robot robot;
    for (int i = 0; i < 60 * 6 && !has(kChargesBlown); ++i) robot.use(Site::Panel);
    REQUIRE(has(kChargesBlown));
    robot.release();
    while (progress().burst < 2.4f) robot.frame();     // o primeiro estouro ja' foi (1,2 s); o segundo, em 3,6
    reopen("estouros");
    CHECK_NEAR(progress().burst, 2.4f, 0.1f);
    CHECK(has(kChargesBlown));
    CHECK_EQ(progress().mission, kBreathe);
    // Um alvo em cada fenda conta os estouros que faltam. Perto do jogador, senao o jogo o recolhe.
    int hit[3] = {};
    for (int i = 0; i < 3; ++i) {
        const SitePos at = site((Site)((int)Site::Fissure1 + i));
        stand(at, 40, 0);
        Creature c = make_creature(EnemyType::Brute, (float)at.x + 3.0f, (float)at.z);
        c.mission = true;
        c.stun = 60.0f;
        c.hp = c.max_hp = 1000;
        g_creatures.clear();
        g_creatures.push_back(c);
        const float until = i == 0 ? 3.0f : 3.6f + 2.4f * (float)(i - 1) + 0.2f;
        while (progress().burst < until) robot.frame();
        REQUIRE(!g_creatures.empty());
        hit[i] = 1000 - g_creatures.front().hp;
    }
    CHECK_EQ(hit[0], 0);                       // o que ja' estourou nao estoura de novo
    CHECK(hit[1] > 0);
    CHECK(hit[2] > 0);
    for (int i = 0; i < 60 * 70; ++i) robot.frame();
    CHECK_GE(g_atmosphere, 45.0f);
}

// ============================================================================ pedras soltas

TEST(ato2, pedra_solta_nao_nasce_dentro_de_objeto) {
    begin_act_two(42, 1);
    const auto scatter = [] {
        loose::clear_around(g_player.pos.x, g_player.pos.y, 1e6f);
        loose::reset();
        for (int i = 0; i < 400; ++i) loose::update(*g_world, kDt);
        std::vector<Vec2> out;
        for (const loose::Object& o : loose::objects()) {
            const Vec3 at = physics::pose(o.body).position;
            out.push_back({at.x, at.z});
        }
        return out;
    };
    stand(site(Site::FrozenLake), 0, 0);
    std::vector<Vec2> stones = scatter();
    REQUIRE(stones.size() >= 3);
    // Um obelisco onde ja' se sabe que nasce pedra.
    for (int i = 0; i < 3; ++i)
        g_progress.sites[(size_t)Site::Obelisk1 + (size_t)i] = {(int16_t)std::lround(stones[(size_t)i].x), (int16_t)std::lround(stones[(size_t)i].y)};
    const std::vector<Obstacle> solids = obstacles();
    stones = scatter();
    CHECK(!stones.empty());
    for (const Vec2& p : stones)
        for (const Obstacle& o : solids) CHECK_GE(std::hypot(o.x - p.x, o.z - p.y), o.radius);
}
