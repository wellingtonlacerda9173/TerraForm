// O Ato IV jogado de verdade (missoes 12 a 14, ate' os creditos) e o planeta que ele deixa.

#include "robo_campanha.h"

#include "audio.h"
#include "audio/system.h"
#include "interiors.h"
#include "save_data.h"
#include "ui/menu_state.h"
#include "vegetation.h"

extern float g_atmosphere, g_temperature, g_co2_level;

namespace {

// Como o Ato III deixa o jogador: rio aberto, ninhos caidos, nucleo e traje termico na base, pistola Mk III.
void begin_act_four(unsigned seed, int level, int mission = kBeaconMission, int step = 0) {
    g_settings.difficulty = level;
    begin(seed);
    for (const Block b : {Block::SolarPanel, Block::WaterExtractor, Block::OxygenGenerator, Block::Habitat, Block::CO2Factory}) colony::note_built(b);
    for (int i = 0; i < 3; ++i) apply(Effect::LightPost, (Site)((int)Site::Post1 + i));
    apply(Effect::PistolMk3, Site::None);
    g_progress.flags |= kHasPostParts | kBlackBox | kAntennaAligned | kRegionRevealed | kHelenaMet | kHelenaHome | kChargesBlown | kRuinsFound | kRuinsOpen |
                        kHasSeed | kLakeThawed | kNestsBlown | kHasCore | kThermalSuit;
    g_progress.burst = kBurstSeconds;
    g_progress.thaw = kThawSeconds + 1.0f;
    g_progress.eruption = kEruptionSeconds;
    g_atmosphere = 47.0f;
    g_co2_level = 20.0f;
    g_player.hp = 100;
    g_player_oxygen = 100.0f;
    g_day_time = kDayLength * 0.62f;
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

float between(SitePos a, SitePos b) { return std::hypot((float)(a.x - b.x), (float)(a.z - b.z)); }

// O que tem que ser verdade no dia seguinte aos creditos, e continuar sendo depois de recarregar.
void check_green_planet() {
    CHECK(!story());
    CHECK_EQ(progress().mission, (int)missions().size());
    CHECK(has(kPlantOn) && has(kPodsCalled));
    CHECK_EQ(g_state, GameState::Playing);
    CHECK_GE(g_atmosphere, 90.0f);
    CHECK_GE(g_temperature, 22.0f);
    CHECK_EQ(oxygen_use(), 0.0f);
    CHECK_EQ(beacons_lit(), kBeacons);
    CHECK(colony::won());                                     // as metas de principiante nao voltam
}

// O que cada rodada faz ao entrar em cada etapa, alem de jogar.
enum class Trial { Plain, ReloadEachStep, DieEachMission };

void reload_here() {
    const Progress saved = progress();
    const float air = g_atmosphere, warmth = g_temperature;
    reopen("ato4");
    CHECK_EQ(progress().mission, saved.mission);
    CHECK_EQ(progress().step, saved.step);
    CHECK_EQ(progress().flags, saved.flags);
    CHECK(progress().beacon == saved.beacon);
    CHECK_EQ(progress().plant, saved.plant);
    CHECK_EQ(progress().landing, saved.landing);
    CHECK_EQ(site(Site::Seeder).x, saved.sites[(size_t)Site::Seeder].x);
    CHECK_LE(std::fabs(g_atmosphere - air) + std::fabs(g_temperature - warmth), 0.5f);
}

// Cai no meio da etapa e volta: no maximo uma etapa perdida, e o robo termina dali.
void die_here(Robot& robot) {
    const int mission = progress().mission, step = progress().step;
    for (int i = 0; i < 60 * 4 && progress().step == step; ++i) robot.play_one_frame();
    player_died(DeathCause::Creature, "Rastejador");
    robot.come_back();
    CHECK(story());
    CHECK_EQ(progress().mission, mission);
    CHECK_GE(progress().step, step - 1);
}

// Os tres acesos engrossam o ar, e o verde nasce em volta de cada um.
void check_lit_beacons(float air_before) {
    CHECK_EQ(beacons_lit(), kBeacons);
    CHECK(has(kBeaconsTaken));
    CHECK_GE(g_atmosphere, air_before + 15.0f);
    for (int i = 0; i < kBeacons; ++i) {
        const SitePos at = site(beacon_site(i));
        CHECK(vegetation::growth_at(vegetation::growth(), at.x, at.z) > 0.3f);
    }
}

// Joga da etapa atual ate' o jogo livre.
void play_act_four(Robot& robot, int level, Trial trial = Trial::Plain) {
    const float air = g_atmosphere;
    float ends[3] = {};
    const float begun = robot.played;
    const int fallen = robot.deaths;
    int injected = 0;
    for (int mission = kBeaconMission; mission <= kRainMission; ++mission) {
        for (int step = 0; step < (int)missions()[(size_t)mission].steps.size() && trial != Trial::Plain; ++step) {
            CASE("missao " << mission + 1 << " etapa " << step + 1);
            robot.play_until(mission, step, 1500.0f);
            REQUIRE(progress().mission == mission && progress().step == step);
            const StepKind kind = current_step()->kind;
            if (trial == Trial::ReloadEachStep) reload_here();
            else if (kind != StepKind::Scene && kind != StepKind::Credits) { die_here(robot); ++injected; }
        }
        robot.play_until(mission + 1, 0, 1500.0f);
        ends[mission - kBeaconMission] = robot.played - begun;
        if (mission == kBeaconMission) check_lit_beacons(air);
    }
    const int deaths = robot.deaths - fallen - injected;
    std::printf("      semente %u nivel %d: Farois %.0f s, Guardiao %.0f s, Chuva %.0f s; mortes %d, menor O2 %.0f\n", g_world->seed, level, ends[0], ends[1] - ends[0], ends[2] - ends[1], deaths, robot.lowest_oxygen);
    CHECK_LE(deaths, level == 2 ? 6 : 3);
    check_green_planet();
}

// O som do jogo sem placa, um quadro por vez junto com o robo.
struct Ears {
    audio::System& system = audio::start_without_card();

    Ears() = default;
    ~Ears() { shutdown_game_audio(); }
    Ears(const Ears&) = delete;
    Ears& operator=(const Ears&) = delete;

    void listen(Robot& robot, float seconds) {
        for (int i = 0; i < (int)std::lround(seconds / kDt); ++i) {
            robot.frame();
            update_game_audio(kDt);
        }
    }
    bool hears(audio::Sfx sound) const { return system.voices().playing(sound) > 0; }
    MusicCue milestone() const {
        const int track = system.music().playing();
        return track < 0 ? MusicCue::None : audio::tracks()[(size_t)track].cue;
    }
};

}  // namespace

// ============================================================================ o triangulo

TEST(ato4, triangulo_em_volta_da_sementeira_com_arena_plana) {
    for (const unsigned seed : {42u, 7u, 1337u}) {
        const auto begun = std::chrono::steady_clock::now();
        begin(seed);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begun).count();
        CASE("semente " << seed);
        REQUIRE(has(kAct4Ready));
        const WalkField walk = walk_from(*g_world, g_base_x, g_base_y + 34);
        const SitePos gate = site(Site::Seeder);
        float turns[kBeacons] = {};
        for (int i = 0; i < kBeacons; ++i) {
            const SitePos at = site(beacon_site(i));
            CASE("semente " << seed << " farol " << i + 1);
            CHECK(walk.at(at.x, at.z) != WalkField::kFar);
            CHECK(between(at, gate) > 150.0f && between(at, gate) < 340.0f);
            turns[i] = std::atan2((float)(at.z - gate.z), (float)(at.x - gate.x));
        }
        // No meio de verdade: nenhum lado do triangulo deixa a Sementeira de fora.
        std::sort(std::begin(turns), std::end(turns));
        for (int i = 0; i < kBeacons; ++i) CHECK(std::fmod(turns[(i + 1) % 3] - turns[i] + 4.0f * kPi, 2.0f * kPi) < 0.95f * kPi);
        const Vec2 middle = arena_center();
        int low = 1 << 20, high = -low;
        for (int dz = -28; dz <= 28; ++dz)
            for (int dx = -28; dx <= 28; ++dx) {
                if (dx * dx + dz * dz > 28 * 28) continue;
                const int h = g_world->height_at(world_to_tile(middle.x) + dx, world_to_tile(middle.y) + dz);
                low = std::min(low, h);
                high = std::max(high, h);
            }
        CHECK_LE(high - low, 4);                                  // um metro na arena inteira
        CHECK(walk.at(world_to_tile(middle.x), world_to_tile(middle.y)) != WalkField::kFar);
        CHECK_LE(boss_crowding(middle.x, middle.y), 0);
        CHECK(between(site(Site::CoreStand), site(Site::Panel)) < 25.0f);
        std::printf("      semente %u: Sementeira a %d passos, farois a %.0f, %.0f e %.0f m dela, arena com %.2f m de desnivel; mundo pronto em %.0f ms\n", seed, (int)walk.at(gate.x, gate.z),
                    between(site(Site::Lighthouse1), gate), between(site(Site::Lighthouse2), gate), between(site(Site::Lighthouse3), gate), 0.25f * (float)(high - low), ms);
    }
}

