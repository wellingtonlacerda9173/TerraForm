// O Ato III jogado de verdade (missoes 9 a 11) e o que ele muda no mundo.

#include "robo_campanha.h"

#include "vehicle/rover.h"

extern float g_atmosphere, g_temperature, g_co2_level;

namespace {

// Como o Ato II deixa o jogador: Helena em casa, ceu novo, Semente na mao, manha.
void begin_act_three(unsigned seed, int level, int mission = kThawMission, int step = 0) {
    g_settings.difficulty = level;
    begin(seed);
    for (const Block b : {Block::SolarPanel, Block::WaterExtractor, Block::OxygenGenerator, Block::Habitat, Block::CO2Factory}) colony::note_built(b);
    apply(Effect::PistolMk2, Site::Supplies);
    for (int i = 0; i < 3; ++i) apply(Effect::LightPost, (Site)((int)Site::Post1 + i));
    g_progress.flags |= kHasPostParts | kBlackBox | kAntennaAligned | kRegionRevealed | kHelenaMet | kHelenaHome | kChargesBlown | kRuinsFound | kRuinsOpen | kHasSeed;
    g_progress.burst = kBurstSeconds;
    g_atmosphere = 47.0f;
    g_co2_level = 16.0f;
    g_player.hp = 100;
    g_player_oxygen = 100.0f;
    g_day_time = kDayLength * 0.30f;
    teleport_player_to(g_base_x, g_base_y + 38);
    jump_to(mission, step);
}

int step_of(int mission, StepKind kind, int skip = 0) {
    const auto& steps = missions()[(size_t)mission].steps;
    for (int i = 0; i < (int)steps.size(); ++i)
        if (steps[(size_t)i].kind == kind && skip-- == 0) return i;
    return -1;
}

void stand(SitePos at, int dx = 0, int dz = 0) { teleport_player_to(at.x + dx, at.z + dz); }

int count_ground(SitePos at, int radius, Block kind) {
    int count = 0;
    for (int dz = -radius; dz <= radius; ++dz)
        for (int dx = -radius; dx <= radius; ++dx) count += g_world->get_ground(at.x + dx, at.z + dz) == kind;
    return count;
}

// Quatro minutos de noite em jogo livre no posto: o maximo de criaturas vivas ao mesmo tempo.
size_t free_night_peak(Robot& robot) {
    leave_story();
    g_creatures.clear();
    stand(site(Site::Vesper));
    size_t most = 0;
    for (int i = 0; i < 60 * 240; ++i) {
        g_player.hp = 100;
        g_player_oxygen = 100.0f;
        g_day_time = kDayLength * 0.95f;
        robot.frame();
        most = std::max(most, g_creatures.size());
    }
    return most;
}

// Cavar como o jogador cava: o chao desce, vira terra e a agua vizinha procura o buraco.
void dig(int x, int z, int height) {
    g_world->set_height(x, z, (int16_t)height);
    g_world->set_ground(x, z, Block::Dirt);
    g_world->set(x, z, Block::Dirt);
    for (const auto& [dx, dz] : {std::pair{0, 0}, {1, 0}, {-1, 0}, {0, 1}, {0, -1}}) water_flood_from(*g_world, x + dx, z + dz);
}

void play_act_three(unsigned seed, int level) {
    CASE("semente " << seed << " dificuldade " << level);
    begin_act_three(seed, level);
    Robot robot;
    float ends[3] = {};
    for (int m = 0; m < 3; ++m) {
        robot.play_until(kThawMission + m + 1, 0, 1500.0f);
        ends[m] = robot.played;
    }
    std::printf("      semente %u nivel %d: Degelo %.0f s, Ninho %.0f s, Fogo %.0f s; mortes %d, menor O2 %.0f\n", seed, level, ends[0],
                ends[1] - ends[0], ends[2] - ends[1], robot.deaths, robot.lowest_oxygen);
    CHECK(story());                            // segue para o Ato IV
    CHECK_EQ(progress().mission, 11);
    CHECK(has(kLakeThawed) && has(kNestsBlown) && has(kHasCore) && has(kThermalSuit));
    CHECK_EQ(weapon_level(), 3);
    CHECK_LE(robot.deaths, level == 2 ? 8 : 4);
}

}  // namespace

