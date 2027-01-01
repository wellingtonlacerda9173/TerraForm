// O rover: parado, na rampa, com o motorista automatico da base ate' a Aurora, no save e no custo por quadro.

#include "motorista_rover.h"
#include "test_framework.h"

#include "campaign/campaign.h"
#include "campaign/campaign_act3.h"
#include "campaign/campaign_state.h"
#include "creatures/internal.h"
#include "game_clock.h"
#include "game_state.h"
#include "input.h"
#include "inventory_crafting.h"
#include "loose_objects.h"
#include "modules_building.h"
#include "physics/simulation.h"
#include "player_physics.h"
#include "raylib_platform.h"
#include "save_format.h"
#include "save_load.h"
#include "terrain_surface.h"
#include "ui/hud_interno.h"
#include "vehicle/rover.h"
#include "vehicle/rover_internal.h"
#include "win32_platform.h"
#include "world.h"
#include "world_slots.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

extern int g_base_x, g_base_y;
extern float g_player_oxygen, g_base_energy, g_suit_integrity;

namespace {

constexpr float kDt = 1.0f / 60.0f;
constexpr int kPlainUnits = 40;

void start_plain(float slope_degrees = 0.0f) {
    World plain(512, 512, 7, false);
    for (int z = 0; z < plain.h; ++z)
        for (int x = 0; x < plain.w; ++x) {
            const float rise = std::tan(slope_degrees * kPi / 180.0f) * std::clamp((float)(z - 400), 0.0f, 60.0f);
            plain.heightmap[(size_t)z * plain.w + x] = (int16_t)(kPlainUnits + (int)std::lround(rise / kHeightScale));
        }
    start_world_from_copy(plain);
}

void frame() {
    game_clock_advance();
    update_game(kDt);
}
void frames(float seconds) { for (int i = 0; i < (int)std::lround(seconds / kDt); ++i) frame(); }

void press(int key) {
    simulate_key(key, true);
    frame();
    simulate_key(key, false);
    frame();
}

void release() { for (const int key : {KEY_W, KEY_A, KEY_S, KEY_D, KEY_SPACE}) simulate_key(key, false); }

void beside_rover() {
    const Vec3 at = rover::state().pose.position;
    const float yaw = rover::heading() * kPi / 180.0f;
    stand_player_at(*g_world, at.x + 2.0f * std::cos(yaw), at.z - 2.0f * std::sin(yaw));
    reset_player_physics_runtime(true);
}

void board(float x, float z, float heading) {
    rover::place_at(x, z, heading);
    beside_rover();
    REQUIRE(rover::enter());
}

// Quanto o ponto esta' fora da lataria; 0 = dentro.
float off_hull(Vec2 p) {
    const Vec3 at = rover::state().pose.position;
    const float yaw = rover::heading() * kPi / 180.0f, dx = p.x - at.x, dz = p.y - at.z;
    const float side = std::fabs(dx * std::cos(yaw) - dz * std::sin(yaw)), front = std::fabs(dx * std::sin(yaw) + dz * std::cos(yaw));
    return std::hypot(std::max(0.0f, side - rover::kHalfWidth), std::max(0.0f, front - rover::kHalfLength));
}

// O jogador foi avisado disto ha' pouco?
bool announced(const std::string& part) {
    const auto& recent = ui::g_hud.avisos.recentes;
    return std::any_of(recent.begin(), recent.end(), [&](const auto& entry) { return entry.first.find(part) != std::string::npos; });
}

float up_y() { return physics::rotate(rover::state().pose.rotation, {0.0f, 1.0f, 0.0f}).y; }

void drive_to_aurora(unsigned seed) {
    {
        const World planet(kWorldWidth, kWorldHeight, seed);
        start_world_from_copy(planet);
    }
    campaign::start_new_game();
    campaign::leave_story();
    rover::bring_home();
    frame();
    REQUIRE(rover::state().placed);
    beside_rover();
    frames(1.0f);
    press(KEY_V);
    REQUIRE(rover::driving());
    const campaign::SitePos aurora = campaign::site(campaign::Site::Aurora);
    REQUIRE(aurora.valid());
    const Vec3 at = rover::state().pose.position;
    const std::vector<Vec2> path = motorista::plan({at.x, at.z}, {(float)aurora.x, (float)aurora.z});
    REQUIRE(path.size() > 20);
    const motorista::Trip trip = motorista::follow(path, 420.0f, [] { frame(); return true; });
    std::printf("      semente %u: %.0f m em %.0f s, maxima %.0f km/h, prumo minimo %.2f, res %d, casco %.0f, bateria %.1f\n", seed, trip.length,
                trip.seconds, 3.6f * trip.top_speed, trip.lowest_up, trip.backed_up, trip.hull, rover::state().battery);
    CHECK(trip.arrived);
    CHECK_GE(trip.lowest_up, 0.6f);
    CHECK_LE(trip.deepest, 0.10f);
    CHECK_GE(trip.hull, 40.0f);
    CHECK_LE(trip.backed_up, 6);
}

}  // namespace

TEST(rover, parado_nao_escorrega_nem_treme) {
    for (const float degrees : {0.0f, 3.0f, 12.0f, 20.0f}) {
        for (const float turn : {0.0f, 30.0f, 90.0f}) {
            CASE("ladeira de " << degrees << ", rumo " << turn);
            start_plain(degrees);
            rover::place_at(420.0f, 425.0f, turn);
            frames(3.0f);
            const Vec3 before = rover::state().pose.position;
            float shake = 0.0f;
            for (int i = 0; i < 600; ++i) {
                const Vec3 last = rover::state().pose.position;
                frame();
                shake = std::max(shake, vec3_length(vec3_sub(rover::state().pose.position, last)));
            }
            CHECK_LE(vec3_length(vec3_sub(rover::state().pose.position, before)), 0.02f);
            CHECK_LE(shake, 0.002f);
            CHECK_EQ(physics::stats().bodies_awake, 0);
            CHECK_NEAR(rover::state().hull, 100.0f, 0.01f);
            // Na vertical da encosta. A folga e' do relevo, que sobe em degraus de 25 cm suavizados.
            const float height = (before.y - terrain_surface_y(*g_world, before.x, before.z)) * std::cos(degrees * kPi / 180.0f);
            CHECK_NEAR(height, rover::kModelDrop, 0.14f);
        }
    }
}

TEST(rover, sobe_rampa_de_20_graus) {
    start_plain(20.0f);
    board(420.0f, 385.0f, 0.0f);
    simulate_key(KEY_W, true);
    float seconds = 0.0f, slowest = 99.0f;
    while (rover::state().pose.position.z < 455.0f && seconds < 30.0f) {
        frame();
        seconds += kDt;
        const float z = rover::state().pose.position.z;
        if (z > 420.0f && z < 450.0f) slowest = std::min(slowest, rover::speed());
    }
    release();
    std::printf("      55 m de rampa em %.1f s, minima %.1f km/h\n", seconds, 3.6f * slowest);
    CHECK_GE(rover::state().pose.position.z, 455.0f);
    CHECK_GE(slowest, 2.0f);
}