TEST(ato4, meteoro_nao_cai_na_arena) {
    begin(42);
    const Vec2 middle = arena_center();
    for (int i = 0; i < 16; ++i) {
        const float a = 2.0f * kPi * (float)i / 16.0f;
        const auto kept = [&](float away) { return reserved_ground(world_to_tile(middle.x + away * std::cos(a)), world_to_tile(middle.y + away * std::sin(a))); };
        CASE("direcao " << i);
        for (const float away : {0.0f, 15.0f, 31.0f, 45.0f}) CHECK(kept(away));
        CHECK(!kept(90.0f));
    }
}

// ============================================================================ 12. Tres farois

TEST(ato4, farol_que_quase_apaga_recomeca_so_a_onda) {
    begin_act_four(42, 1, kBeaconMission, step_of(kBeaconMission, StepKind::Defend));
    for (int i = 0; i < kBeacons; ++i) g_progress.beacon[(size_t)i] = 60.0f - 10.0f * (float)i;
    REQUIRE(last_beacon() == Site::Lighthouse3);
    stand(site(Site::Lighthouse3), 24, 0);                    // perto demais elas prefeririam o jogador
    Robot robot;
    bool dropped = false;
    float lowest = 1.0f, before = 1.0f;
    for (int i = 0; i < 60 * 180 && !dropped; ++i) {
        g_player.hp = 100;
        robot.frame();
        lowest = std::min(lowest, g_run.object_life);
        dropped = before < 0.2f && g_run.object_life == 1.0f;
        before = g_run.object_life;
    }
    std::printf("      sozinho, o farol cai aos %.0f s; menor vida %.2f, %d criaturas\n", robot.played, lowest, (int)g_creatures.size());
    CHECK(dropped);
    CHECK(robot.played > 20.0f);
    CHECK_EQ(progress().step, step_of(kBeaconMission, StepKind::Defend));
    CHECK_EQ(beacons_lit(), 3);
    robot.play_until(kPlantMission, 0, 900.0f);               // e ainda da' para vencer
}