TEST(ato3, do_comeco_ao_fim_semente_42_normal) { play_act_three(42, 1); }
TEST(ato3, do_comeco_ao_fim_semente_42_facil) { play_act_three(42, 0); }
TEST(ato3, do_comeco_ao_fim_semente_42_dificil) { play_act_three(42, 2); }
TEST(ato3, do_comeco_ao_fim_semente_7) { play_act_three(7, 1); }
TEST(ato3, do_comeco_ao_fim_semente_1337) { play_act_three(1337, 1); }

// Morre no meio de cada etapa de perigo, volta ao ultimo ponto e termina.
TEST(ato3, morrer_no_meio_de_cada_missao) {
    begin_act_three(42, 1);
    Robot robot;
    const std::pair<int, int> deaths[] = {{kThawMission, step_of(kThawMission, StepKind::Protect)}, {kThawMission, step_of(kThawMission, StepKind::Escape)},
                                          {kNestMission, step_of(kNestMission, StepKind::Escape)}, {kNestMission, step_of(kNestMission, StepKind::Defend)},
                                          {kFireMission, step_of(kFireMission, StepKind::Interact)}, {kFireMission, step_of(kFireMission, StepKind::Escape)}};
    for (const auto& [mission, step] : deaths) {
        CASE("missao " << mission + 1 << " etapa " << step + 1);
        robot.play_until(mission, step, 1500.0f);
        REQUIRE(progress().mission == mission && progress().step == step);
        for (int i = 0; i < 60 * 3 && progress().step == step; ++i) robot.play_one_frame();
        const int before = robot.deaths;
        player_died(DeathCause::Creature, "Rastejador");
        robot.come_back();
        CHECK_EQ(robot.deaths, before + 1);
        CHECK(story());
        CHECK_EQ(progress().mission, mission);
        CHECK_GE(progress().step, step - 1);                // no maximo uma etapa perdida
    }
    robot.play_until(kFireMission + 1, 0, 1500.0f);
    CHECK(story());
    CHECK(has(kThermalSuit));
}

// Salvar e abrir ao entrar em cada etapa: a mesma etapa, os mesmos lugares, e o robo termina dali.
TEST(ato3, salvar_e_carregar_em_cada_etapa) {
    begin_act_three(42, 1);
    Robot robot;
    for (int mission = kThawMission; mission <= kFireMission; ++mission)
        for (int step = 0; step < (int)missions()[(size_t)mission].steps.size(); ++step) {
            CASE("missao " << mission + 1 << " etapa " << step + 1);
            robot.play_until(mission, step, 1500.0f);
            const Progress saved = progress();
            reopen("ato3");
            CHECK_EQ(progress().mission, saved.mission);
            CHECK_EQ(progress().step, saved.step);
            CHECK_EQ(progress().flags, saved.flags);
            CHECK_EQ(progress().nests, saved.nests);
            CHECK_EQ(progress().river.size(), saved.river.size());
            CHECK_EQ(progress().thaw, saved.thaw);
            // Pavio aceso volta ao comeco: quem carrega tem o tempo inteiro de correr.
            CHECK_EQ(progress().fuse, saved.fuse > 0.0f && !(saved.flags & kNestsBlown) ? 0.01f : saved.fuse);
            CHECK_EQ(progress().eruption, saved.eruption);
            CHECK_EQ(site(Site::FrozenLake).x, saved.sites[(size_t)Site::FrozenLake].x);
        }
    robot.play_until(kFireMission + 1, 0, 1500.0f);
    CHECK(story());
}

// ============================================================================ saves de antes do Ato III

