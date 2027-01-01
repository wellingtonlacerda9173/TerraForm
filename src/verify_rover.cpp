#include "verify_rover.h"

#include "camera.h"
#include "creatures.h"
#include "game_state.h"
#include "input.h"
#include "loose_objects.h"
#include "modules_building.h"
#include "player_physics.h"
#include "raylib_platform.h"
#include "session_state.h"
#include "terrain_surface.h"
#include "vehicle/rover.h"
#include "verify_places.h"
#include "world.h"

#include <cmath>

extern float g_day_time;
extern int g_base_x, g_base_y;

namespace {

void hour(float phase) { g_day_time = phase*kDayLength; }

Spot open_field(int radius) { return nearest_open_ground({g_base_x, g_base_y + 120}, radius); }

// Ladeira lisa que sobe para +z.
Spot slope(float degrees) {
    const Spot middle = open_field(8);
    const int low = g_world->height_at(middle.x, middle.z);
    for (int dz = -20; dz <= 60; ++dz)
        for (int dx = -18; dx <= 18; ++dx) {
            const int x = middle.x + dx, z = middle.z + dz;
            if (!g_world->in_bounds(x, z)) continue;
            const float rise = std::tan(degrees*DEG2RAD)*(float)std::max(dz, 0)/kHeightScale;
            g_world->set(x, z, Block::Air);
            g_world->set_ground(x, z, Block::Dirt);
            g_world->set_height(x, z, (int16_t)(low + (int)std::lround(rise)));
        }
    return middle;
}

void on_foot(float x, float z, float heading, float pitch, float distance) {
    g_player.rotation = g_player.target_rotation = heading;
    teleport_player_to(world_to_tile(x), world_to_tile(z));
    g_camera.yaw = heading + 180.0f;
    g_camera.pitch = pitch;
    g_camera.distance = distance;
}

void board(Spot at, float heading) {
    rover::place_at((float)at.x, (float)at.z, heading);
    on_foot((float)at.x + 2.2f, (float)at.z, heading, 17.0f, 8.0f);
    if (!rover::enter()) throw SceneError("o rover nao apareceu");
}

// A camera do rover comeca atras dele; estas cenas giram em volta, como o mouse faria.
float s_orbit = 0.0f, s_pitch = 17.0f;
SESSION_STATE(s_orbit);
SESSION_STATE(s_pitch);
void aim_camera_around() {
    g_camera.yaw = rover::heading() + 180.0f + s_orbit;
    g_camera.pitch = s_pitch;
}

void prepare_parked() {
    hour(0.42f);
    const Spot at = open_field(7);
    rover::place_at((float)at.x, (float)at.z, 0.0f);
    on_foot((float)at.x + 3.0f, (float)at.z + 1.0f, 270.0f, 15.0f, 5.5f);
    g_camera.yaw = 55.0f;
}

void prepare_drive() {
    hour(0.40f);
    board(open_field(12), 20.0f);
    s_orbit = -38.0f;
    s_pitch = 13.0f;
}
void keep_driving() {
    simulate_key(KEY_W, true);
    aim_camera_around();
}
void keep_turning() {
    simulate_key(KEY_W, true);
    simulate_key(KEY_D, true);
    aim_camera_around();
}
bool fast_enough() { return rover::speed() > 7.0f; }

void prepare_climb() {
    hour(0.45f);
    Spot at = slope(20.0f);
    at.z -= 4;
    board(at, 0.0f);
    s_orbit = 75.0f;
    s_pitch = 8.0f;
}
bool half_way_up() {
    return terrain_surface_normal(*g_world, g_player.pos.x, g_player.pos.y).y < 0.96f && terrain_surface_normal(*g_world, g_player.pos.x, g_player.pos.y - 5.0f).y < 0.96f;
}

void prepare_night() {
    hour(0.02f);
    board(open_field(12), 200.0f);
    s_orbit = -20.0f;
}
void drive_slowly() {
    simulate_key(KEY_L, !rover::state().lights);
    simulate_key(KEY_W, rover::speed() < 4.0f);
    aim_camera_around();
}

void prepare_panel() {
    hour(0.5f);
    board(open_field(10), 180.0f);
    rover::set_battery(62.0f);
    s_pitch = 17.0f;
}

void prepare_parking() {
    hour(0.45f);
    const Vec3 at = rover::state().placed ? rover::state().pose.position : Vec3{(float)g_base_x + 6.0f, 0.0f, (float)g_base_y + 38.0f};
    on_foot(at.x - 5.0f, at.z + 7.0f, 160.0f, 16.0f, 7.0f);
}

void prepare_loose() {
    hour(0.44f);
    const Spot at = open_field(9);
    on_foot((float)at.x, (float)at.z - 3.0f, 0.0f, 16.0f, 6.0f);
    const auto drop = [&](loose::Kind kind, float dx, float dz, float up, float size, float turn) {
        const float x = (float)at.x + dx, z = (float)at.z + dz;
        loose::spawn(kind, {x, terrain_surface_y(*g_world, x, z) + up, z}, size, turn);
    };
    drop(loose::Kind::Crate, -1.6f, 1.5f, 0.0f, 0.34f, 0.3f);
    drop(loose::Kind::Crate, -0.7f, 1.7f, 0.0f, 0.30f, 1.1f);
    drop(loose::Kind::Crate, -1.2f, 1.6f, 0.62f, 0.27f, 0.7f);
    drop(loose::Kind::Debris, 1.4f, 1.2f, 0.0f, 0.42f, 0.8f);
    drop(loose::Kind::Debris, 2.4f, 2.4f, 0.0f, 0.34f, 2.0f);
    for (int i = 0; i < 7; ++i) drop(loose::Kind::Rock, -2.2f + 0.75f*(float)i, 0.2f + 0.35f*(float)(i % 3), 0.0f, 0.13f + 0.03f*(float)(i % 4), (float)i);
}

// O rover entrando na pilha de caixas.
void prepare_crash() {
    hour(0.44f);
    const Spot at = open_field(12);
    board({at.x, at.z - 9}, 0.0f);
    for (int i = 0; i < 9; ++i) {
        const float x = (float)at.x - 0.75f + 0.75f*(float)(i % 3), z = (float)at.z + 2.0f + 0.3f*(float)(i/3);
        loose::spawn(loose::Kind::Crate, {x, terrain_surface_y(*g_world, x, z) + 0.58f*(float)(i/3), z}, 0.34f, 0.0f);
    }
    s_orbit = 60.0f;
    s_pitch = 14.0f;
}
bool crates_flying() {
    int moving = 0;
    for (const loose::Object& o : loose::objects()) moving += vec3_length(physics::velocity(o.body)) > 2.0f;
    return moving >= 5;
}

}  // namespace

void add_rover_scenes(std::vector<VerifyScene>& scenes) {
    scenes.push_back({"rover_parado", "o rover parado, visto de fora, com o jogador ao lado e a tecla V", prepare_parked});
    scenes.push_back({"rover_vaga", "o rover na vaga da base", prepare_parking});
    scenes.push_back({"rover_andando", "o rover em curva, com poeira nas rodas", prepare_drive, keep_turning, fast_enough, 60});
    scenes.push_back({"rover_ladeira", "subindo uma rampa de 20 graus", prepare_climb, keep_driving, half_way_up, 30});
    scenes.push_back({"rover_noite", "de noite, com o farol aceso", prepare_night, drive_slowly, nullptr, 120});
    scenes.push_back({"rover_hud", "a camera de perseguicao e o painel do rover", prepare_panel, keep_driving, fast_enough, 60});
    scenes.push_back({"rover_caixas", "o rover atravessando uma pilha de caixas", prepare_crash, keep_driving, crates_flying, 20});
    scenes.push_back({"objetos_soltos", "caixas, destrocos e pedras pequenas no chao", prepare_loose});
}