TEST(rover, acelera_freia_e_da_re) {
    start_plain();
    board(420.0f, 100.0f, 0.0f);
    simulate_key(KEY_W, true);
    float to_30 = 0.0f;
    while (rover::speed() < 30.0f / 3.6f && to_30 < 20.0f) {
        frame();
        to_30 += kDt;
    }
    frames(9.0f);
    const float top = rover::speed();
    release();
    simulate_key(KEY_SPACE, true);
    const float from = rover::state().pose.position.z;
    float seconds = 0.0f;
    while (rover::speed() > 0.2f && seconds < 10.0f) {
        frame();
        seconds += kDt;
    }
    const float braking = rover::state().pose.position.z - from;
    release();
    simulate_key(KEY_S, true);
    frames(4.0f);
    const float reverse = rover::speed();
    release();
    std::printf("      0-30 km/h %.1f s, maxima %.0f km/h, freia em %.1f m, re %.0f km/h\n", to_30, 3.6f * top, braking, 3.6f * reverse);
    CHECK(to_30 > 1.2f && to_30 < 6.0f);
    CHECK(top * 3.6f > 36.0f && top * 3.6f < 58.0f);
    CHECK(braking > 3.0f && braking < 22.0f);
    CHECK(reverse < -2.0f && reverse > -6.0f);
}

TEST(rover, curva_no_limite_nao_capota) {
    for (const int side : {KEY_A, KEY_D}) {
        CASE("lado " << side);
        start_plain();
        board(420.0f, 200.0f, 0.0f);
        simulate_key(KEY_W, true);
        frames(7.0f);
        const float before = rover::heading();
        simulate_key(side, true);
        float lowest = 1.0f, turned = 0.0f, last = before;
        for (int i = 0; i < 360; ++i) {
            frame();
            lowest = std::min(lowest, up_y());
            turned += std::remainder(rover::heading() - last, 360.0f);
            last = rover::heading();
        }
        release();
        std::printf("      virou %.0f graus em 6 s, prumo minimo %.2f\n", turned, lowest);
        CHECK_GE(lowest, 0.9f);
        CHECK(side == KEY_A ? turned > 60.0f : turned < -60.0f);
    }
}

TEST(rover, capotado_desvira_com_R) {
    start_plain();
    board(420.0f, 200.0f, 45.0f);
    frames(1.0f);
    // De cabeca para baixo.
    rover::Saved upside = rover::state();
    upside.pose.rotation = physics::multiply(upside.pose.rotation, physics::turn({0.0f, 0.0f, 1.0f}, kPi));
    upside.pose.position.y += 1.5f;
    rover::leave();
    rover::restore(upside);
    physics::forget_world();
    frames(2.0f);
    REQUIRE(up_y() < 0.0f);
    beside_rover();
    press(KEY_V);           // entrar ja' o poe em pe'
    frames(1.5f);
    CHECK(rover::driving());
    CHECK_GE(up_y(), 0.98f);
    CHECK_NEAR(std::remainder(rover::heading() - 45.0f, 180.0f), 0.0f, 25.0f);
}

TEST(rover, V_entra_e_sai_e_o_oxigenio_nao_cai_la_dentro) {
    start_plain();
    rover::place_at(420.0f, 330.0f, 90.0f);
    frames(1.0f);
    beside_rover();
    frame();
    CHECK(rover::prompt() != nullptr);
    g_player_oxygen = 60.0f;
    press(KEY_V);
    REQUIRE(rover::driving());
    frames(20.0f);
    CHECK_NEAR(g_player_oxygen, 60.0f + 20.0f * rover::kAirRefill, 0.2f);
    g_player_oxygen = 60.0f;
    press(KEY_V);
    CHECK(!rover::driving());
    const Vec3 at = rover::state().pose.position;
    const float away = std::hypot(g_player.pos.x - at.x, g_player.pos.y - at.z);
    CHECK(away > 1.3f && away < 4.0f);
    frames(5.0f);
    CHECK_LE(g_player_oxygen, 59.9f);
    CHECK_NEAR(g_player.pos_y, terrain_surface_y(*g_world, g_player.pos.x, g_player.pos.y), 0.05f);
    // Longe dele, V e' das portas.
    stand_player_at(*g_world, at.x + 12.0f, at.z);
    press(KEY_V);
    CHECK(!rover::driving());
}

TEST(rover, bateria_gasta_recarrega_na_base_e_vazia_ainda_anda) {
    start_plain();
    board(100.0f, 60.0f, 0.0f);
    rover::set_battery(50.0f);
    simulate_key(KEY_W, true);
    frames(20.0f);
    release();
    const float used = 50.0f - rover::state().battery;
    CHECK(used > 1.0f && used < 5.0f);
    rover::set_battery(0.0f);
    frames(3.0f);
    simulate_key(KEY_W, true);
    frames(6.0f);
    CHECK_GE(rover::speed() * 3.6f, 3.0f);
    CHECK_LE(rover::speed() * 3.6f, 14.0f);
    release();
    rover::bring_home();
    rover::set_battery(30.0f);
    g_base_energy = 100.0f;
    frames(10.0f);
    CHECK_GE(rover::state().battery, 40.0f);
}

TEST(rover, batida_estraga_o_casco_e_criatura_atropelada_se_fere) {
    start_plain();
    for (int x = 408; x < 433; ++x)
        for (int i = 0; i < 2; ++i) g_world->stack_push(x, 260, Block::Stone);
    board(420.0f, 200.0f, 0.0f);
    frames(1.0f);
    CHECK_NEAR(rover::state().hull, 100.0f, 0.01f);
    simulate_key(KEY_W, true);
    frames(9.0f);
    release();
    CHECK_LE(rover::state().hull, 92.0f);
    CHECK_LE(rover::state().pose.position.z, 259.5f);       // a parede parou

    rover::leave();
    board(420.0f, 100.0f, 0.0f);
    g_creatures.clear();
    g_creatures.push_back(make_creature(EnemyType::Brute, 420.0f, 130.0f));
    g_creatures.back().stun = 60.0f;        // nao sai da frente
    const int full = g_creatures.back().hp;
    simulate_key(KEY_W, true);
    for (int i = 0; i < 480 && !g_creatures.empty() && g_creatures.front().hp == full; ++i) frame();
    release();
    CHECK(g_creatures.empty() || g_creatures.front().hp < full);
}