TEST(ato4, visita_do_farol_nao_conta_na_primeira_onda) {
    begin_act_four(42, 1, kBeaconMission, step_of(kBeaconMission, StepKind::Interact));
    spawn_mission_creature(EnemyType::Crawler);
    jump_to(kBeaconMission, step_of(kBeaconMission, StepKind::Defend));
    REQUIRE(!g_creatures.empty());
    CHECK(!g_creatures.front().mission);
    on_creature_killed(g_creatures.front());
    CHECK_EQ(kills_in_wave(), 0);
}

TEST(ato4, farol_abandonado_nao_chama_onda) {
    begin_act_four(42, 1, kBeaconMission, step_of(kBeaconMission, StepKind::Defend));
    for (int i = 0; i < kBeacons; ++i) g_progress.beacon[(size_t)i] = 60.0f - 10.0f * (float)i;
    Robot robot;
    const auto stay = [&](int away, float seconds) {
        for (int i = 0; i < (int)(60.0f * seconds); ++i) {
            if (i % 60 == 0) stand(site(last_beacon()), away, 0);
            g_player.hp = 100;
            g_player_oxygen = 100.0f;
            robot.frame();
        }
        return (int)std::count_if(g_creatures.begin(), g_creatures.end(), [](const Creature& c) { return c.mission; });
    };
    CHECK_EQ(stay(110, 40.0f), 0);
    CHECK_EQ(progress().wave, 0);
    CHECK(stay(8, 12.0f) > 0);                                // de volta ao posto, a onda vem
}

// ============================================================================ 13. O Guardiao

