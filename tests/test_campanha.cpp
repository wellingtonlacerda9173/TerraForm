// A campanha jogada de verdade: um robo anda, segura E, constroi e atira pelos mesmos caminhos do
// jogador, com o quadro inteiro do jogo (update_game) e o relogio do teste.

#include "robo_campanha.h"

extern float g_player_food, g_base_food;

// ============================================================================ tabela

TEST(campanha, a_tabela_esta_completa_e_sem_numero_alto_de_coleta) {
    CHECK_EQ((int)missions().size(), 14);
    for (size_t m = 0; m < missions().size(); ++m) {
        const Mission& mission = missions()[m];
        CASE("missao " << m + 1 << " " << mission.title);
        CHECK(mission.ready);
        CHECK_EQ(mission.needs[0] == '\0', mission.ready);   // quem nao esta' pronta diz do que precisa
        CHECK(!mission.steps.empty());
        CHECK(!mission.rewards.empty() && mission.rewards.size() <= 2u);
        for (const Step& step : mission.steps) {
            CHECK_LE((int)std::string(step.text).size(), 90);
            if (step.kind == StepKind::Collect) CHECK_LE(step.count, 12);
            if (step.kind == StepKind::Interact) CHECK(step.site != Site::None && step.action[0] != '\0' && step.seconds > 0.0f);
            if (step.kind == StepKind::Scene) CHECK(!step.lines.empty());
            if (step.kind == StepKind::Choose) CHECK(step.options[0].label[0] && step.options[1].label[0]);
            for (const Line& line : step.lines) CHECK_LE((int)std::string(line.text).size(), 130);
        }
    }
}

// ============================================================================ locais

TEST(campanha, locais_das_14_missoes_em_20_sementes) {
    std::vector<unsigned> seeds = {42, 7, 1337};
    for (unsigned seed = 100; seeds.size() < 20; seed += 37) seeds.push_back(seed);
    for (const unsigned seed : seeds) {
        start_world_from_copy(planet(seed));
        const World& world = *g_world;
        const Sites sites = compute_sites(world, g_base_x, g_base_y);
        const WalkField walk = walk_from(world, g_base_x, g_base_y + 34);
        for (int i = 1; i < kSiteCount; ++i) {
            const SitePos at = sites[(size_t)i];
            CASE("semente " << seed << " " << site_name((Site)i) << " (" << i << ") em " << at.x << "," << at.z);
            REQUIRE(at.valid());
            CHECK(walk.at(at.x, at.z) != WalkField::kFar);
            int low = 9999, high = -9999;
            bool lava = false;
            for (int dz = -6; dz <= 6; ++dz)
                for (int dx = -6; dx <= 6; ++dx) {
                    lava = lava || world.get_ground(at.x + dx, at.z + dz) == Block::Lava;
                    if (std::abs(dx) > 1 || std::abs(dz) > 1) continue;
                    low = std::min(low, (int)world.height_at(at.x + dx, at.z + dz));
                    high = std::max(high, (int)world.height_at(at.x + dx, at.z + dz));
                }
            CHECK(!lava);
            CHECK_LE(high - low, 8);
            for (int j = 1; j < i; ++j) CHECK_GE(std::hypot((float)(at.x - sites[(size_t)j].x), (float)(at.z - sites[(size_t)j].z)), 3.0f);
        }
        CASE("semente " << seed);
        const auto from_base = [&](Site s) { return std::hypot((float)(sites[(size_t)s].x - g_base_x), (float)(sites[(size_t)s].z - g_base_y)); };
        CHECK(from_base(Site::Lander) >= 100.0f && from_base(Site::Lander) <= 200.0f);
        CHECK_GE(from_base(Site::Lighthouse1), 250.0f);
        // Mesmo mundo, mesmos lugares.
        if (seed != 42) continue;
        const Sites again = compute_sites(world, g_base_x, g_base_y);
        for (int i = 1; i < kSiteCount; ++i) CHECK(again[(size_t)i].x == sites[(size_t)i].x && again[(size_t)i].z == sites[(size_t)i].z);
    }
}

// ============================================================================ Ato I jogado