TEST(ato3, save_do_meio_do_ato_2_continua_abrindo) {
    begin(42);
    Progress old = progress();
    old.mission = 6;
    old.step = 1;
    old.flags = (old.flags | kBaseLit | kGroundReady) & ~(uint32_t)kAct3Ready;
    SaveWriter out;
    out.put((uint8_t)old.mode);
    out.put(old.mission); out.put(old.step); out.put(old.count); out.put(old.wave);
    out.put(old.timer); out.put(old.intro);
    out.put(old.used); out.put(old.flags); out.put(old.choices); out.put(old.collectibles);
    out.put((uint8_t)old.killed.size());
    for (const int32_t n : old.killed) out.put(n);
    out.put((uint8_t)old.sites.size());
    for (const SitePos& at : old.sites) out.put(at);
    out.put(12.5f);                            // burst: aqui terminava o bloco
    SaveReader in(out.bytes.data(), out.bytes.size());
    const std::optional<Progress> read_back = read(in);
    REQUIRE(read_back.has_value());
    CHECK_EQ(read_back->burst, 12.5f);
    CHECK_EQ(read_back->thaw, 0.0f);
    CHECK(read_back->river.empty());
    CHECK_EQ(read_back->object_life, 1.0f);    // bloco curto: a sonda vem inteira
    restore(*read_back);
    CHECK(story());
    CHECK_EQ(progress().mission, 6);
    CHECK_EQ(progress().step, 1);
    CHECK(has(kAct3Ready));
    // E quem tinha parado no fim do Ato II ganha a missao nova.
    old.mode = Mode::Free;
    old.mission = kThawMission;
    old.step = 0;
    restore(old);
    CHECK(story());
    CHECK_EQ(progress().mission, kThawMission);
}

// ============================================================================ lugares e rio

TEST(ato3, sonda_no_gelo_ninho_e_vulcao_alcancaveis) {
    for (const unsigned seed : {42u, 7u, 1337u, 100u, 137u}) {
        begin(seed);
        const WalkField walk = walk_from(*g_world, g_base_x, g_base_y + 34);
        const SitePos lake = site(Site::FrozenLake), rim = site(Site::Volcano);
        CASE("semente " << seed);
        CHECK(g_world->get_ground(lake.x, lake.z) == Block::Ice);
        for (const Site s : {Site::FrozenLake, Site::Nest, Site::Volcano}) {
            CASE("semente " << seed << " " << site_name(s));
            CHECK(walk.at(site(s).x, site(s).z) != WalkField::kFar);
        }
        float cx = 0.0f, cz = 0.0f;
        CHECK(crater_center(cx, cz));
        std::printf("      semente %u: lago %d colunas de gelo, sonda a %d passos; ninho a %d; vulcao a %d, borda a %.0f m do centro, lava %.1f m abaixo\n", seed,
                    count_ground(lake, 100, Block::Ice), (int)walk.at(lake.x, lake.z), (int)walk.at(site(Site::Nest).x, site(Site::Nest).z), (int)walk.at(rim.x, rim.z),
                    std::hypot(cx - rim.x, cz - rim.z), 0.25f * (float)(g_world->height_at(rim.x, rim.z) - g_world->height_at((int)cx, (int)cz)));
    }
}