TEST(ato4, petala_para_o_feixe_e_cai_quando_ele_encosta) {
    begin_act_four(42, 1, kPlantMission, step_of(kPlantMission, StepKind::Boss));
    const Vec2 middle = arena_center();
    const float floor = terrain_surface_y(*g_world, middle.x, middle.y);
    const Vec3 core{middle.x, floor + 4.0f, middle.y};
    for (int i = 0; i < kPetals; ++i) {
        const Petal petal = arena_petal(i);
        const float ux = std::sin(petal.yaw), uz = std::cos(petal.yaw);
        CASE("petala " << i);
        Vec3 hit{};
        CHECK(petal_stops(core, {petal.x + 2.0f * ux, floor, petal.z + 2.0f * uz}, hit));
        CHECK_LE(std::hypot(hit.x - petal.x, hit.z - petal.z), 0.5f);
        CHECK(!petal_stops(core, {petal.x - 3.0f * ux, floor, petal.z - 3.0f * uz}, hit));       // do lado de dentro ela nao abriga
    }
    Vec3 at{};
    CHECK(!petal_falls(middle.x, middle.y, 3.4f, at));
    const Petal first = arena_petal(0);
    CHECK(petal_falls(first.x - 1.0f, first.z, 3.4f, at));
    CHECK(!petal_falls(first.x - 1.0f, first.z, 3.4f, at));
    CHECK_EQ(progress().petals, 1u);
    reopen("petalas");
    CHECK_EQ(progress().petals, 0u);                          // recarregar na luta recomeca a luta, com todas de pe'
}

TEST(ato4, vitoria_vale_na_queda_do_guardiao) {
    const int fight = step_of(kPlantMission, StepKind::Boss);
    begin_act_four(42, 1, kPlantMission, fight);
    const Vec2 middle = arena_center();
    teleport_player_to(world_to_tile(middle.x) + 20, world_to_tile(middle.y));
    Robot robot;
    for (int i = 0; i < 60 * 20 && boss_state().stage != BossStage::Fighting; ++i) {
        g_player.hp = 100;
        robot.frame();
    }
    REQUIRE(boss_state().stage == BossStage::Fighting);
    for (Creature& c : g_creatures)
        if (c.type == EnemyType::Guardian) c.hp = 1;
    creatures_explosion(boss_state().x, terrain_surface_y(*g_world, boss_state().x, boss_state().z) + 2.0f, boss_state().z, 30.0f, 500);
    REQUIRE(boss_state().stage == BossStage::Dying);
    g_player.hp = 100;
    for (int i = 0; i < 60; ++i) robot.frame();
    CHECK(boss_state().stage == BossStage::Dying);
    CHECK_EQ(progress().step, fight + 1);
    player_died(DeathCause::Creature, "Rastejador");
    robot.come_back();
    CHECK_EQ(progress().step, fight + 1);
}

TEST(ato4, porta_fechada_barra_e_aberta_deixa_chegar_ao_coracao) {
    begin_act_four(42, 1, kPlantMission, 0);
    Robot robot;
    const auto push_in = [&] {
        const Vec2 front = beside(Site::Seeder, 0.0f, kGateFront + 4.0f);
        teleport_player_to(world_to_tile(front.x), world_to_tile(front.y));
        for (int i = 0; i < 60 * 4; ++i) {
            robot.look_toward((float)site(Site::Seeder).x, (float)site(Site::Seeder).z);
            simulate_key(KEY_W, distance_to(site(Site::Seeder)) > 0.8f);
            robot.frame();
        }
        robot.release();
        return distance_to(site(Site::Seeder));
    };
    CHECK(!gate_open());
    CHECK_GE(push_in(), 3.4f);
    jump_to(kPlantMission, step_of(kPlantMission, StepKind::Interact));
    for (int i = 0; i < 60 * 6; ++i) robot.frame();
    CHECK(gate_open());
    CHECK_LE(push_in(), 2.0f);
}