namespace {
void play_act_one(unsigned seed, int level) {
    if (const char* only = std::getenv("CAMPANHA_NIVEL"); only && std::atoi(only) != level) return;
    CASE("semente " << seed << " dificuldade " << level);
    g_settings.difficulty = level;
    begin(seed);
    CHECK(!base_powered());
    Robot robot;
    robot.choice = level % 2;
    const float day_before = g_day_time;
    float ends[4] = {};
    for (int mission = 0; mission < 4; ++mission) {
        robot.play_until(mission + 1, 0);
        ends[mission] = robot.played;
    }
    std::printf("      semente %u nivel %d: Impacto %.0f s, Folego %.0f s, Caixa-preta %.0f s, Noite %.0f s; mortes %d, menor O2 %.0f\n",
                seed, level, ends[0], ends[1] - ends[0], ends[2] - ends[1], ends[3] - ends[2], robot.deaths, robot.lowest_oxygen);
    CHECK(story());                            // o Ato II vem em seguida
    CHECK_EQ(progress().mission, 4);
    CHECK_EQ(weapon_level(), 2);
    CHECK(base_powered());
    CHECK(colony::ever_built(Block::OxygenGenerator));
    CHECK_LE(g_day_time - day_before, kDayLength * 1.2f);   // o Ato I cabe num dia de Marte
    CHECK_LE(robot.deaths, level == 2 ? 6 : 3);
}
}  // namespace

TEST(campanha, ato_1_do_comeco_ao_fim_semente_42) { for (int level = 0; level < 3; ++level) play_act_one(42, level); }
TEST(campanha, ato_1_do_comeco_ao_fim_semente_7) { for (int level = 0; level < 3; ++level) play_act_one(7, level); }
TEST(campanha, ato_1_do_comeco_ao_fim_semente_1337) { for (int level = 0; level < 3; ++level) play_act_one(1337, level); }

// ============================================================================ salvar, morrer, perder

TEST(campanha, cada_etapa_pronta_sobrevive_a_salvar_e_carregar) {
    begin(42);
    for (int mission = 0; mission < 8; ++mission) {
        for (int step = 0; step < (int)missions()[(size_t)mission].steps.size(); ++step) {
            CASE("missao " << mission + 1 << " etapa " << step + 1);
            g_inventory.fill(0);
            jump_to(mission, step);
            const int landed = progress().step;
            for (int i = 0; i < 20; ++i) Robot().frame();
            if (!current_step() || progress().step != landed) continue;
            const Progress before = progress();
            reopen("etapa");
            CHECK_EQ(progress().mission, before.mission);
            CHECK_EQ(progress().step, before.step);
            CHECK_EQ(progress().count, before.count);
            CHECK_EQ(progress().wave, before.wave);
            CHECK_EQ(progress().used, before.used);
            CHECK_EQ(progress().flags, before.flags);
            CHECK_EQ(site(Site::Aurora).x, before.sites[(size_t)Site::Aurora].x);
            const Step& now = *current_step();
            if (now.kind != StepKind::Scene && now.kind != StepKind::Choose) CHECK_EQ(ui::objetivo_atual().texto.empty(), false);
            for (int i = 0; i < 20; ++i) Robot().frame();
            CHECK_EQ(progress().step, before.step);
        }
    }
}

TEST(campanha, onda_pela_metade_continua_depois_de_carregar) {
    begin(42);
    jump_to(3, 2);
    Robot robot;
    while (g_creatures.empty()) robot.frame();
    const int total = wave_size(*current_step(), 0);
    REQUIRE((int)g_creatures.size() == total);
    on_creature_killed(g_creatures.back());
    g_creatures.pop_back();
    reopen("onda");
    CHECK_EQ(kills_in_wave(), 1);
    for (int i = 0; i < 600 && (int)g_creatures.size() < total - 1; ++i) robot.frame();
    CHECK_EQ((int)g_creatures.size(), total - 1);      // voltam so' as que faltam
    CHECK_EQ(progress().wave, 0);
}

TEST(campanha, primeira_noite_vencida_so_com_tiro_carregado) {
    for (int level = 0; level < 3; ++level) {
        CASE("dificuldade " << level);
        g_settings.difficulty = level;
        begin(42);
        jump_to(3, 2);
        Robot robot;
        robot.charges = true;
        robot.play_until(3, 3);
        if (std::getenv("CAMPANHA_DIARIO")) std::printf("      nivel %d: %.0f s, mortes %d\n", level, robot.played, robot.deaths);
        CHECK_LE(robot.deaths, level == 2 ? 4 : 2);
    }
}