TEST(ato3, rio_nasce_desce_e_nao_isola_ninguem) {
    for (const unsigned seed : {42u, 7u, 1337u, 100u, 137u}) {
        CASE("semente " << seed);
        begin_act_three(seed, 1);
        const auto begun = std::chrono::steady_clock::now();
        start_thaw();
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begun).count();
        const std::vector<RiverNode> river = progress().river;
        REQUIRE(river.size() > 60);
        for (size_t i = 1; i < river.size(); ++i) CHECK_LE((int)river[i].level, (int)river[i - 1].level);
        while (progress().thaw < kThawSeconds + 1.0f) update_thaw(kDt);
        std::printf("      semente %u: rio de %d m, desce %.1f m, tracado em %.0f ms, gelo que sobrou %d\n", seed, (int)river.size(),
                    0.25f * (float)(river.front().level - river.back().level), ms, count_ground(site(Site::FrozenLake), 100, Block::Ice));
        // Agua no leito inteiro; dos dois lados a praia no nivel dela e, atras, o barranco.
        int wet = 0, low_banks = 0;
        // Do meio do rio para fora, ate' a agua acabar: o leito tem de 2,5 a 8,5 m de cada lado, e distancia fixa nao serve.
        const auto leaks = [&](const RiverNode& n, float dx, float dz) {
            constexpr float kLevee = 3.5f, kFarthest = 14.0f;
            int water = n.level;
            float edge = 0.0f;
            for (float d = 0.0f; d <= kFarthest; d += 0.5f) {
                const int x = n.x + (int)std::lround(d * dx), z = n.z + (int)std::lround(d * dz), height = g_world->height_at(x, z);
                if (on_lake((float)x, (float)z)) return false;
                if (g_world->get_ground(x, z) == Block::Water) {
                    water = height;
                    edge = d;
                } else if (height != water) {
                    return height < water;          // desce antes do barranco: a agua vazaria por ali
                } else if (d - edge > kLevee) {
                    return true;                    // praia sem barranco atras
                }
            }
            return true;
        };
        for (size_t i = 0; i < river.size(); ++i) {
            const RiverNode &n = river[i], &behind = river[i - std::min<size_t>(i, 4)], &ahead = river[std::min(i + 4, river.size() - 1)];
            wet += g_world->get_ground(n.x, n.z) == Block::Water;
            const float along_x = (float)(ahead.x - behind.x), along_z = (float)(ahead.z - behind.z), length = std::hypot(along_x, along_z);
            for (const float side : {-1.0f / length, 1.0f / length}) low_banks += leaks(n, side * along_z, -side * along_x);
        }
        CHECK_GE(wet, (int)river.size() * 95 / 100);
        std::printf("        margem baixa em %d de %d travessias\n", low_banks, 2 * (int)river.size());
        CHECK_LE(low_banks, (int)river.size() * 2 / 25);
        CHECK_LE(count_ground(site(Site::FrozenLake), 30, Block::Ice), 0);
        const WalkField walk = walk_from(*g_world, g_base_x, g_base_y + 34);
        for (const Site s : {Site::Nest, Site::Volcano, Site::Vesper, Site::Peak, Site::Ruins, Site::Lighthouse1, Site::Lighthouse2, Site::Lighthouse3, Site::Seeder, Site::Aurora}) {
            CASE("semente " << seed << " " << site_name(s));
            CHECK(walk.at(site(s).x, site(s).z) != WalkField::kFar);
        }
    }
}

// Cavar na margem ou no leito nao pode despejar o rio em cima da regiao.
TEST(ato3, rio_nao_transborda_com_margem_e_leito_cavados) {
    int dug = 0;
    const auto water_after_thaw = [&](bool digging) {
        begin_act_three(42, 1);
        start_thaw();
        stand(site(Site::Panel), 0, 4);
        Robot robot;
        const auto run_to = [&](float until) {
            while (progress().thaw < until) {
                robot.frame();
                update_water_flow(*g_world, kDt);
            }
        };
        run_to(40.0f);
        const std::vector<RiverNode> river = progress().river;
        for (size_t i = 10; digging && i + 10 < river.size(); i += 12) {
            const RiverNode& n = river[i];
            int side = 1;
            while (side < 12 && g_world->get_ground(n.x + side, n.z) == Block::Water) ++side;
            dig(n.x + side, n.z, n.level - 2);         // a margem, abaixo da agua
            dig(n.x, n.z, n.level - 6);                // o fundo do leito
            dug += 2;
        }
        run_to(kThawSeconds + 1.0f);
        for (int i = 0; i < 60 * 120; ++i) update_water_flow(*g_world, kDt);
        return (int)std::count(g_world->ground.begin(), g_world->ground.end(), Block::Water);
    };
    const int calm = water_after_thaw(false), dug_in = water_after_thaw(true);
    std::printf("      %d buracos: %d colunas de agua sem cavar, %d cavando\n", dug, calm, dug_in);
    CHECK_GE(dug, 10);
    CHECK(dug_in > calm);                      // a agua entrou mesmo nos buracos
    CHECK_LE(dug_in, calm + 3 * dug);
}