TEST(rover, base_e_modulo_barram_o_rover) {
    start_plain();
    const Vec3 center{(float)g_base_x, 0.25f * kPlainUnits, (float)g_base_y};
    physics::prepare(*g_world);
    physics::require_ground(*g_world, center, 40.0f);
    physics::RayHit hit;
    REQUIRE(physics::raycast({center.x - 35.0f, center.y + 0.8f, center.z}, {center.x, center.y + 0.8f, center.z}, hit));
    const float wall = hit.point.x;
    CHECK(object_block_at(*g_world, world_to_tile(wall + 0.3f), g_base_y) != Block::Air || g_world->stack_height_at(world_to_tile(wall + 0.3f), g_base_y) > 0);
    board(wall - 14.0f, center.z, 90.0f);
    simulate_key(KEY_W, true);
    frames(5.0f);
    release();
    const float nose = rover::state().pose.position.x + rover::kHalfLength;
    CHECK(nose > wall - 1.5f && nose < wall + 0.35f);

    rover::leave();
    g_world->set(420, 300, Block::Habitat);
    REQUIRE(terrain_support_y(*g_world, 420.0f, 300.0f) > 0.25f * kPlainUnits + 0.9f);
    board(420.0f, 286.0f, 0.0f);
    simulate_key(KEY_W, true);
    frames(5.0f);
    release();
    const float front = rover::state().pose.position.z + rover::kHalfLength;
    CHECK(front > 298.0f && front < 299.5f + 0.35f);
}

TEST(rover, liberado_depois_da_missao_3) {
    start_plain();
    CHECK(rover::available());
    campaign::start_new_game();
    for (int mission = 0; mission < 5; ++mission) {
        campaign::jump_to(mission, 0);
        rover::reset();
        CASE("missao " << mission + 1);
        CHECK_EQ(rover::available(), mission >= 3);
        frame();
        CHECK_EQ(rover::state().placed, mission >= 3);
    }
}

TEST(rover, base_ate_a_aurora_semente_42) { drive_to_aurora(42); }
TEST(rover, base_ate_a_aurora_semente_7) { drive_to_aurora(7); }
TEST(rover, base_ate_a_aurora_semente_1337) { drive_to_aurora(1337); }

// O nucleo acabou de sair: com o rover parado perto da borda da' para descer a tempo.
TEST(rover, fuga_da_erupcao_do_ato_3) {
    {
        const World planet(kWorldWidth, kWorldHeight, 42);
        start_world_from_copy(planet);
    }
    campaign::start_new_game();
    const campaign::SitePos rim = campaign::site(campaign::Site::Volcano), panel = campaign::site(campaign::Site::Panel);
    // O lugar mais perto da borda de onde o rover sai rodando.
    std::vector<Vec2> path;
    Vec2 from{};
    for (int r = 10; r <= 90 && path.size() < 20; r += 6)
        for (int i = 0; i < 12 && path.size() < 20; ++i) {
            const float a = 2.0f * kPi * (float)i / 12.0f;
            from = {(float)rim.x + std::round((float)r * std::cos(a)), (float)rim.z + std::round((float)r * std::sin(a))};
            if (std::hypot(from.x - (float)panel.x, from.y - (float)panel.z) > std::hypot((float)(rim.x - panel.x), (float)(rim.z - panel.z)) + 20.0f) continue;
            path = motorista::plan(from, {(float)panel.x, (float)panel.z});
            // O berco do nucleo e' solido e `plan` nao o conhece.
            if (std::any_of(path.begin(), path.end(), [&](Vec2 p) { return std::hypot(p.x - (float)rim.x, p.y - (float)rim.z) < 6.0f; })) path.clear();
        }
    REQUIRE(path.size() >= 20);
    const Vec2 way = vec2_sub(path[6], path[0]);
    rover::place_at(from.x, from.y, std::atan2(way.x, way.y) * 180.0f / kPi);
    campaign::jump_to(10, 2);
    campaign::apply(campaign::Effect::TakeCore, campaign::Site::Volcano);
    beside_rover();
    REQUIRE(rover::enter());
    path.resize(std::min<size_t>(path.size(), 330));
    const motorista::Trip trip = motorista::follow(path, 120.0f, [] { frame(); return true; });
    const Vec3 at = rover::state().pose.position;
    std::printf("      parado a %.0f m da borda; %.0f m em %.0f s, casco %.0f\n", std::hypot(from.x - (float)rim.x, from.y - (float)rim.z), trip.length, trip.seconds, trip.hull);
    CHECK(trip.arrived);
    CHECK_GE(std::hypot(at.x - (float)rim.x, at.z - (float)rim.z), 200.0f);
    CHECK_GE(trip.hull, 30.0f);
    CHECK(campaign::has(campaign::kThermalSuit));
}

TEST(rover, salvar_e_carregar_dirigindo_ou_a_pe) {
    start_plain();
    board(420.0f, 200.0f, 65.0f);
    simulate_key(KEY_W, true);
    frames(4.0f);
    release();
    frames(5.0f);
    press(KEY_L);
    rover::damage(20.0f);
    const rover::Saved before = rover::state();
    const std::string path = test_data_dir() + "rover.tf3d";
    REQUIRE(save_game(path.c_str()));
    rover::place_at(100.0f, 100.0f, 0.0f);
    rover::set_battery(3.0f);
    REQUIRE(load_game(path.c_str()));
    CHECK(!rover::driving());
    const rover::Saved& after = rover::state();
    CHECK(after.placed);
    CHECK_EQ(after.pose.position.x, before.pose.position.x);
    CHECK_EQ(after.pose.rotation.y, before.pose.rotation.y);
    CHECK_EQ(after.battery, before.battery);
    CHECK_EQ(after.hull, before.hull);
    CHECK_EQ(after.lights, before.lights);
    frames(2.0f);
    CHECK_LE(vec3_length(vec3_sub(rover::state().pose.position, before.pose.position)), 0.10f);
    CHECK_EQ(rover::state().hull, before.hull);             // pousar de novo nao machuca
    CHECK_GE(off_hull(g_player.pos), 0.3f);                 // salvou ao volante, acorda ao lado
    CHECK_LE(off_hull(g_player.pos), 3.0f);

    // Save v13 de antes do rover: sem o bloco, ele aparece novo na vaga.
    std::ifstream in(path, std::ios::binary);
    std::string bytes(std::istreambuf_iterator<char>(in), {});
    in.close();
    bytes.resize(bytes.size() - kSaveTrailerSize);
    const size_t at = bytes.rfind("ROVR");
    REQUIRE(at != std::string::npos);
    uint32_t size = 0;
    std::memcpy(&size, bytes.data() + at + 4, 4);
    bytes.erase(at, 8 + size);
    SaveWriter whole;
    whole.bytes = bytes;
    whole.finish();
    const std::string old = test_data_dir() + "sem_rover.tf3d";
    std::ofstream(old, std::ios::binary) << whole.bytes;
    REQUIRE(load_game(old.c_str()));
    CHECK(!rover::state().placed);
    frames(1.0f);
    CHECK(rover::state().placed);
    CHECK_NEAR(rover::state().battery, 100.0f, 0.01f);
    CHECK_LE(std::hypot(rover::state().pose.position.x - (float)g_base_x, rover::state().pose.position.z - (float)g_base_y), 100.0f);
}