TEST(campanha, o_que_foi_feito_antes_da_hora_conta) {
    begin(42);
    // Construiu o extrator e o gerador antes de a missao pedir.
    on_module_built(Block::WaterExtractor);
    on_module_built(Block::OxygenGenerator);
    jump_to(1, 0);
    CHECK(current_step()->kind == StepKind::Interact);
    // Pegou a pistola antes de desligar o alarme.
    jump_to(0, 1);
    Robot robot;
    for (int i = 0; i < 6000 && !site_used(Site::Weapon); ++i) robot.use(Site::Weapon);
    CHECK(site_used(Site::Weapon));
    CHECK_EQ(g_selected, Block::LaserPistol);
    CHECK_EQ(progress().step, 1);
    robot.release();
    robot.frame();
    for (int i = 0; i < 6000 && progress().step == 1; ++i) robot.use(Site::Lander);
    CHECK_EQ(progress().step, 3);        // pulou a pistola
}

TEST(campanha, gastar_as_pecas_nao_trava_a_obra) {
    begin(42);
    jump_to(1, 3);
    REQUIRE(current_step()->kind == StepKind::Build);
    g_inventory.fill(0);
    CHECK(crate_ready());
    CHECK_EQ(objective_site(), Site::Supplies);
    Robot robot;
    robot.play_until(1, 4, 400.0f);
    CHECK(colony::ever_built(Block::OxygenGenerator));
}

TEST(campanha, criatura_da_missao_que_some_volta) {
    begin(42);
    jump_to(0, 3);
    Robot robot;
    while (g_creatures.empty()) robot.frame();
    g_creatures.clear();                 // caiu na agua, ou ficou longe demais
    for (int i = 0; i < 600 && g_creatures.empty(); ++i) robot.frame();
    CHECK_EQ((int)g_creatures.size(), 1);
    CHECK_EQ(progress().step, 3);
}

// No centro da base, ou voando alto, o leque de sempre nao acha chao: a onda nasce no anel de fora.
TEST(campanha, onda_nasce_com_o_jogador_no_centro_da_base_ou_no_alto) {
    for (const bool flying : {false, true}) {
        CASE((flying ? "voando alto" : "no centro da base"));
        begin(42);
        jump_to(3, 2);
        REQUIRE(current_step()->kind == StepKind::Defend);
        const Vec2 at = flying ? Vec2{(float)g_base_x + 70.0f, (float)g_base_y} : Vec2{(float)g_base_x, (float)g_base_y};
        Robot robot;
        for (int i = 0; i < 60 * 25 && g_creatures.empty(); ++i) {
            g_player.pos = at;
            if (flying) g_player.pos_y = terrain_surface_y(*g_world, at.x, at.y) + 60.0f;
            g_player.vel = {};
            g_player.hp = 100;
            robot.frame();
        }
        REQUIRE(!g_creatures.empty());
        for (const Creature& c : g_creatures) {
            CHECK(c.mission);
            CHECK_GE(std::hypot(c.x - (float)g_base_x, c.z - (float)g_base_y), 40.0f);
            CHECK_LE(std::hypot(c.x - g_player.pos.x, c.z - g_player.pos.y), 150.0f);
        }
    }
}

TEST(campanha, criatura_da_missao_presa_e_trocada_por_outra) {
    begin(42);
    jump_to(0, 3);
    Robot robot;
    while (g_creatures.empty()) robot.frame();
    const Vec2 stand = g_player.pos;
    const uint32_t trapped = g_creatures.front().id;
    const int cx = world_to_tile(g_creatures.front().x), cz = world_to_tile(g_creatures.front().z);
    for (int dz = -9; dz <= 9; ++dz)
        for (int dx = -9; dx <= 9; ++dx)
            if (std::max(std::abs(dx), std::abs(dz)) > 5) g_world->set_height(cx + dx, cz + dz, (int16_t)(g_world->height_at(cx + dx, cz + dz) + 80));
    auto other_came = [&] { return std::any_of(g_creatures.begin(), g_creatures.end(), [&](const Creature& c) { return c.mission && c.id != trapped; }); };
    for (int i = 0; i < 60 * 75 && !other_came(); ++i) {
        g_player.pos = stand;
        g_player.hp = 100;
        robot.frame();
    }
    CHECK(other_came());
    CHECK(std::none_of(g_creatures.begin(), g_creatures.end(), [&](const Creature& c) { return c.id == trapped; }));
    CHECK_EQ(progress().step, 3);
    CHECK_EQ(kills_in_wave(), 0);
}