TEST(ato3, rio_volta_igual_do_save) {
    begin_act_three(42, 1);
    start_thaw();
    stand(site(Site::Panel), 0, 4);
    Robot robot;
    while (progress().thaw < 40.0f) robot.frame();         // no meio: metade do lago e do rio
    const int front = river_front();
    CHECK(front > 20 && front < (int)progress().river.size() - 10);
    reopen("rio");
    CHECK_EQ(river_front(), front);
    while (progress().thaw < kThawSeconds + 1.0f) robot.frame();
    const std::vector<Block> ground = g_world->ground;
    const std::vector<int16_t> heights = g_world->heightmap;
    reopen("rio");
    for (int i = 0; i < 120; ++i) robot.frame();
    int changed = 0;
    for (const RiverNode& n : progress().river) changed += g_world->get_ground(n.x, n.z) != ground[(size_t)n.z * g_world->w + n.x] || g_world->height_at(n.x, n.z) != heights[(size_t)n.z * g_world->w + n.x];
    CHECK_EQ(changed, 0);
}

// O tracado sai aos poucos enquanto a sonda fura: o mesmo rio de quem o procura de uma vez, e nenhum quadro trava. O
// tempo de cada quadro e' o menor de tres rodadas, para a carga da maquina nao entrar na conta.
TEST(ato3, rio_tracado_aos_poucos_igual_e_sem_travar) {
    const auto timed = [](const auto& work) {
        const auto begun = std::chrono::steady_clock::now();
        work();
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begun).count();
    };
    constexpr std::pair<unsigned, int> kLengths[] = {{42u, 221}, {7u, 182}, {1337u, 233}, {100u, 118}, {137u, 177}};      // da busca antiga, de uma vez so'
    for (const auto& [seed, length] : kLengths) {
        CASE("semente " << seed);
        std::vector<double> frames;                         // 40 s de sonda, o gelo cedendo e os primeiros 15 s de rio
        std::vector<RiverNode> slow;
        const int runs = seed == 42u ? 3 : 1;               // o tempo so' se mede numa; nas outras, que o rio e' o mesmo
        for (int run = 0; run < runs; ++run) {
            begin_act_three(seed, 1, kThawMission, step_of(kThawMission, StepKind::Protect));
            size_t at = 0;
            const auto note = [&](const auto& work) {
                const double ms = timed(work);
                if (run == 0) frames.push_back(ms);
                else frames[at] = std::min(frames[at], ms);
                ++at;
            };
            for (int i = 0; i < 60 * 40; ++i) note([] { update_thaw(kDt); });
            note([] { start_thaw(); });
            for (int i = 0; i < 60 * 15; ++i) note([] { update_thaw(kDt); });
            slow = progress().river;
        }
        begin_act_three(seed, 1, kThawMission, step_of(kThawMission, StepKind::Protect));
        std::vector<RiverNode> whole;
        const double once = timed([&] { whole = trace_river(site(Site::FrozenLake)); });
        const auto worst = std::max_element(frames.begin(), frames.end());
        std::printf("      semente %u: de uma vez %.0f ms; aos poucos, pior quadro %.1f ms (o %d de %d); primeiro %.1f ms, gelo cedendo %.1f ms\n", seed, once, *worst,
                    (int)(worst - frames.begin()), (int)frames.size(), frames[0], frames[60 * 40]);
        if (runs > 1) CHECK_LE(*worst, 0.06 * once);                     // o pior e' repartir o vale, logo depois que o gelo cede
        CHECK_EQ((int)whole.size(), length);
        REQUIRE(slow.size() == whole.size());
        int different = 0;
        for (size_t i = 0; i < whole.size(); ++i) different += slow[i].x != whole[i].x || slow[i].z != whole[i].z || slow[i].level != whole[i].level;
        CHECK_EQ(different, 0);
    }
}

// Parado longe dela, o jogador deixa uma marca so' no rastro: ainda assim ela vem.
TEST(ato3, helena_vem_ate_quem_esta_parado) {
    begin_act_three(42, 1);
    g_progress.flags &= ~(uint32_t)kHelenaHome;
    stand(site(Site::Panel), 0, 6);
    Robot robot;
    for (int i = 0; i < 60; ++i) robot.frame();
    REQUIRE(helena_visible());
    stand(site(Site::Panel), 0, 34);
    const auto away = [] { return std::hypot(helena_position().x - g_player.pos.x, helena_position().z - g_player.pos.y); };
    robot.frame();
    CHECK_GE(away(), 20.0f);
    for (int i = 0; i < 60 * 8; ++i) robot.frame();
    CHECK_LE(away(), 3.5f);
}