TEST(rover, mesma_entrada_mesmo_resultado) {
    physics::Pose first;
    for (int time = 0; time < 2; ++time) {
        start_plain(8.0f);
        board(420.0f, 380.0f, 10.0f);
        simulate_key(KEY_W, true);
        frames(3.0f);
        simulate_key(KEY_A, true);
        frames(2.0f);
        simulate_key(KEY_A, false);
        frames(2.0f);
        release();
        const physics::Pose at = rover::state().pose;
        if (time == 0) first = at;
        else {
            CHECK(at.position.x == first.position.x && at.position.y == first.position.y && at.position.z == first.position.z);
            CHECK(at.rotation.x == first.rotation.x && at.rotation.y == first.rotation.y && at.rotation.w == first.rotation.w);
        }
    }
}

TEST(rover, custo_por_quadro) {
    start_plain(6.0f);
    board(420.0f, 330.0f, 0.0f);
    for (int i = 0; i < 40; ++i)
        loose::spawn((loose::Kind)(i % 3), {408.0f + 0.62f * (float)(i % 40), 0.25f * kPlainUnits, 345.0f + 2.2f * (float)(i % 7)}, 0.24f, (float)i);
    simulate_key(KEY_W, true);
    std::vector<double> samples;
    int most_awake = 0, most_built = 0;
    for (int i = 0; i < 480; ++i) {
        if (i % 60 == 30) physics::explosion({420.0f, 0.25f * kPlainUnits, 351.0f}, 14.0f, 300.0f);      // ninguem dorme
        const auto start = std::chrono::steady_clock::now();
        rover::update(*g_world, kDt, false);
        loose::update(*g_world, kDt);
        samples.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
        most_awake = std::max(most_awake, physics::stats().bodies_awake);
        if (i >= 60) most_built = std::max(most_built, physics::stats().blocks_built);
    }
    release();
    std::sort(samples.begin(), samples.end());
    std::printf("      fisica com rover e %d corpos acordados: mediana %.2f ms, p95 %.2f ms, pior %.2f ms\n", most_awake, samples[240], samples[456],
                samples.back());
    CHECK_GE(most_awake, 20);
    CHECK_LE(samples[240], 2.0);
    // O pior quadro e' o que monta relevo: contar blocos nao depende da carga da maquina.
    CHECK_LE(most_built, 1);
}

// ---- casco, ar e bateria ----

TEST(rover, sem_casco_o_golpe_chega_ao_jogador) {
    start_plain();
    board(420.0f, 200.0f, 0.0f);
    frames(1.0f);
    const auto blow = [] { creatures::hurt_player(20, g_player.pos.x, g_player.pos.y + 2.0f, "Bruto", 4.0f); };
    blow();
    CHECK_EQ(g_player.hp, 100);
    CHECK_LE(rover::state().hull, 90.0f);
    CHECK(!announced("sem casco"));
    rover::damage(1000.0f);
    CHECK(announced("sem casco"));
    blow();
    CHECK_LE(g_player.hp, 95);
    CHECK_EQ(rover::state().hull, 0.0f);

    // Anda devagar e passa pela criatura sem ferir.
    g_creatures.clear();
    g_creatures.push_back(make_creature(EnemyType::Crawler, 420.0f, 206.0f));
    g_creatures.back().stun = 60.0f;
    const int full = g_creatures.back().hp;
    simulate_key(KEY_W, true);
    frames(6.0f);
    const float kmh = 3.6f * rover::speed();
    release();
    CHECK_GE(rover::state().pose.position.z, 210.0f);
    CHECK(kmh > 3.0f && kmh < 22.0f);
    REQUIRE(!g_creatures.empty());
    CHECK_EQ(g_creatures.front().hp, full);
    g_creatures.clear();

    // Remendado, volta a proteger.
    g_inventory.fill(99);
    press(KEY_F);
    CHECK_GE(rover::state().hull, 20.0f);
    const int hp = g_player.hp;
    blow();
    CHECK_EQ(g_player.hp, hp);
}

TEST(rover, atropelo_nao_e_cobrado_de_novo_como_batida) {
    start_plain();
    board(420.0f, 100.0f, 0.0f);
    simulate_key(KEY_W, true);
    frames(7.0f);
    REQUIRE(rover::speed() > 9.0f);
    const float ahead = rover::state().pose.position.z + 5.0f;
    g_creatures.clear();
    for (const float side : {-0.6f, 0.0f, 0.6f}) {
        g_creatures.push_back(make_creature(EnemyType::Alpha, 420.0f + side, ahead));
        g_creatures.back().stun = 60.0f;
    }
    const float before = rover::speed();
    float after = before;
    for (int i = 0; i < 120 && rover::state().hull >= 100.0f; ++i) frame();
    for (int i = 0; i < 6; ++i) {
        frame();
        after = std::min(after, rover::speed());
    }
    release();
    CHECK_LE(after, 0.7f * before);
    CHECK_LE(rover::state().hull, 99.0f);
    CHECK_GE(rover::state().hull, 100.0f - 12.0f * campaign::difficulty().damage - 0.01f);
}

TEST(rover, ar_da_cabine_depende_da_bateria) {
    start_plain();
    board(420.0f, 330.0f, 0.0f);
    g_player_oxygen = 0.0f;                 // entrou sufocando
    g_suit_integrity = 80.0f;
    frames(20.0f);
    CHECK_NEAR(g_player_oxygen, 20.0f * rover::kAirRefill, 0.2f);
    CHECK_EQ(g_player.hp, 100);
    CHECK_EQ(g_suit_integrity, 80.0f);
    CHECK(!announced("Sem oxigênio"));
    CHECK(!announced("sem bateria"));

    rover::set_battery(0.0f);
    frames(1.0f);
    CHECK(announced("sem bateria"));
    g_player_oxygen = 50.0f;
    frames(10.0f);                          // de dia: o sol pinga carga, e isso nao pode ligar o ar
    CHECK_LE(g_player_oxygen, 49.5f);
    CHECK_LE(g_suit_integrity, 79.9f);
    g_player_oxygen = 0.0f;
    frames(18.0f);
    CHECK_LE(g_player.hp, 95);

    rover::set_battery(50.0f);
    g_player_oxygen = 50.0f;
    frames(2.0f);
    CHECK_GE(g_player_oxygen, 50.5f);
}

// ---- relevo por quadro ----