// O Guardiao aparece em qualquer planeta, mesmo que nada em volta da Sementeira sirva.
TEST(campanha, guardiao_sempre_tem_lugar) {
    int boss_step = -1;
    for (int i = 0; i < (int)missions()[12].steps.size(); ++i)
        if (missions()[12].steps[(size_t)i].kind == StepKind::Boss) boss_step = i;
    REQUIRE(boss_step >= 0);
    auto try_seed = [&](unsigned seed, int rough) {
        // Funil ingreme: em volta de qualquer ponto dele ha' parede, o corpo nao cabe.
        CASE("semente " << seed << ", funil de " << rough << " m");
        begin(seed);
        jump_to(12, boss_step);
        const SitePos door = site(Site::Seeder);
        REQUIRE(door.valid());
        const int floor = g_world->height_at(door.x, door.z);
        for (int dz = -rough; dz <= rough; ++dz)
            for (int dx = -rough; dx <= rough; ++dx)
                if (rough > 0 && dx * dx + dz * dz <= rough * rough && g_world->in_bounds(door.x + dx, door.z + dz))
                    g_world->set_height(door.x + dx, door.z + dz, (int16_t)(floor + std::lround(14.0f * std::hypot((float)dx, (float)dz))));
        teleport_player_to(door.x + 18, door.z);
        Robot robot;
        for (int i = 0; i < 60 * 3 && boss_state().stage == BossStage::None; ++i) {
            g_player.hp = 100;
            robot.frame();
        }
        const BossStatus boss = boss_state();
        CHECK(boss.stage != BossStage::None);
        std::printf("      semente %u, funil %d: a %.0f m da Sementeira\n", seed, rough, std::hypot(boss.x - door.x, boss.z - door.z));
    };
    for (const unsigned seed : {42u, 7u, 1337u, 100u, 137u, 174u}) try_seed(seed, 0);
    try_seed(42, 52);
    try_seed(42, 110);
}

// Acabado o prazo de proteger, quem sobrou vai embora em vez de segurar o ponto de controle.
TEST(campanha, fim_da_etapa_de_luta_solta_as_criaturas) {
    begin(42);
    jump_to(8, 1);
    REQUIRE(current_step()->kind == StepKind::Protect);
    const SitePos lake = site(Site::FrozenLake);
    teleport_player_to(lake.x, lake.z);
    Robot robot;
    robot.frame();
    spawn_mission_creature(EnemyType::Brute)->hunting = true;
    for (int i = 0; i < 30; ++i) robot.frame();
    REQUIRE(std::any_of(g_creatures.begin(), g_creatures.end(), [](const Creature& c) { return c.mission && c.state == Creature::State::Chasing; }));
    g_progress.timer = current_step()->seconds;
    robot.frame();
    REQUIRE(progress().step == 2);
    robot.frame();
    CHECK(!g_creatures.empty());
    for (int i = 0; i < 60 * 5; ++i) {
        g_player.hp = 100;
        robot.frame();
        for (const Creature& c : g_creatures) CHECK(!c.mission && c.state != Creature::State::Chasing);
    }
}

TEST(campanha, clima_nao_passa_de_uma_partida_para_outra) {
    auto storm = [] {
        weather_request(Weather::DustStorm, 600.0f);
        for (int i = 0; i < 45 * 30; ++i) weather_update(1.0f / 30.0f);
        weather_request(Weather::Rain, 600.0f);
        for (int i = 0; i < 5 * 30; ++i) weather_update(1.0f / 30.0f);
        REQUIRE(weather_now().storm > 0.1f && weather_now().wet > 0.1f);
    };
    auto check_calm = [] {
        CHECK(weather_now().kind == Weather::Calm);
        CHECK_EQ(weather_now().storm, 0.0f);
        CHECK_EQ(weather_now().rain, 0.0f);
        CHECK_EQ(weather_now().wet, 0.0f);
    };
    begin(42);
    storm();
    reopen("clima");
    check_calm();
    storm();
    begin(42);
    check_calm();
}