// ============================================================================ sonda, degelo, ninho, calor

TEST(ato3, sonda_quebrada_reinicia_so_a_etapa) {
    begin_act_three(42, 1, kThawMission, step_of(kThawMission, StepKind::Protect));
    stand(site(Site::FrozenLake), 9, 0);
    Robot robot;
    // Ninguem defende: elas chegam, batem e quebram.
    float lowest = 1.0f, last = 0.0f;
    bool restarted = false;
    for (int i = 0; i < 60 * 70 && !restarted; ++i) {
        g_player.hp = 100;
        last = progress().timer;
        robot.frame();
        lowest = std::min(lowest, g_run.object_life);
        restarted = progress().timer < last - 1.0f;
    }
    std::printf("      sozinha, a sonda cai aos %.0f s\n", last);
    CHECK(restarted);
    CHECK_LE(lowest, 0.1f);
    CHECK(last > 15.0f);                       // da' tempo de reagir
    CHECK_EQ(progress().mission, kThawMission);
    CHECK_EQ(progress().step, step_of(kThawMission, StepKind::Protect));
    CHECK_EQ(g_run.object_life, 1.0f);
    CHECK(!has(kLakeThawed));
}

TEST(ato3, quem_esta_no_gelo_que_abre_sai_nadando) {
    begin_act_three(42, 1, kThawMission, step_of(kThawMission, StepKind::Escape));
    start_thaw();
    const SitePos at = site(Site::FrozenLake);
    stand(at);
    Robot robot;
    for (int i = 0; i < 60 * 20; ++i) robot.frame();       // parado ate' a agua chegar
    CHECK(!lake_solid(g_player.pos.x, g_player.pos.y));
    CHECK_EQ(progress().step, step_of(kThawMission, StepKind::Escape));
    // Para a base, em linha reta, nadando e subindo a margem.
    for (int i = 0; i < 60 * 40 && on_lake(g_player.pos.x, g_player.pos.y); ++i) {
        robot.look_toward((float)g_base_x, (float)g_base_y);
        simulate_key(KEY_W, true);
        simulate_key(KEY_SPACE, i % 60 < 30);
        robot.frame();
    }
    robot.release();
    CHECK(!on_lake(g_player.pos.x, g_player.pos.y));
    CHECK_EQ(robot.deaths, 0);
}

TEST(ato3, ninho_fica_destruido_e_a_fauna_diminui) {
    begin_act_three(42, 1, kNestMission, 0);
    stand(site(Site::Nest), 30, 0);
    Robot robot;
    robot.frame();
    CHECK_EQ((int)g_creature_nests.size(), kNests);
    CHECK_EQ(wild_share(), 1.0f);
    plant_charge();
    g_progress.step = step_of(kNestMission, StepKind::Escape);
    for (int i = 0; i < 60 * 13; ++i) robot.frame();
    CHECK(has(kNestsBlown));
    CHECK(g_creature_nests.empty());
    CHECK_EQ(progress().step, step_of(kNestMission, StepKind::Defend));
    CHECK(g_player.hp > 60);                   // longe da carga nao se machuca
    reopen("ninho");
    for (int i = 0; i < 30; ++i) robot.frame();
    CHECK(g_creature_nests.empty());
    for (int i = 0; i < kNests; ++i) CHECK(nest_down(i));
    CHECK(wild_share() < 0.5f);
    // Em jogo livre, de noite, a regiao fica mais vazia que antes, sem ficar deserta.
    const size_t after = free_night_peak(robot);
    begin_act_three(42, 1, kNestMission, 0);
    const size_t before = free_night_peak(robot);
    std::printf("      fauna a' noite: %d antes dos ninhos, %d depois\n", (int)before, (int)after);
    CHECK(after > 0);
    CHECK(after < before);
    CHECK_LE((int)after, 5);                   // o teto e' 3; o Alfa ainda chama os seus
}