TEST(rover, relevo_montado_um_bloco_por_quadro) {
    start_plain();
    board(460.0f, 60.0f, -20.0f);
    frames(1.0f);
    simulate_key(KEY_W, true);
    int most = 0, total = 0;
    float lowest = 9.0f, fastest = 0.0f;
    for (int i = 0; i < 1500; ++i) {
        if (i % 20 == 0) {                  // escavacao na emenda dos blocos ao lado
            const Vec3 at = rover::state().pose.position;
            const int tx = 16 * (int)std::lround(at.x / 16.0f) + 5, tz = 16 * (int)std::lround(at.z / 16.0f);
            if (std::fabs((float)tx - at.x) > 4.0f) g_world->set_height(tx, tz, (int16_t)(g_world->height_at(tx, tz) - 1));
        }
        g_player.hp = 100;
        frame();
        const Vec3 at = rover::state().pose.position;
        most = std::max(most, physics::stats().blocks_built);
        total += physics::stats().blocks_built;
        lowest = std::min(lowest, at.y - terrain_surface_y(*g_world, at.x, at.z));
        fastest = std::max(fastest, rover::speed());
    }
    release();
    CHECK_GE(fastest, 9.0f);
    CHECK_GE(total, 30);
    CHECK_LE(most, 1);
    CHECK_GE(lowest, 0.4f);
}

TEST(rover, quadros_de_duracao_variavel) {
    start_plain();
    board(460.0f, 60.0f, -20.0f);
    frames(1.0f);
    simulate_key(KEY_W, true);
    constexpr float kLengths[] = {1.0f / 144.0f, 1.0f / 30.0f, 1.0f / 60.0f, 1.0f / 12.0f, 1.0f / 240.0f, 1.0f / 20.0f};
    float seconds = 0.0f, lowest = 9.0f, fastest = 0.0f;
    int most = 0;
    for (int i = 0; seconds < 15.0f; ++i) {
        const float dt = kLengths[i % 6];
        game_clock_advance();
        update_game(dt);
        seconds += dt;
        const Vec3 at = rover::state().pose.position;
        lowest = std::min(lowest, at.y - terrain_surface_y(*g_world, at.x, at.z));
        fastest = std::max(fastest, rover::speed());
        most = std::max(most, physics::stats().blocks_built);
    }
    release();
    CHECK(rover::driving());
    CHECK(fastest > 9.0f && fastest < 16.0f);
    CHECK_GE(lowest, 0.4f);
    CHECK_LE(most, 1);
    CHECK_NEAR(rover::state().hull, 100.0f, 0.01f);
}

// ---- save estragado ----

TEST(rover, bloco_estragado_do_save_nao_poe_o_rover_num_lugar_impossivel) {
    start_plain();
    rover::place_at(420.0f, 200.0f, 30.0f);
    frames(1.0f);
    const rover::Saved good = rover::state();
    const auto bytes_of = [](const rover::Saved& s) {
        SaveWriter out;
        out.put((uint8_t)s.placed);
        for (const float v : {s.pose.position.x, s.pose.position.y, s.pose.position.z, s.pose.rotation.x, s.pose.rotation.y, s.pose.rotation.z,
                              s.pose.rotation.w, s.battery, s.hull}) out.put(v);
        out.put((uint8_t)s.lights);
        return out.bytes;
    };
    const auto accepts = [](const std::string& bytes) {
        SaveReader in(bytes.data(), bytes.size());
        rover::reset();
        rover::restore(rover::read(in));
        return rover::state().placed;
    };
    CHECK(accepts(bytes_of(good)));
    CHECK_EQ(rover::state().pose.position.x, good.pose.position.x);
    CHECK(accepts(bytes_of(good) + std::string(24, '\x7F')));       // de uma versao com mais campos
    CHECK_EQ(rover::state().hull, good.hull);

    const std::string whole = bytes_of(good);
    for (const size_t size : {(size_t)0, (size_t)1, (size_t)13, whole.size() - 1}) {
        CASE("cortado em " << size);
        CHECK(!accepts(whole.substr(0, size)));
    }
    const float nan = std::nanf("");
    struct Bad { const char* what; float x, y, z, turn_scale; };
    const float y = good.pose.position.y;
    for (const Bad& bad : {Bad{"x NaN", nan, y, 200.0f, 1.0f}, {"y NaN", 420.0f, nan, 200.0f, 1.0f}, {"a oeste do mapa", -40.0f, y, 200.0f, 1.0f},
                           {"ao sul do mapa", 420.0f, y, 700.0f, 1.0f}, {"no ceu", 420.0f, 5000.0f, 200.0f, 1.0f}, {"no fundo", 420.0f, -900.0f, 200.0f, 1.0f},
                           {"rotacao grande", 420.0f, y, 200.0f, 3.0f}, {"rotacao pequena", 420.0f, y, 200.0f, 0.9f}, {"rotacao NaN", 420.0f, y, 200.0f, nan}}) {
        CASE(bad.what);
        rover::Saved s = good;
        s.pose.position = {bad.x, bad.y, bad.z};
        for (float* part : {&s.pose.rotation.x, &s.pose.rotation.y, &s.pose.rotation.z, &s.pose.rotation.w}) *part *= bad.turn_scale;
        CHECK(!accepts(bytes_of(s)));
        frames(0.5f);
        CHECK(rover::state().placed);       // novo, na vaga
        CHECK_LE(std::hypot(rover::state().pose.position.x - (float)g_base_x, rover::state().pose.position.z - (float)g_base_y), 100.0f);
    }
}

// ---- sair, desvirar, obra em cima ----

TEST(rover, sai_longe_do_degrau_da_agua_e_dos_objetos) {
    start_plain();
    constexpr float kFloor = 0.25f * kPlainUnits;
    const auto step_out_at = [](float x, float z) {
        board(x, z, 0.0f);
        frames(1.0f);
        rover::leave();
        frame();
        CHECK(!rover::driving());
        CHECK_GE(off_hull(g_player.pos), 0.3f);
    };
    for (int z = 180; z <= 220; ++z)
        for (int x = 422; x <= 432; ++x) g_world->set_height(x, z, (int16_t)(kPlainUnits - 4));
    step_out_at(420.0f, 200.0f);
    CHECK_NEAR(g_player.pos_y, kFloor, 0.6f);

    for (int z = 280; z <= 320; ++z)
        for (int x = 421; x <= 432; ++x) g_world->set_ground(x, z, Block::Water);
    step_out_at(420.0f, 300.0f);
    float level = 0.0f;
    const bool wet = terrain_water_level(*g_world, g_player.pos.x, g_player.pos.y, level);
    CHECK(!wet || level - terrain_surface_y(*g_world, g_player.pos.x, g_player.pos.y) < 0.36f);

    campaign::start_new_game();
    campaign::jump_to(4, 0);
    const campaign::SitePos cargo = campaign::site(campaign::Site::Cargo);
    REQUIRE(cargo.valid());
    step_out_at((float)cargo.x - 2.6f, (float)cargo.z);
    CHECK_GE(std::hypot(g_player.pos.x - (float)cargo.x, g_player.pos.y - (float)cargo.z), 1.4f);
}