// A usina muda o planeta em ~60 s, e o meio da mudanca sobrevive ao save.
TEST(ato4, usina_muda_o_planeta_em_um_minuto_e_guarda_o_meio) {
    begin_act_four(42, 1, kPlantMission, step_of(kPlantMission, StepKind::Interact));
    for (float& lit : g_progress.beacon) lit = 60.0f;
    Robot robot;
    for (int i = 0; i < 60; ++i) robot.frame();
    const float air = g_atmosphere, warmth = g_temperature;
    apply(Effect::StartPlant, Site::Seeder);
    for (int i = 0; i < 60 * 25; ++i) robot.frame();
    const float half_air = g_atmosphere, half_warmth = g_temperature, half = progress().plant;
    CHECK(half_air > air + 10.0f && half_air < 90.0f);
    CHECK(half_warmth > warmth);
    reopen("usina");
    CHECK_EQ(progress().plant, half);
    CHECK_LE(std::fabs(g_atmosphere - half_air) + std::fabs(g_temperature - half_warmth), 0.5f);
    for (int i = 0; i < 60 * 37; ++i) robot.frame();
    std::printf("      atmosfera %.0f -> %.0f -> %.0f; temperatura %.0f -> %.0f -> %.0f; terraformacao %.0f%%\n", air, half_air, g_atmosphere, warmth, half_warmth, g_temperature, g_terraform);
    CHECK_EQ(progress().plant, kPlantSeconds);
    CHECK_GE(g_atmosphere, 93.0f);
    CHECK_GE(g_temperature, 24.0f);
    CHECK_GE(g_terraform, 90.0f);
    for (int i = 0; i < 60 * 120; ++i) robot.frame();         // e fica assim
    CHECK_GE(g_atmosphere, 93.0f);
    CHECK_GE(g_temperature, 23.5f);
    CHECK_LE(g_temperature, 40.0f);
    const SitePos far_off = site(Site::Lighthouse2);
    CHECK(vegetation::growth_at(vegetation::growth(), far_off.x, far_off.z) > 0.5f);
}

// ============================================================================ 14. Primeira chuva

TEST(ato4, trezentas_e_doze_capsulas_freiam_e_pousam_longe_da_base) {
    begin_act_four(42, 1, kRainMission, step_of(kRainMission, StepKind::Scene));
    call_pods();
    Pod pod{};
    g_progress.landing = 0.5f;
    CHECK(!pod_at(0, pod));
    int landed = 0, high = 0;
    for (int i = 0; i < kPodGroups * kPodsPerGroup; ++i) {
        float last = 1e9f, fastest = 0.0f, slowest_end = 0.0f;
        for (float t = 1.0f; t <= kLandingSeconds; t += 0.5f) {
            g_progress.landing = t;
            if (!pod_at(i, pod)) continue;
            if (last < 1e8f) {
                CHECK_LE(pod.at.y, last + 0.01f);
                fastest = std::max(fastest, (last - pod.at.y) / 0.5f);
                if (pod.burn > 0.0f) slowest_end = (last - pod.at.y) / 0.5f;
            } else {
                high += pod.at.y > 500.0f;
            }
            last = pod.at.y;
        }
        landed += pod.burn == 0.0f;
        CHECK(slowest_end < 0.3f * fastest);
        CHECK(std::hypot(pod.at.x - (float)g_base_x, pod.at.z - (float)g_base_y) > 120.0f);
    }
    CHECK_EQ(landed, 312);
    CHECK_EQ(high, 312);
}

TEST(ato4, capsula_pousa_em_chao_firme_dentro_do_mapa) {
    for (const unsigned seed : {42u, 7u, 1337u}) {
        CASE("semente " << seed);
        begin_act_four(seed, 1, kRainMission, 0);
        call_pods();
        g_progress.landing = kLandingSeconds;
        std::vector<Pod> landed;
        for (int i = 0; i < kPodGroups * kPodsPerGroup; ++i)
            if (Pod pod{}; pod_at(i, pod)) landed.push_back(pod);
        REQUIRE(landed.size() == 312);
        int outside = 0, sunk = 0, crowded = 0;
        for (size_t i = 0; i < landed.size(); ++i) {
            const Vec3 at = landed[i].at;
            const int x = world_to_tile(at.x), z = world_to_tile(at.z);
            if (!g_world->in_bounds(x, z)) { ++outside; continue; }
            const Block ground = g_world->get_ground(x, z);
            sunk += ground == Block::Water || ground == Block::Lava || ground == Block::Ice;
            CHECK(std::hypot(at.x - (float)g_base_x, at.z - (float)g_base_y) > 200.0f);
            for (size_t k = i + 1; k < landed.size() && k / kPodsPerGroup == i / kPodsPerGroup; ++k)
                crowded += std::hypot(landed[k].at.x - at.x, landed[k].at.z - at.z) < 4.6f;
        }
        CHECK_EQ(outside, 0);
        CHECK_EQ(sunk, 0);
        CHECK_EQ(crowded, 0);
        // So' as que o jogador alcanca barram o corpo: as outras nao pesam na fisica do rover.
        const auto in_the_way = [&] {
            const std::vector<Obstacle> solids = obstacles();
            return std::count_if(solids.begin(), solids.end(), [&](const Obstacle& o) {
                return std::any_of(landed.begin(), landed.end(), [&](const Pod& pod) { return o.x == pod.at.x && o.z == pod.at.z; });
            });
        };
        CHECK_EQ((int)in_the_way(), 0);
        teleport_player_to(world_to_tile(landed[0].at.x) + 6, world_to_tile(landed[0].at.z));
        const int near_by = (int)in_the_way();
        CHECK(near_by >= kPodsPerGroup && near_by < 120);
    }
}