// Os ninhos estao ali desde o comeco: derrubados antes da hora, a missao 10 ainda se cumpre.
TEST(ato3, ninho_derrubado_cedo_nao_trava_a_missao_10) {
    begin_act_three(42, 1, kThawMission - 2, 0);
    stand(site(Site::Nest), 30, 0);
    Robot robot;
    robot.frame();
    CHECK_EQ((int)g_creature_nests.size(), kNests);
    const SitePos at = site(Site::Nest);
    creatures_explosion((float)at.x, terrain_surface_y(*g_world, (float)at.x, (float)at.z) + 0.6f, (float)at.z, 13.0f, 5000);
    for (int i = 0; i < 2; ++i) robot.frame();
    for (int i = 0; i < kNests; ++i) CHECK(nest_down(i));
    jump_to(kNestMission, 0);
    robot.play_until(kNestMission + 1, 0, 900.0f);
    CHECK(has(kNestsBlown));
    CHECK_EQ(progress().mission, kNestMission + 1);
}

TEST(ato3, sonda_abandonada_nao_chama_onda_nem_apanha) {
    begin_act_three(42, 1, kThawMission, step_of(kThawMission, StepKind::Protect));
    stand(site(Site::FrozenLake), 9, 0);
    Robot robot;
    const auto attackers = [] { return std::count_if(g_creatures.begin(), g_creatures.end(), [](const Creature& c) { return c.mission; }); };
    for (int i = 0; i < 60 * 30 && attackers() == 0; ++i) { g_player.hp = 100; robot.frame(); }
    REQUIRE(attackers() > 0);
    // Com elas ja' em cena, o jogador larga o posto.
    const float life = g_run.object_life, timer = progress().timer;
    const auto away = [&](float seconds) {
        for (int i = 0; i < (int)(60.0f * seconds); ++i) {
            if (i % 60 == 0) stand(site(Site::FrozenLake), 110, 0);
            g_player.hp = 100;
            g_player_oxygen = 100.0f;
            robot.frame();
        }
    };
    away(40.0f);
    CHECK_EQ(g_run.object_life, life);
    CHECK_LE(std::fabs(progress().timer - timer), 0.1f);
    g_creatures.clear();
    away(20.0f);
    CHECK_EQ((int)attackers(), 0);
}

TEST(ato3, carregar_nao_conserta_a_sonda) {
    begin_act_three(42, 1, kThawMission, step_of(kThawMission, StepKind::Protect));
    g_run.object_life = 0.4f;
    g_progress.timer = 20.0f;
    reopen("sonda");
    CHECK_EQ(g_progress.timer, 20.0f);
    CHECK_EQ(g_run.object_life, 0.4f);
}

TEST(ato3, pedra_do_vulcao_tem_frase_propria) {
    begin_act_three(42, 1, kFireMission, step_of(kFireMission, StepKind::Escape));
    take_core();
    g_run.saves = false;
    stand(site(Site::Volcano), 2, 2);
    for (int i = 0; i < 60 * 90 && g_state == GameState::Playing; ++i) {
        g_player.hp = 1;
        g_player_oxygen = 100.0f;
        g_run.heat = 0.0f;
        g_creatures.clear();
        game_clock_advance();
        update_game(kDt);
    }
    REQUIRE(g_state == GameState::Dead);
    CHECK_EQ(death_text(0), std::string("Uma pedra do vulcão te atingiu."));
}

// A espuma boia: fica na agua, nao no fundo do leito.
TEST(ato3, espuma_do_rio_fica_na_superficie_da_agua) {
    begin_act_three(42, 1);
    start_thaw();
    while (progress().thaw < kThawSeconds + 1.0f) update_thaw(kDt);
    int wet = 0, afloat = 0;
    for (const RiverNode& n : progress().river) {
        float water = 0.0f;
        if (on_lake((float)n.x, (float)n.z) || !terrain_water_level(*g_world, (float)n.x, (float)n.z, water)) continue;
        ++wet;
        afloat += river_foam_y(n) >= water - 0.3f && river_foam_y(n) <= water + 0.4f;
    }
    std::printf("      espuma na tona em %d de %d trechos\n", afloat, wet);
    REQUIRE(wet > 40);
    CHECK_GE(afloat, wet * 95 / 100);
}