TEST(rover, R_nao_atravessa_parede_nem_sobe_plato) {
    for (const bool wall : {true, false}) {
        CASE((wall ? "parede" : "plato"));
        start_plain();
        // A oeste nao ha' onde caber; a leste sim, do outro lado.
        for (int z = 150; z <= 250; ++z)
            for (int x = 370; x <= 460; ++x) {
                if (x == 422 && wall) g_world->stack_push(x, z, Block::Stone), g_world->stack_push(x, z, Block::Stone);
                else if (x >= 422 && !wall) g_world->set_height(x, z, (int16_t)(kPlainUnits + 16));
                else if (x < 422 && x % 2 == 0 && z % 2 == 0 && std::hypot((float)(x - 419), (float)(z - 200)) > 2.6f) g_world->stack_push(x, z, Block::Stone);
            }
        board(419.0f, 200.0f, 0.0f);
        frames(1.0f);
        g_world->stack_push(419, 203, Block::Stone);        // e aqui tambem deixa de caber
        g_world->stack_push(419, 197, Block::Stone);
        g_world->stack_push(417, 200, Block::Stone);
        g_world->stack_push(418, 201, Block::Stone);
        frames(1.0f);
        press(KEY_R);
        frames(1.0f);
        CHECK_LE(rover::state().pose.position.x, 421.5f);
        CHECK_LE(rover::state().pose.position.y, 0.25f * kPlainUnits + 2.5f);
        CHECK(announced("Aperte H"));
    }
}

TEST(rover, R_tira_o_rover_da_agua_funda) {
    start_plain();
    for (int z = 190; z <= 210; ++z)
        for (int x = 410; x <= 430; ++x) g_world->set_ground(x, z, Block::Water);
    board(420.0f, 200.0f, 0.0f);
    frames(1.0f);
    press(KEY_R);
    frames(1.0f);
    const Vec3 at = rover::state().pose.position;
    float level = 0.0f;
    CHECK(!terrain_water_level(*g_world, at.x, at.z, level) || level - terrain_surface_y(*g_world, at.x, at.z) < 0.4f);
    CHECK(rover::driving());
}

TEST(rover, obra_que_termina_em_cima_dele_o_poe_de_lado) {
    start_plain();
    REQUIRE(!g_build_slots.empty());
    const BuildSlotInfo slot = g_build_slots.front();
    rover::place_at((float)slot.x, (float)slot.y, 0.0f);
    frames(2.0f);
    const float hull = rover::state().hull;
    g_base_energy = 100.0f;
    g_construction_queue.push_back({Block::Habitat, 0, 0.02f, 10.0f, true});
    float fastest = 0.0f;
    for (int i = 0; i < 180; ++i) {
        const Vec3 last = rover::state().pose.position;
        frame();
        if (i > 10) fastest = std::max(fastest, vec3_length(vec3_sub(rover::state().pose.position, last)) / kDt);
    }
    REQUIRE(object_block_at(*g_world, slot.x, slot.y) == Block::Habitat);
    CHECK_GE(off_hull({(float)slot.x, (float)slot.y}), 0.3f);
    CHECK_GE(up_y(), 0.95f);
    CHECK_LE(fastest, 1.5f);
    CHECK_NEAR(rover::state().hull, hull, 0.01f);
}

// ---- objetos da campanha ----

namespace {

using campaign::Site;

// Planicie com a historia nesta missao e um lugar so', onde o teste quiser.
void start_story_at(int mission, Site where, int x, int z) {
    start_plain();
    campaign::start_new_game();
    campaign::jump_to(mission, 0);
    campaign::g_progress.sites[(size_t)where] = {(int16_t)x, (int16_t)z};
}

// Da lataria ao objeto mais perto; negativo = dentro dele.
float gap_to_objects() {
    float gap = 1e9f;
    for (const campaign::Obstacle& o : campaign::obstacles()) gap = std::min(gap, off_hull({o.x, o.z}) - o.radius);
    return gap;
}

}  // namespace

TEST(rover, R_solta_quem_esta_encostado_num_objeto_da_campanha) {
    for (const Site where : {Site::Cargo, Site::Vesper, Site::Ruins, Site::Fissure1}) {
        start_story_at(6, where, 420, 200);
        const std::vector<campaign::Obstacle> all = campaign::obstacles();
        for (const campaign::Obstacle& o : all) {
            if (std::hypot(o.x - 420.0f, o.z - 200.0f) > 16.0f) continue;
            for (const float side : {-1.0f, 1.0f}) {
                CASE(campaign::site_name(where) << " objeto em " << o.x << "," << o.z << " lado " << side);
                rover::place_at(o.x + side * (o.radius + rover::kHalfWidth + 0.04f), o.z, 0.0f);
                if (gap_to_objects() < 0.0f) continue;          // deste lado ha' outro objeto
                REQUIRE(rover::enter());
                frames(0.2f);
                const Vec3 before = rover::state().pose.position;
                press(KEY_R);
                frames(1.0f);
                CHECK(rover::driving());
                CHECK_GE(gap_to_objects(), 0.25f);
                const Vec3 after = rover::state().pose.position;
                CHECK_LE(std::hypot(after.x - before.x, after.z - before.z), 12.0f);
                for (int i = 0; i < 180; ++i) frame();          // o R tem espera
                rover::leave();
            }
        }
    }
}

// O R nao serve para passar para o outro lado do objeto.
TEST(rover, R_nao_atravessa_objeto_da_campanha) {
    start_story_at(4, Site::Cargo, 420, 200);
    // So' cabe do outro lado: pedras em volta, menos a leste da capsula.
    for (int z = 170; z <= 230; ++z)
        for (int x = 386; x <= 420; ++x)
            if (x % 2 == 0 && z % 2 == 0 && std::hypot((float)(x - 417), (float)(z - 200)) > 3.2f) g_world->stack_push(x, z, Block::Stone);
    board(417.6f, 200.0f, 0.0f);
    frames(0.5f);
    for (const int z : {197, 198, 202, 203}) g_world->stack_push(417, z, Block::Stone);
    press(KEY_R);
    frames(0.5f);
    const Vec3 at = rover::state().pose.position;
    // Por norte e sul da capsula o caminho e' livre; reto por dentro dela, nao.
    const float t = std::clamp((420.0f - 417.6f) / std::max(at.x - 417.6f, 0.01f), 0.0f, 1.0f);
    if (at.x > 420.0f) CHECK_GE(std::fabs(at.z - 200.0f) * t, 1.0f);
}