TEST(ato4, som_da_primeira_chuva_uma_vez_por_mundo) {
    for (const unsigned seed : {42u, 7u}) {
        CASE("semente " << seed);
        begin_act_four(seed, 1, kRainMission, step_of(kRainMission, StepKind::Interact));
        Robot robot;
        {
            Ears ears;
            ears.listen(robot, 0.5f);
            CHECK_EQ(ears.milestone(), MusicCue::None);
            apply(Effect::CallPods, Site::Panel);
            ears.listen(robot, 0.1f);
            CHECK_EQ(ears.milestone(), MusicCue::FirstRain);
            CHECK(ears.hears(audio::Sfx::UiScan));
        }
        reopen("chuva");
        Ears ears;                                            // o jogo aberto de novo, com a chuva ja' chamada no save
        ears.listen(robot, 1.0f);
        CHECK_EQ(ears.milestone(), MusicCue::None);
        apply(Effect::CallPods, Site::Panel);
        ears.listen(robot, 0.1f);
        CHECK_EQ(ears.milestone(), MusicCue::None);
    }
}

TEST(ato4, som_do_ponto_de_controle_e_dos_creditos) {
    begin_act_four(42, 1, kRainMission, step_of(kRainMission, StepKind::Interact));
    Robot robot;
    Ears ears;
    for (int i = 0; i < 60 * 10 && g_run.save_pending; ++i) ears.listen(robot, kDt);
    CHECK(!g_run.save_pending);
    CHECK(ears.hears(audio::Sfx::UiCheckpoint));
    ears.listen(robot, 5.0f);
    CHECK(!ears.hears(audio::Sfx::UiCheckpoint));
    jump_to(kRainMission, step_of(kRainMission, StepKind::Credits));
    ears.listen(robot, 0.1f);
    CHECK_EQ(ears.milestone(), MusicCue::Credits);
}

TEST(ato4, entrar_na_base_nao_conta_como_sair_de_perto) {
    const int outside = step_of(kRainMission, StepKind::Scene) - 1;
    begin_act_four(42, 1, kRainMission, outside);
    Robot robot;
    teleport_player_to(kInteriorDistrictX, kInteriorDistrictZ);
    REQUIRE(interior_at(g_player.pos.x, g_player.pos.y) >= 0);
    for (int i = 0; i < 60; ++i) robot.frame();
    CHECK_EQ(progress().step, outside);
    teleport_player_to(g_base_x + 2, g_base_y + 62);
    for (int i = 0; i < 60; ++i) robot.frame();
    CHECK_EQ(progress().step, outside + 1);
}

TEST(ato4, cena_final_espera_os_pes_no_chao) {
    const int outside = step_of(kRainMission, StepKind::Scene) - 1;
    begin_act_four(42, 1, kRainMission, outside);
    Robot robot;
    teleport_player_to(g_base_x + 2, g_base_y + 62);
    g_player.pos_y += 3.0f;
    g_player.vel = {4.0f, 0.0f};
    g_player.on_ground = false;
    int in_air = 0;
    while (!in_scene() && in_air < 240) {
        robot.frame();
        ++in_air;
    }
    REQUIRE(in_scene());
    const float floor = terrain_support_y(*g_world, g_player.pos.x, g_player.pos.y);
    std::printf("      a cena esperou %d quadros; pes a %.2f m do chao\n", in_air, g_player.pos_y - floor);
    CHECK(in_air > 10);
    CHECK(g_player.on_ground);
    CHECK(std::fabs(g_player.pos_y - floor) < 0.3f);
    CHECK_EQ(g_player.vel.x, 0.0f);
}