TEST(ato3, perto_da_carga_a_explosao_mata) {
    begin_act_three(42, 1, kNestMission, 2);
    stand(site(Site::Nest), 2, 0);
    g_run.saves = false;
    plant_charge();
    for (int i = 0; i < 60 * 13 && g_state == GameState::Playing; ++i) { game_clock_advance(); update_game(kDt); }
    CHECK_EQ(g_state, GameState::Dead);
    CHECK_EQ(death_text(0), std::string("Você ficou perto demais da explosão."));
}

// Esc e Salvar a um segundo da explosao, colado na carga: o save nao pode virar morte certa.
TEST(ato3, save_com_o_pavio_no_fim_da_tempo_de_correr) {
    begin_act_three(42, 1, kNestMission, step_of(kNestMission, StepKind::Escape));
    stand(site(Site::Nest), 2, 0);
    g_player.hp = 100;
    g_progress.fuse = kFuseSeconds - 1.0f;
    reopen("pavio");
    CHECK_EQ(progress().fuse, 0.01f);
    Robot robot;
    while (!has(kNestsBlown) && robot.played < kFuseSeconds + 2.0f) robot.play_one_frame();
    CHECK(has(kNestsBlown));
    CHECK_EQ(robot.deaths, 0);
    CHECK_EQ(g_state, GameState::Playing);
}

TEST(ato3, calor_sobe_na_borda_esfria_longe_e_o_traje_termico_segura) {
    begin_act_three(42, 1, kFireMission, 1);
    const SitePos rim = site(Site::Volcano);
    Robot robot;
    const auto seconds_to_fill = [&] {
        g_run.heat = 0.0f;
        float t = 0.0f;
        for (; t < 260.0f && g_run.heat < 1.0f; t += kDt) {
            stand(rim, 1, 1);
            g_player.hp = 100;
            g_player_oxygen = 100.0f;
            robot.frame();
        }
        return t;
    };
    const float bare = seconds_to_fill();
    CHECK(bare > 45.0f && bare < 70.0f);
    CHECK_GE(g_player.hp, 95);
    for (int i = 0; i < 60 * 10; ++i) { stand(rim, 1, 1); g_player_oxygen = 100.0f; robot.frame(); }
    CHECK_LE(g_player.hp, 75);
    CHECK_GE(g_player.hp, 30);           // fere, mas da' tempo de sair
    stand(site(Site::Panel), 0, 4);
    for (int i = 0; i < 60 * 18; ++i) robot.frame();
    CHECK_LE(g_run.heat, 0.02f);
    CHECK_EQ(lava_shield(), 1.0f);
    g_progress.flags |= kThermalSuit;
    CHECK_GE(seconds_to_fill(), 3.0f * bare);
    CHECK(lava_shield() < 0.5f);
}

// Rota de fuga justa: a pe', saindo do lado do nucleo logo depois de tira-lo. De rover, em test_rover.cpp.
TEST(ato3, fuga_da_erupcao_a_pe) {
    for (const unsigned seed : {42u, 7u, 1337u}) {
        CASE("semente " << seed);
        begin_act_three(seed, 1, kFireMission, step_of(kFireMission, StepKind::Escape));
        take_core();
        stand(site(Site::Volcano), 2, 2);
        g_player.hp = 100;
        g_run.heat = 0.3f;
        Robot robot;
        int least = 100;
        float hottest = 0.0f;
        while (progress().mission == kFireMission && robot.played < 240.0f) {
            robot.play_one_frame();
            least = std::min(least, g_player.hp);
            hottest = std::max(hottest, g_run.heat);
        }
        std::printf("      semente %u: %.0f s ate' ficar a salvo, menor vida %d, calor maximo %.2f\n", seed, robot.played, least, hottest);
        CHECK(has(kThermalSuit));
        CHECK_EQ(robot.deaths, 0);
        CHECK_GE(least, 40);
    }
}