TEST(rover, obra_nova_nao_o_empurra_para_dentro_de_objeto) {
    start_story_at(4, Site::Cargo, 40, 40);
    REQUIRE(!g_build_slots.empty());
    const BuildSlotInfo slot = g_build_slots.front();
    const auto finish_work = [&] {
        g_world->set(slot.x, slot.y, Block::Air);
        rebuild_modules_from_world();
        rover::place_at((float)slot.x, (float)slot.y, 0.0f);
        frames(1.0f);
        g_base_energy = 100.0f;
        g_construction_queue.push_back({Block::Habitat, 0, 0.02f, 10.0f, true});
        // Olha assim que ele muda de lugar: depois a fisica ja' o teria expulsado de dentro do objeto.
        for (int i = 0; i < 60 && off_hull({(float)slot.x, (float)slot.y}) <= 0.0f; ++i) frame();
        REQUIRE(object_block_at(*g_world, slot.x, slot.y) == Block::Habitat);
        CHECK_GE(off_hull({(float)slot.x, (float)slot.y}), 0.3f);
        return rover::state().pose.position;
    };
    const Vec3 usual = finish_work();
    campaign::g_progress.sites[(size_t)Site::Cargo] = {(int16_t)std::lround(usual.x), (int16_t)std::lround(usual.z)};
    finish_work();
    CHECK_GE(gap_to_objects(), 0.2f);
}

TEST(rover, objeto_que_surge_em_cima_dele_o_poe_de_lado) {
    for (const bool at_wheel : {false, true}) {
        CASE((at_wheel ? "ao volante" : "estacionado"));
        start_story_at(5, Site::Cargo, 40, 40);
        const auto near_panel = [] {
            std::vector<campaign::Obstacle> out;
            const campaign::SitePos panel = campaign::site(Site::Panel);
            for (const campaign::Obstacle& o : campaign::obstacles())
                if (std::hypot(o.x - (float)panel.x, o.z - (float)panel.z) < 3.0f) out.push_back(o);
            return out;
        };
        const std::vector<campaign::Obstacle> before = near_panel();
        campaign::g_progress.mission = 6;
        const std::vector<campaign::Obstacle> after = near_panel();
        campaign::g_progress.mission = 5;
        REQUIRE(after.size() == before.size() + 1);
        const campaign::Obstacle detonator = after.back();
        const campaign::SitePos panel = campaign::site(Site::Panel);
        // Do lado de la' do detonador, sem encostar no painel.
        const float away = std::hypot(detonator.x - (float)panel.x, detonator.z - (float)panel.z);
        const Vec2 out{(detonator.x - (float)panel.x) / away, (detonator.z - (float)panel.z) / away};
        rover::place_at(detonator.x + 0.4f * out.x, detonator.z + 0.4f * out.y, 0.0f);
        if (at_wheel) REQUIRE(rover::enter());
        else stand_player_at(*g_world, detonator.x + 20.0f, detonator.z + 20.0f);
        frames(2.0f);
        REQUIRE(gap_to_objects() > 0.0f);
        const float hull = rover::state().hull;
        const Vec3 rest = rover::state().pose.position;
        campaign::jump_to(6, 0);
        float fastest = 0.0f;
        for (int i = 0; i < 120; ++i) {
            const Vec3 last = rover::state().pose.position;
            frame();
            if (i > 10) fastest = std::max(fastest, vec3_length(vec3_sub(rover::state().pose.position, last)) / kDt);
        }
        const Vec3 now = rover::state().pose.position;
        CHECK_GE(gap_to_objects(), 0.2f);
        CHECK_LE(std::hypot(now.x - rest.x, now.z - rest.z), 12.0f);
        CHECK_GE(up_y(), 0.95f);
        CHECK_LE(fastest, 1.5f);
        CHECK_NEAR(rover::state().hull, hull, 0.01f);
        CHECK_EQ(rover::driving(), at_wheel);
        if (!at_wheel) CHECK_GE(off_hull(g_player.pos), 0.5f);
        // Objeto que surge longe nao mexe com quem esta' parado.
        campaign::g_progress.sites[(size_t)Site::Cargo] = {420, 60};
        frames(1.0f);
        CHECK_LE(vec3_length(vec3_sub(rover::state().pose.position, now)), 0.1f);
    }
}

// O ninho derrubado fica mais estreito: o pilar do rover encolhe junto, sem barrar no ar.
TEST(rover, ninho_derrubado_nao_barra_no_ar) {
    start_story_at(9, Site::Nest, 420, 200);
    campaign::g_progress.flags |= campaign::kAct3Ready;
    const campaign::NestSpot spot = campaign::nest_spot(0);
    // De fora do anel para dentro, reto no ninho.
    const float away = std::hypot(spot.x - 420.0f, spot.z - 200.0f), dx = (spot.x - 420.0f) / away, dz = (spot.z - 200.0f) / away;
    const auto closest = [&] {
        rover::place_at(spot.x + 8.0f * dx, spot.z + 8.0f * dz, std::atan2(-dx, -dz) * 180.0f / kPi);
        beside_rover();
        REQUIRE(rover::enter());
        float near = off_hull({spot.x, spot.z});
        simulate_key(KEY_W, true);
        for (int i = 0; i < 60 * 3; ++i) {
            frame();
            near = std::min(near, off_hull({spot.x, spot.z}));
        }
        release();
        frames(1.0f);
        rover::leave();
        return near;
    };
    const float standing = closest();
    CHECK_GE(standing, 1.4f);                  // raio 1,8 menos a folga do contato
    campaign::g_progress.nests = 1u;
    frames(0.5f);
    CHECK_LE(closest(), standing - 0.4f);      // o raio cai para 1,2
}