// Do painel aos creditos sem mexer no clima nem na hora: so' o que o jogo faz sozinho.
TEST(ato4, na_cena_final_chove_e_o_dia_anda) {
    begin_act_four(42, 1, kRainMission, step_of(kRainMission, StepKind::Interact));
    Robot robot;
    robot.watches = true;
    robot.play_until(kRainMission, step_of(kRainMission, StepKind::Scene));
    const float begun = g_day_time, damp = weather_now().rain;
    for (int i = 0; i < 60 * 10; ++i) robot.play_one_frame();
    REQUIRE(in_scene());
    CHECK_GE(weather_now().rain, 0.99f);
    CHECK(g_day_time > begun + 0.5f);
    robot.play_until(kRainMission, step_of(kRainMission, StepKind::Credits));
    float driest = 1.0f;
    while (in_scene() && progress().timer < 45.0f) {
        robot.play_one_frame();
        driest = std::min(driest, weather_now().rain);
    }
    REQUIRE(in_scene());
    const float hour = std::fmod(g_day_time, kDayLength) / kDayLength;
    std::printf("      chuva %.2f ao comecar a cena, nunca menos de %.2f nos creditos; hora %.3f\n", damp, driest, hour);
    CHECK_GE(driest, 0.99f);
    CHECK(hour > 0.780f && hour < 0.880f);
}

TEST(ato4, pular_a_cena_final_nao_pula_os_creditos_junto) {
    begin_act_four(42, 1, kRainMission, step_of(kRainMission, StepKind::Scene));
    const int credits = step_of(kRainMission, StepKind::Credits);
    Robot robot;
    const auto hold = [&](bool down, float seconds) {
        simulate_key(KEY_SPACE, down);
        for (int i = 0; i < (int)(60.0f * seconds); ++i) robot.frame();
    };
    hold(true, 3.0f);                                         // vinha no jato: nao vale ate' soltar
    CHECK(current_step()->kind == StepKind::Scene);
    hold(false, 0.1f);
    hold(true, 5.0f);
    CHECK_EQ(progress().step, credits);
    CHECK_EQ(g_run.skip, 0.0f);
    hold(false, 0.1f);
    hold(true, 2.0f);
    CHECK(!story());
    robot.release();
}

TEST(ato4, construcao_nao_abre_na_cena_nem_nos_creditos) {
    for (const StepKind kind : {StepKind::Scene, StepKind::Credits}) {
        CASE((kind == StepKind::Scene ? "cena" : "creditos"));
        begin_act_four(42, 1, kRainMission, step_of(kRainMission, kind));
        Robot robot;
        robot.frame();
        for (const int key : {KEY_B, KEY_TAB}) {
            robot.press(key);
            CHECK(!g_show_build_menu);
        }
    }
    jump_to(kRainMission, 0);
    Robot robot;
    robot.press(KEY_B);
    CHECK(g_show_build_menu);
    g_show_build_menu = false;
}

// O clima nao vai no save: aberto ali, o jogo tem que chover de novo.
TEST(ato4, abrir_o_jogo_no_meio_da_cena_final_volta_a_chover) {
    const auto rains_again = [](Robot& robot) {
        reopen("cena_final");
        REQUIRE(in_scene());
        CHECK_EQ(weather_now().rain, 0.0f);
        const float hour = g_day_time;
        for (int i = 0; i < 60 * 10; ++i) robot.play_one_frame();
        CHECK(in_scene());
        CHECK_GE(weather_now().rain, 0.99f);
        CHECK(g_day_time > hour + 0.5f);
    };
    for (const StepKind kind : {StepKind::Scene, StepKind::Credits}) {
        CASE((kind == StepKind::Scene ? "cena" : "creditos"));
        begin_act_four(42, 1, kRainMission, step_of(kRainMission, StepKind::Interact));
        Robot robot;
        robot.watches = true;
        robot.play_until(kRainMission, step_of(kRainMission, kind));
        for (int i = 0; i < 60 * 5; ++i) robot.play_one_frame();
        rains_again(robot);
        if (kind == StepKind::Scene) continue;
        g_progress.landing = kLandingSeconds;                 // nos ultimos segundos, com todas no chao
        rains_again(robot);
    }
}

