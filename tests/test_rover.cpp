// O rover: parado, na rampa, com o motorista automatico da base ate' a Aurora, no save e no custo por quadro.

#include "test_framework.h"

#include "campaign/campaign.h"
#include "campaign/campaign_state.h"
#include "creatures.h"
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
#include <queue>
#include <vector>

extern int g_base_x, g_base_y;
extern float g_player_oxygen, g_base_energy;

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

float up_y() { return physics::rotate(rover::state().pose.rotation, {0.0f, 1.0f, 0.0f}).y; }

// ---- motorista automatico ----

// Caminho por colunas em que o rover inteiro passa, do lugar dele ate' perto do alvo.
std::vector<Vec2> plan(Vec2 from, Vec2 to) {
    const World& w = *g_world;
    constexpr int kMargin = 260;
    const int x0 = std::max(4, (int)std::min(from.x, to.x) - kMargin), x1 = std::min(w.w - 5, (int)std::max(from.x, to.x) + kMargin);
    const int z0 = std::max(4, (int)std::min(from.y, to.y) - kMargin), z1 = std::min(w.h - 5, (int)std::max(from.y, to.y) + kMargin);
    const int nx = x1 - x0 + 1, nz = z1 - z0 + 1;
    std::vector<float> height((size_t)nx * nz);
    std::vector<uint8_t> blocked((size_t)nx * nz, 0);
    for (int z = 0; z < nz; ++z)
        for (int x = 0; x < nx; ++x) {
            height[(size_t)z * nx + x] = terrain_grid_y(w, 2 * (x0 + x), 2 * (z0 + z));
            float level = 0.0f;
            const int tx = x0 + x, tz = z0 + z;
            if (get_block_height(object_block_at(w, tx, tz)) + (float)w.stack_height_at(tx, tz) > 0.0f || w.get_ground(tx, tz) == Block::Lava ||
                terrain_water_level(w, (float)tx, (float)tz, level)) blocked[(size_t)z * nx + x] = 1;
        }
    // Custo de estar em cada coluna: longe de obstaculo e no plano sai barato.
    std::vector<float> cost((size_t)nx * nz, -1.0f);
    constexpr int kReach = 3;
    for (int z = kReach; z < nz - kReach; ++z)
        for (int x = kReach; x < nx - kReach; ++x) {
            float worst = 0.0f;
            bool shut = false;
            for (int dz = -kReach; dz <= kReach && !shut; ++dz)
                for (int dx = -kReach; dx <= kReach && !shut; ++dx) {
                    const size_t i = (size_t)(z + dz) * nx + (x + dx);
                    const float away = std::hypot((float)dx, (float)dz);
                    if (blocked[i] && away < 2.6f) shut = true;
                    if (away > 0.5f && away < 2.6f) worst = std::max(worst, std::fabs(height[i] - height[(size_t)z * nx + x]) / away);
                }
            if (!shut && worst < 0.55f) cost[(size_t)z * nx + x] = 1.0f + 14.0f * worst * worst;
        }
    const auto index = [&](Vec2 p) { return (size_t)((int)std::lround(p.y) - z0) * nx + ((int)std::lround(p.x) - x0); };
    std::vector<float> best((size_t)nx * nz, 1e30f);
    std::vector<int> parent((size_t)nx * nz, -1);
    std::priority_queue<std::pair<float, int>, std::vector<std::pair<float, int>>, std::greater<>> open;
    const size_t start = index(from);
    best[start] = 0.0f;
    open.push({0.0f, (int)start});
    int goal = -1;
    while (!open.empty()) {
        const auto [so_far, at] = open.top();
        open.pop();
        if (so_far > best[(size_t)at]) continue;
        const int x = at % nx, z = at / nx;
        if (std::hypot((float)(x + x0) - to.x, (float)(z + z0) - to.y) < 16.0f) {
            goal = at;
            break;
        }
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx) {
                if ((!dx && !dz) || x + dx < 0 || z + dz < 0 || x + dx >= nx || z + dz >= nz) continue;
                const size_t next = (size_t)(z + dz) * nx + (x + dx);
                if (cost[next] < 0.0f) continue;
                const float total = so_far + cost[next] * std::hypot((float)dx, (float)dz);
                if (total >= best[next]) continue;
                best[next] = total;
                parent[next] = at;
                open.push({total, (int)next});
            }
    }
    std::vector<Vec2> path;
    for (int at = goal; at >= 0; at = parent[(size_t)at]) path.push_back({(float)(at % nx + x0), (float)(at / nx + z0)});
    std::reverse(path.begin(), path.end());
    return path;
}