// Ondas, gotas e luzes andam no ritmo do jogo quando a campanha para, freia ou acelera o dia.
TEST(campanha, animacoes_nao_seguem_o_relogio_do_dia) {
    auto shown = [] { return lighting_environment(sky_now(0.3f, 0.5f), 1000.0f); };
    begin(42);
    jump_to(0, 0);
    REQUIRE(current_step()->kind == StepKind::Scene);
    Robot robot;
    const float day = g_day_time;
    float before = shown().time, walked = 0.0f;
    for (int i = 0; i < 30; ++i) {
        robot.frame();
        walked += kDt * day_speed();
    }
    CHECK(walked < 0.1f);                           // na abertura o dia quase nao anda, e as animacoes seguem inteiras
    CHECK_NEAR(g_day_time - day, walked, 0.01f);
    CHECK_NEAR(shown().time - before, 0.5f, 0.01f);
    // Na pausa o mundo inteiro congela.
    g_state = GameState::Paused;
    before = shown().time;
    for (int i = 0; i < 30; ++i) robot.frame();
    CHECK_EQ(shown().time, before);
    g_state = GameState::Playing;
    // Salto do dia: nada se mexe na agua nem nas nuvens.
    const gfx::Environment now = shown();
    g_day_time += 5.0f * kDayLength;
    const gfx::Environment later = shown();
    CHECK_EQ(later.time, now.time);
    CHECK_EQ(later.sky.cloud_drift.x, now.sky.cloud_drift.x);
    // Horas depois o valor continua pequeno, e anda igual.
    for (int i = 0; i < 60 * 60 * 10; ++i) animation_clock_advance(1.0f);
    before = shown().time;
    CHECK(before >= 0.0f && before < gfx::kTimeLoop);
    animation_clock_advance(0.25f);
    CHECK_NEAR(shown().time - before, 0.25f, 0.001f);
}

// O dia anda tambem nas cenas, para o sol se por na do fim. Nas dos tres primeiros atos a luz fica onde estava.
TEST(campanha, cena_antes_do_ato_4_nao_muda_de_luz) {
    const auto light = [] {
        const gfx::Environment e = lighting_environment(sky_now(std::fmod(g_day_time, kDayLength) / kDayLength, 0.0f), 1000.0f);
        const auto sum = [](Vector3 c) { return c.x + c.y + c.z; };
        return e.exposure * (sum(e.sun_color) * std::max(0.0f, e.sun_dir.y) + sum(e.sky_ambient) + sum(e.ground_ambient));
    };
    int seen = 0;
    for (int mission = 0; mission < (int)missions().size() && missions()[(size_t)mission].act < 4; ++mission) {
        const std::vector<Step>& steps = missions()[(size_t)mission].steps;
        for (int step = 0; step < (int)steps.size(); ++step) {
            if (steps[(size_t)step].kind != StepKind::Scene) continue;
            CASE("missao " << mission + 1 << " etapa " << step + 1);
            ++seen;
            begin(42);
            jump_to(mission, step);
            Robot robot;
            const float day = g_day_time, before = light();
            while (in_scene() && robot.played < 90.0f) robot.frame();
            CHECK(!in_scene());
            const float minutes = (g_day_time - day) / kDayLength * 24.0f * 60.0f, after = light();
            std::printf("      cena de %.0f s: o dia andou %.0f min, a luz foi de %.4f a %.4f\n", robot.played, minutes, before, after);
            CHECK_LE(minutes, 20.0f);
            CHECK_NEAR(after / before, 1.0f, 0.05f);
        }
    }
    CHECK(seen > 0);
}

TEST(campanha, alvo_destruido_volta_na_etapa_de_proteger) {
    begin(42);
    jump_to(8, 1);
    REQUIRE(current_step()->kind == StepKind::Protect);
    const SitePos lake = site(Site::FrozenLake);
    teleport_player_to(lake.x + 10, lake.z);       // perto demais ela vira para o jogador
    Robot robot;
    robot.frame();
    g_run.object_life = 0.001f;
    Creature* attacker = spawn_mission_creature(EnemyType::Crawler);
    attacker->x = lake.x + 1.0f;
    attacker->z = (float)lake.z;
    attacker->hunting = true;
    for (int i = 0; i < 300 && g_run.object_life < 0.5f; ++i) robot.frame();
    CHECK_GE(g_run.object_life, 0.9f);
    CHECK_EQ(progress().step, 1);
}