// Jogo gravado quando ali ainda nao havia objeto nem chao aplainado.
TEST(rover, save_antigo_com_o_rover_onde_hoje_ha_objeto) {
    for (const int bump : {-20, 0, 24}) {
        CASE("chao " << bump << " passos acima do lugar");
        start_story_at(4, Site::Vesper, 420, 200);
        campaign::g_progress.flags &= ~(uint32_t)campaign::kGroundReady;
        campaign::Obstacle post{};
        campaign::g_progress.flags |= campaign::kGroundReady;
        for (const campaign::Obstacle& o : campaign::obstacles())
            if (std::hypot(o.x - 420.0f, o.z - 200.0f) < 10.0f && o.radius > post.radius) post = o;
        campaign::g_progress.flags &= ~(uint32_t)campaign::kGroundReady;
        REQUIRE(post.radius > 2.0f);
        for (int z = -8; z <= 8; ++z)
            for (int x = -8; x <= 8; ++x)
                if (const int tx = (int)post.x + x, tz = (int)post.z + z; std::hypot((float)(tx - 420), (float)(tz - 200)) > 1.5f)
                    g_world->set_height(tx, tz, (int16_t)(kPlainUnits + bump));
        rover::place_at(post.x, post.z, 0.0f);
        stand_player_at(*g_world, post.x + 4.0f, post.z);
        frames(1.0f);
        const float hull = rover::state().hull;
        const std::string path = test_data_dir() + "rover_antigo.tf3d";
        REQUIRE(save_game(path.c_str()));
        REQUIRE(load_game(path.c_str()));
        REQUIRE(campaign::has(campaign::kGroundReady));
        // O jogador fica no chao de agora, nem enterrado nem no ar.
        CHECK_NEAR(g_player.pos_y, terrain_rest_y(*g_world, g_player.pos.x, g_player.pos.y), 0.02f);
        CHECK(g_player.on_ground);
        frames(2.0f);
        const Vec3 at = rover::state().pose.position;
        CHECK_GE(gap_to_objects(), 0.2f);
        CHECK_NEAR(at.y - rover::kModelDrop, terrain_surface_y(*g_world, at.x, at.z), 0.4f);
        CHECK_GE(up_y(), 0.9f);
        CHECK_NEAR(rover::state().hull, hull, 0.01f);
        CHECK_GE(off_hull(g_player.pos), 0.3f);
    }
}

// Com o Guardiao de pe' e lutando, o rover o fere de verdade, para nele e nao vira.
TEST(rover, atropelar_o_guardiao_em_luta) {
    start_plain();
    stand_player_at(*g_world, 420.0f, 220.0f);
    REQUIRE(boss_spawn(420.0f, 200.0f));
    for (int i = 0; i < 60 * 12 && boss_state().stage != BossStage::Fighting; ++i) {
        g_player.hp = 100;
        frame();
    }
    REQUIRE(boss_state().stage == BossStage::Fighting);
    const auto boss = [] { return std::find_if(g_creatures.begin(), g_creatures.end(), [](const Creature& c) { return c.type == EnemyType::Guardian; }); };
    REQUIRE(boss() != g_creatures.end());
    const float from_x = boss()->x, from_z = boss()->z + 16.0f;
    board(from_x, from_z, 180.0f);
    const int life = boss()->hp;
    const float hull = rover::state().hull;
    float fastest = 0.0f, lowest_up = 1.0f;
    simulate_key(KEY_W, true);
    for (int i = 0; i < 60 * 6 && boss()->hp == life; ++i) {
        g_player.hp = 100;
        const float want = std::atan2(boss()->x - rover::state().pose.position.x, boss()->z - rover::state().pose.position.z) * 180.0f / kPi;
        const float bend = std::remainder(want - rover::heading(), 360.0f);
        simulate_key(KEY_A, bend > 4.0f);
        simulate_key(KEY_D, bend < -4.0f);
        fastest = std::max(fastest, rover::speed());
        frame();
    }
    release();
    const int dealt = life - boss()->hp;
    std::printf("      a %.0f km/h: tirou %d de %d, casco %.0f\n", 3.6f * fastest, dealt, life, rover::state().hull);
    CHECK(dealt > 2);
    CHECK_LE(dealt, life / 4);                  // atropelar ajuda, mas nao resolve a luta
    CHECK(rover::state().hull < hull);
    for (int i = 0; i < 60 * 2; ++i) {
        g_player.hp = 100;
        frame();
        lowest_up = std::min(lowest_up, up_y());
    }
    CHECK(rover::driving());
    CHECK_GE(lowest_up, 0.6f);
    CHECK(boss_state().stage == BossStage::Fighting);
}

// ---- H, morte e troca de mundo ----

TEST(rover, H_recusado_com_criatura_cacando_por_perto) {
    for (const bool at_wheel : {false, true}) {
        CASE((at_wheel ? "ao volante" : "a pe'"));
        start_plain();
        board(420.0f, 100.0f, 0.0f);
        frames(1.0f);
        if (!at_wheel) press(KEY_V);
        const auto hunter = [](float away) {
            g_creatures.clear();
            g_creatures.push_back(make_creature(EnemyType::Crawler, g_player.pos.x, g_player.pos.y + away));
            g_creatures.back().stun = 60.0f;
            g_creatures.back().hunting = true;
            frame();
        };
        const auto at_base = [] {
            int x = 0, z = 0;
            base_spawn_tile(x, z);
            return std::hypot(g_player.pos.x - (float)x, g_player.pos.y - (float)z) < 3.0f;
        };
        hunter(30.0f);
        press(KEY_H);
        CHECK(!at_base());
        CHECK_EQ(rover::driving(), at_wheel);
        CHECK(announced("caçando"));
        hunter(45.0f);
        press(KEY_H);
        CHECK(at_base());
        CHECK(!rover::driving());
        CHECK_GE(off_hull(g_player.pos), 0.3f);
        const Vec3 at = rover::state().pose.position;
        CHECK_EQ(std::hypot(at.x - (float)g_base_x, at.z - (float)g_base_y) < 100.0f, at_wheel);      // so' vem junto quem estava dirigindo
    }
}

TEST(rover, morrer_ao_volante_deixa_o_rover_la) {
    start_plain();
    board(420.0f, 100.0f, 0.0f);
    frames(1.0f);
    rover::damage(1000.0f);
    g_player.hp = 1;
    creatures::hurt_player(30, 420.0f, 104.0f, "Bruto", 4.0f);
    REQUIRE(g_state == GameState::Dead);
    respawn_player_at_base("resgate");
    g_state = GameState::Playing;
    frames(1.0f);
    CHECK(!rover::driving());
    CHECK(!ui::g_hud.rover.has_value());
    CHECK_NEAR(rover::state().pose.position.z, 100.0f, 2.0f);
    int x = 0, z = 0;
    base_spawn_tile(x, z);
    CHECK_LE(std::hypot(g_player.pos.x - (float)x, g_player.pos.y - (float)z), 3.0f);
    CHECK(g_player.hp > 0);
}

TEST(rover, trocar_de_mundo_ao_volante) {
    start_plain();
    board(420.0f, 100.0f, 0.0f);
    simulate_key(KEY_W, true);
    frames(4.0f);
    release();
    start_plain();
    CHECK(!rover::driving());
    CHECK(!rover::state().placed);
    const Vec2 born = g_player.pos;
    frames(1.0f);
    CHECK(!rover::driving());
    CHECK(rover::state().placed);
    CHECK_LE(std::hypot(rover::state().pose.position.x - (float)g_base_x, rover::state().pose.position.z - (float)g_base_y), 100.0f);
    CHECK_LE(vec2_length(vec2_sub(g_player.pos, born)), 0.1f);
    beside_rover();
    press(KEY_V);
    CHECK(rover::driving());
}