struct Trip { float seconds = 0.0f, top_speed = 0.0f, lowest_up = 1.0f, deepest = 0.0f, length = 0.0f, hull = 100.0f; int backed_up = 0; bool arrived = false; };

// W, A, S e D como um jogador: mira uns metros a frente no caminho e alivia na curva.
Trip follow(const std::vector<Vec2>& path, float limit) {
    Trip trip;
    for (size_t i = 1; i < path.size(); ++i) trip.length += vec2_length(vec2_sub(path[i], path[i - 1]));
    size_t at = 0;
    float stuck = 0.0f, backing = 0.0f;
    while (trip.seconds < limit) {
        const Vec3 p = rover::state().pose.position;
        const Vec2 here{p.x, p.z};
        for (size_t i = at; i < std::min(path.size(), at + 25); ++i)
            if (vec2_length(vec2_sub(path[i], here)) < vec2_length(vec2_sub(path[at], here))) at = i;
        if (at + 3 >= path.size()) {
            trip.arrived = true;
            break;
        }
        const float speed = rover::speed();
        const auto bend_to = [&](float ahead) {
            size_t i = at;
            for (float run = 0.0f; i + 1 < path.size() && run < ahead; ++i) run += vec2_length(vec2_sub(path[i + 1], path[i]));
            const Vec2 way = vec2_sub(path[i], here);
            return std::remainder(std::atan2(way.x, way.y) * 180.0f / kPi - rover::heading(), 360.0f);     // > 0: esquerda
        };
        const float bend = bend_to(4.0f + 0.5f * std::fabs(speed)), later = bend_to(16.0f);
        const float want = std::fabs(bend) > 50.0f ? 2.0f : std::max(std::fabs(bend), std::fabs(later)) > 22.0f ? 4.5f : 9.0f;
        backing = std::max(0.0f, backing - kDt);
        const bool back = backing > 0.0f;
        simulate_key(KEY_W, !back && speed < want);
        simulate_key(KEY_S, back || speed > want + 1.5f);
        simulate_key(KEY_A, back ? bend < -4.0f : bend > 4.0f);
        simulate_key(KEY_D, back ? bend > 4.0f : bend < -4.0f);
        g_player.hp = 100;
        frame();
        trip.seconds += kDt;
        trip.top_speed = std::max(trip.top_speed, speed);
        trip.lowest_up = std::min(trip.lowest_up, up_y());
        const Vec3 now = rover::state().pose.position;
        trip.deepest = std::max(trip.deepest, terrain_surface_y(*g_world, now.x, now.z) - (now.y - 0.30f));    // 0.30: barriga
        stuck = !back && std::fabs(speed) < 0.3f ? stuck + kDt : 0.0f;
        if (stuck > 2.0f) {
            stuck = 0.0f;
            backing = 1.8f;
            ++trip.backed_up;
        }
    }
    release();
    trip.hull = rover::state().hull;
    return trip;
}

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
    const std::vector<Vec2> path = plan({at.x, at.z}, {(float)aurora.x, (float)aurora.z});
    REQUIRE(path.size() > 20);
    const Trip trip = follow(path, 420.0f);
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
    CHECK_NEAR(g_player_oxygen, 60.0f, 0.01f);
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
    int most_awake = 0;
    for (int i = 0; i < 480; ++i) {
        if (i % 60 == 30) physics::explosion({420.0f, 0.25f * kPlainUnits, 351.0f}, 14.0f, 300.0f);      // ninguem dorme
        const auto start = std::chrono::steady_clock::now();
        rover::update(*g_world, kDt, false);
        loose::update(*g_world, kDt);
        samples.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
        most_awake = std::max(most_awake, physics::stats().bodies_awake);
    }
    release();
    std::sort(samples.begin(), samples.end());
    std::printf("      fisica com rover e %d corpos acordados: mediana %.2f ms, p95 %.2f ms, pior %.2f ms\n", most_awake, samples[240], samples[456],
                samples.back());
    CHECK_GE(most_awake, 20);
    CHECK_LE(samples[240], 2.0);
}