TEST(campanha, morrer_volta_ao_ultimo_ponto) {
    begin(42);
    const auto start = std::chrono::steady_clock::now();
    CHECK(save_checkpoint());
    std::printf("      ponto de controle: %.0f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
    Robot robot;
    robot.play_until(0, 4);
    while (g_run.save_pending) robot.frame();
    const Progress saved = progress();
    for (int i = 0; i < 60; ++i) robot.frame();
    g_player.hp = 1;
    player_died(DeathCause::Creature, "Rastejador");
    CHECK_EQ(g_state, GameState::Dead);
    CHECK_EQ(death_text(40), std::string("Um Rastejador te derrubou."));
    robot.come_back();
    CHECK_EQ(g_state, GameState::Playing);
    CHECK_EQ(progress().mission, saved.mission);
    CHECK_EQ(progress().step, saved.step);
    CHECK_GE(g_player.hp, 70);
    CHECK_GE(g_player_oxygen, 59.0f);
}

TEST(campanha, morte_diz_a_causa) {
    begin(42);
    const struct { DeathCause cause; const char* text; } cases[] = {
        {DeathCause::Oxygen, "O oxigênio acabou a 312 m da base."}, {DeathCause::Thirst, "A sede venceu a 312 m da base."},
        {DeathCause::Lava, "A lava te alcançou."}, {DeathCause::Fall, "A queda foi grande demais."}, {DeathCause::Base, "A base desabou."},
        {DeathCause::Heat, "O calor do vulcão venceu o traje."}, {DeathCause::Blast, "Você ficou perto demais da explosão."}};
    for (const auto& c : cases) {
        CASE(c.text);
        g_state = GameState::Playing;
        player_died(c.cause);
        CHECK_EQ(death_text(312), std::string(c.text));
        CHECK_EQ(g_player.hp, 0);
    }
}

TEST(campanha, no_maximo_tres_minutos_entre_pontos_de_controle) {
    begin(42);
    jump_to(1, 0);
    Robot robot;
    while (g_run.save_pending) robot.frame();
    g_run.since_save = 0.0f;
    float longest = 0.0f;
    for (int i = 0; i < 60 * 400; ++i) {
        g_player_oxygen = 100.0f;
        g_player.hp = 100;
        // Um teimoso que segue o jogador sem encostar nele.
        Creature hunter = make_creature(EnemyType::Crawler, g_player.pos.x + 12.0f, g_player.pos.y);
        hunter.state = Creature::State::Chasing;
        g_creatures.assign(1, hunter);
        robot.frame();
        longest = std::max(longest, g_run.since_save);
    }
    CHECK(longest > 44.0f);                    // ele esta' a menos de 30 m: o ponto espera
    CHECK_LE(longest, 180.0f);                 // mas nao para sempre
}

// Ferido, sem ar e com a matilha em cima, nos Atos II, III e IV: o ponto sai no prazo, e quem volta dele volta inteiro.
TEST(campanha, ponto_de_controle_sai_no_prazo_mesmo_no_aperto) {
    for (const int mission : {7, kFireMission, kPlantMission}) {
        CASE("missao " << mission + 1);
        begin(42);
        jump_to(mission, 0);
        Robot robot;
        g_run.save_pending = false;
        g_run.since_save = 150.0f;
        float longest = 0.0f;
        for (int i = 0; i < 60 * 35; ++i) {
            g_player.hp = 20;
            g_player_oxygen = 5.0f;
            g_player_food = 3.0f;
            g_creatures.clear();
            for (const float side : {-2.0f, 0.0f, 2.0f}) {
                Creature hound = make_creature(EnemyType::Crawler, g_player.pos.x + 4.0f, g_player.pos.y + side);
                hound.state = Creature::State::Chasing;
                g_creatures.push_back(hound);
            }
            robot.frame();
            longest = std::max(longest, g_run.since_save);
        }
        CHECK(longest > 160.0f);                // ate' o prazo ele espera a calma
        CHECK_LE(longest, 180.0f);
        player_died(DeathCause::Creature, "Rastejador");
        robot.come_back();
        CHECK_EQ(progress().mission, mission);
        CHECK(g_creatures.empty());
        CHECK_EQ(g_player.hp, 100);
        CHECK_GE(g_player_oxygen, 59.0f);
    }
}

// A matilha que um Alfa chama nao e' da missao: sobrevivia a ele e seguia o jogador ate' a missao seguinte.
TEST(campanha, vencida_a_luta_a_matilha_foge_e_o_ponto_de_controle_sai) {
    const struct { int mission; StepKind kind; } fights[] = {
        {5, StepKind::Defend}, {7, StepKind::Boss}, {kNestMission, StepKind::Defend}, {kBeaconMission, StepKind::Defend}};
    for (const auto& fight : fights) {
        CASE("missao " << fight.mission + 1);
        begin(42);
        const auto& steps = missions()[(size_t)fight.mission].steps;
        const int step = (int)(std::find_if(steps.begin(), steps.end(), [&](const Step& s) { return s.kind == fight.kind; }) - steps.begin());
        jump_to(fight.mission, step);
        if (fight.mission >= kNestMission) {
            g_progress.flags |= kNestsBlown;        // ninho vivo solta mais delas
            g_progress.nests = 0xF;
        }
        if (fight.mission == kBeaconMission)        // os tres acesos, o da etapa por ultimo: e' ele que se defende
            for (int i = 0; i < kBeacons; ++i) g_progress.beacon[(size_t)i] = 60.0f - 10.0f * (float)i;
        const SitePos at = site(steps[(size_t)step].site);
        teleport_player_to(at.x + 12, at.z);
        for (const float side : {-3.0f, 0.0f, 3.0f}) {
            Creature hound = make_creature(EnemyType::Crawler, g_player.pos.x + 9.0f, g_player.pos.y + side);
            hound.hunting = true;
            g_creatures.push_back(hound);
        }
        const auto hunters = [] {
            return std::count_if(g_creatures.begin(), g_creatures.end(), [](const Creature& c) { return !c.mission && c.state == Creature::State::Chasing; });
        };
        Robot robot;
        for (int i = 0; i < 60; ++i) robot.frame();
        CHECK(hunters() > 0);
        g_progress.wave = (int)steps[(size_t)step].waves.size() - 1;
        g_progress.killed.fill(99);             // caiu a ultima onda
        robot.frame();
        REQUIRE(progress().step != step);
        for (int i = 0; i < 60 * 15 && g_run.save_pending; ++i) {
            g_player.hp = 100;
            robot.frame();
            CHECK_EQ(hunters(), 0);
        }
        CHECK(!g_run.save_pending);
        CHECK_LE(g_run.since_save, 15.0f);
    }
}

// ============================================================================ fome

// Abaixo de 40 de comida o corpo nao se cura: quem morria com fome voltava ferido, e ferido ficava.
TEST(campanha, quem_volta_com_fome_se_cura) {
    begin(42);
    jump_to(7, 0);
    Robot robot;
    g_player.hp = 15;
    g_player_food = 2.0f;
    REQUIRE(save_checkpoint());
    player_died(DeathCause::Creature, "Rastejador");
    robot.come_back();
    CHECK_EQ(g_player.hp, 100);
    g_player.hp = 50;
    for (int i = 0; i < 60 * 20; ++i) robot.frame();
    CHECK_GE(g_player.hp, 75);
}

// A historia nao pede estufa: a base acesa da' de comer a quem chega com fome, sem estoque nenhum.
TEST(campanha, base_da_historia_tem_reserva_de_comida) {
    for (const int mission : {4, 8, kBeaconMission}) {
        CASE("missao " << mission + 1);
        begin(42);
        jump_to(mission, 0);
        teleport_player_to(g_base_x, g_base_y);
        g_base_food = 0.0f;
        g_player_food = 5.0f;
        Robot robot;
        for (int i = 0; i < 60 * 45; ++i) robot.frame();
        CHECK_GE(g_player_food, 41.0f);
    }
}

// ============================================================================ dificuldade, saves antigos

TEST(campanha, dificuldade_muda_dano_consumo_ondas_e_prazo) {
    begin(42);
    jump_to(3, 0);
    float left[3], use[3];
    int hit[3], wave[3];
    const Step& siege = missions()[3].steps[2];
    for (int level = 0; level < 3; ++level) {
        g_settings.difficulty = level;
        left[level] = countdown();
        use[level] = oxygen_use();
        hit[level] = scaled_damage(20);
        wave[level] = wave_size(siege, 0);
    }
    CHECK(left[0] > left[1] && left[1] > left[2] && left[2] > 60.0f);
    CHECK(use[0] < use[1] && use[1] < use[2]);
    CHECK(hit[0] < hit[1] && hit[1] < hit[2]);
    CHECK(wave[0] < wave[1] && wave[1] < wave[2]);
}

TEST(campanha, prazo_do_anoitecer_vencido_nao_prende) {
    begin(42);
    g_day_time = kDayLength * 0.70f;
    jump_to(3, 0);
    Robot robot;
    const float limit = countdown() + 5.0f;
    CHECK(ui::objetivo_atual().com_tempo);
    while (robot.played < limit && progress().step == 0) robot.frame();
    CHECK_EQ(progress().step, 1);
    CHECK(!post_lit(0));
}

TEST(campanha, mundo_antigo_entra_na_missao_que_falta) {
    start_world_from_copy(planet(42));
    CHECK(!story());
    const struct { std::vector<Block> built; float terraform; bool in_story; int mission; } worlds[] = {
        {{}, 0.0f, true, 1}, {{Block::SolarPanel, Block::WaterExtractor}, 0.0f, true, 1},
        {{Block::WaterExtractor, Block::OxygenGenerator}, 5.0f, true, 2}, {{Block::WaterExtractor, Block::OxygenGenerator}, 80.0f, false, 0}};
    for (const auto& w : worlds) {
        CASE(w.built.size() << " modulos, " << w.terraform << "%");
        colony::reset();
        for (const Block b : w.built) colony::note_built(b);
        g_terraform = w.terraform;
        adopt_old_world();
        CHECK_EQ(story(), w.in_story);
        CHECK(base_powered());
        if (w.in_story) CHECK_EQ(progress().mission, w.mission);
    }
}

TEST(campanha, historia_continua_quando_a_proxima_missao_fica_pronta) {
    begin(42);
    Progress waiting = progress();
    waiting.mode = Mode::Free;
    waiting.step = 2;
    for (const int mission : {3, kBeaconMission}) {     // a 12 e' onde paravam os saves do fim do Ato III
        CASE("parado antes da missao " << mission + 1);
        waiting.mission = mission;
        restore(waiting);
        CHECK(story());
        CHECK_EQ(progress().mission, mission);
        CHECK_EQ(progress().step, 0);
    }
    // Historia terminada, ou mundo que nunca teve uma: jogo livre, e a etapa guardada nao vale nada.
    for (const int mission : {(int)missions().size(), 0}) {
        CASE("jogo livre com a missao " << mission);
        waiting.mission = mission;
        restore(waiting);
        CHECK(!story());
        CHECK_EQ(progress().mission, mission);
        CHECK(current_step() == nullptr);
    }
}

TEST(campanha, save_v12_real_entra_na_campanha) {
    const char* path = std::getenv("TERRAFORMA_TEST_SAVE");
    if (!path || !std::filesystem::exists(path)) SKIP("TERRAFORMA_TEST_SAVE nao aponta para um save");
    REQUIRE(load_game(path));
    g_state = GameState::Playing;
    const bool grown = colony::won() || g_terraform >= 25.0f;
    CHECK_EQ(story(), !grown);
    const Progress before = progress();
    for (int i = 0; i < 60 * 12; ++i) Robot().frame();
    CHECK(ui::objetivo_atual().ativo);
    reopen("v12_regravado");
    CHECK_EQ(progress().mission, before.mission);
    CHECK_EQ(story(), !grown);
    SaveSummary summary;
    REQUIRE(read_save_summary(test_data_dir() + "v12_regravado.tf3d", summary));
    CHECK_EQ(summary.mission, grown ? -1 : before.mission);
}

// ============================================================================ regras

TEST(campanha, base_apagada_nao_recarrega_nem_chama_de_volta) {
    begin(42);
    jump_to(0, 5);
    g_progress.flags &= ~(uint32_t)kBaseLit;
    CHECK(recall_refusal() != nullptr);
    CHECK_EQ(base_light(0.0f, 0.0f), 0.0f);
    apply(Effect::LightBase, Site::Panel);
    CHECK(base_light(4.0f, 30.0f) >= 0.0f);
    Robot robot;
    for (int i = 0; i < 60 * 8; ++i) robot.frame();
    CHECK_EQ(base_light(-12.0f, -40.0f), 1.0f);
}

TEST(campanha, mapa_recebe_o_objetivo) {
    begin(42);
    jump_to(2, 0);
    const auto& places = ui::locais_do_mapa();
    REQUIRE(!places.empty());
    CHECK(places.front().missao);
    CHECK_EQ(places.front().x, (int)site(Site::Aurora).x);
    leave_story();
    CHECK(std::none_of(places.begin(), places.end(), [](const ui::LocalMapa& p) { return p.missao; }));
}

TEST(campanha, motor_custa_menos_de_um_decimo_de_milissegundo) {
    begin(42);
    for (const auto& [mission, step] : {std::pair{1, 0}, std::pair{3, 0}, std::pair{3, 2}}) {
        jump_to(mission, step);
        g_run.saves = false;
        const auto start = std::chrono::steady_clock::now();
        constexpr int kFrames = 4000;
        for (int i = 0; i < kFrames; ++i) {
            update(0.0f);
            ui::objetivo_atual();
        }
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / kFrames;
        CASE("missao " << mission + 1 << " etapa " << step + 1 << ": " << ms << " ms");
        CHECK_LE(ms, 0.1);
        if (std::getenv("CAMPANHA_DIARIO")) std::printf("      motor, missao %d etapa %d: %.4f ms por quadro\n", mission + 1, step + 1, ms);
    }
    // O ponto de controle copia a partida dentro do quadro (o arquivo sai noutra linha de execucao).
    for (int i = 0; std::getenv("CAMPANHA_DIARIO") && i < 5; ++i) {
        wait_for_background_save();
        const auto start = std::chrono::steady_clock::now();
        save_checkpoint();
        std::printf("      ponto de controle: %.1f ms no quadro\n",
                    std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
    }
}