// O ponto de controle do prazo grava como estiver; abrir o mundo pelo menu nao pode devolver um condenado.
TEST(ato4, abrir_save_gravado_no_ultimo_folego_da_para_seguir) {
    for (const bool playing_story : {true, false}) {
        CASE((playing_story ? "historia" : "jogo livre"));
        begin_act_four(42, 1, kRainMission, 0);
        if (!playing_story) leave_story();
        g_player_oxygen = 2.0f;
        g_player_water = 3.0f;
        g_player.hp = 9;
        REQUIRE(save_game(world_slot_path(4).c_str()));
        g_state = GameState::Paused;
        ui::g_menu.mundo_atual = 4;
        ui::g_menu.salvo_em = g_day_time;                     // nada a perder: F9 nao pede confirmacao
        Robot robot;
        simulate_key(KEY_F9, true);
        robot.frame();
        simulate_key(KEY_F9, false);
        REQUIRE(g_state == GameState::Playing);
        CHECK_EQ(g_player.hp, playing_story ? 35 : 9);
        CHECK_NEAR(g_player_oxygen, playing_story ? 60.0f : 2.0f, 0.1f);
        CHECK_NEAR(g_player_water, playing_story ? 50.0f : 3.0f, 0.1f);
        std::filesystem::remove(world_slot_path(4));
    }
}

// ============================================================================ jogado do comeco ao fim

TEST(ato4, do_comeco_ao_fim_semente_42_facil) { begin_act_four(42, 0); Robot robot; play_act_four(robot, 0); }
TEST(ato4, do_comeco_ao_fim_semente_42_dificil) { begin_act_four(42, 2); Robot robot; play_act_four(robot, 2); }
TEST(ato4, salvando_e_abrindo_em_cada_etapa_semente_7) {
    begin_act_four(7, 1);
    Robot robot;
    play_act_four(robot, 1, Trial::ReloadEachStep);
    reopen("ato4_fim");                                       // Continuar depois dos creditos abre no planeta verde
    for (int i = 0; i < 60 * 5; ++i) robot.frame();
    check_green_planet();
    CHECK(vegetation::growth().planet > 0.5f);
}
TEST(ato4, morrendo_em_cada_etapa_semente_1337) { begin_act_four(1337, 1); Robot robot; play_act_four(robot, 1, Trial::DieEachMission); }

// A campanha inteira, da queda aos creditos, sem pular de missao.
TEST(ato4, campanha_inteira_semente_42) {
    g_settings.difficulty = 1;
    begin(42);
    Robot robot;
    float last = 0.0f;
    for (int mission = 0; mission < kBeaconMission; ++mission) {
        robot.play_until(mission + 1, 0, 1500.0f);
        std::printf("      %2d. %-18s %4.0f s\n", mission + 1, missions()[(size_t)mission].title, robot.played - last);
        last = robot.played;
    }
    robot.watches = true;                                     // no fim, assiste a tudo
    play_act_four(robot, 1);
    std::printf("      campanha inteira: %.0f min de jogo, %d mortes, no maximo %.0f s sem ponto de controle\n", robot.played / 60.0f, robot.deaths, robot.longest_unsaved);
    CHECK_LE(robot.longest_unsaved, 180.0f);
    for (const RiverNode& n : progress().river) CHECK(std::hypot(n.x - arena_center().x, n.z - arena_center().y) > kArenaFlat);
}

// ============================================================================ saves de antes do Ato IV

TEST(ato4, save_do_fim_do_ato_3_ganha_o_ato_4) {
    begin(42);
    Progress old = progress();
    old.flags = (old.flags | kBaseLit | kGroundReady | kAct3Ready | kHasCore | kThermalSuit) & ~(uint32_t)kAct4Ready;
    old.sites[(size_t)Site::CoreStand] = {};
    for (const int mission : {5, kThawMission, kBeaconMission}) {
        CASE("missao " << mission + 1);
        old.mode = mission == kBeaconMission ? Mode::Free : Mode::Story;      // no fim do Ato III o jogo antigo ficava livre
        old.mission = mission;
        old.step = 0;
        SaveWriter out;
        g_progress = old;
        campaign::write(out);
        SaveReader in(out.bytes.data(), out.bytes.size());
        const std::optional<Progress> read_back = campaign::read(in);
        REQUIRE(read_back.has_value());
        CHECK_EQ(read_back->plant, 0.0f);                     // sem o bloco ATO4, tudo apagado
        restore(*read_back);
        CHECK(story());
        CHECK_EQ(progress().mission, mission);
        CHECK(has(kAct4Ready));
        CHECK(site(Site::CoreStand).valid());
        CHECK_EQ(beacons_lit(), 0);
    }
    Robot robot;
    robot.play_until(kBeaconMission, 1, 300.0f);              // e da' para pegar os farois
    CHECK(has(kBeaconsTaken));
}
