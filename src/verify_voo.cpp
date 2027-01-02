#include "verify_voo.h"

#include "aim_camera.h"
#include "camera.h"
#include "game_state.h"
#include "input.h"
#include "inventory_crafting.h"
#include "player_physics.h"
#include "raylib_platform.h"
#include "terrain_surface.h"
#include "vehicle/rover.h"
#include "verify_places.h"
#include "world.h"

#include <cmath>

extern float g_day_time;
extern int g_base_x, g_base_y;

namespace {

void stand(const Spot& spot, float heading, float pitch, float distance) {
    g_day_time = kDayLength*0.42f;
    g_player.rotation = g_player.target_rotation = heading;
    teleport_player_to(spot.x, spot.z);
    g_camera.yaw = heading + 180.0f;
    g_camera.pitch = pitch;
    g_camera.distance = distance;
}

Spot open_ground(int radius) { return nearest_open_ground({g_base_x, g_base_y + 60}, radius); }

// ============= Câmera =============

// Do horizonte ao céu quase a pino, e a pino para baixo.
template <int kFrame> void prepare_sky() {
    constexpr float kPitches[] = {10.0f, -15.0f, -35.0f, -55.0f, -75.0f, 80.0f};
    stand(open_ground(7), 25.0f, kPitches[kFrame - 1], 4.8f);
}

// Meia volta em torno de quem está encostado num paredão.
template <int kFrame> void prepare_wall() {
    const Spot spot = open_ground(9);
    for (int dx = -7; dx <= 7; ++dx)
        for (int layer = 0; layer < 5; ++layer) g_world->stack_push(spot.x + dx, spot.z + 1, Block::Stone);
    stand(spot, 0.0f, 12.0f, 4.8f);
    g_camera.yaw = 180.0f - 36.0f*(float)(kFrame - 1);
}

// No fundo de um buraco de 4 m: três colunas de largura e, nas duas últimas, uma só.
template <int kFrame> void prepare_hole() {
    constexpr float kPitches[] = {-65.0f, -5.0f, 24.0f, 75.0f, -65.0f, 45.0f};
    const Spot spot = open_ground(9);
    const int half = kFrame <= 4 ? 1 : 0;
    const int floor = g_world->height_at(spot.x, spot.z) - 16;
    for (int dz = -half; dz <= half; ++dz)
        for (int dx = -half; dx <= half; ++dx) g_world->set_height(spot.x + dx, spot.z + dz, (int16_t)floor);
    stand(spot, 0.0f, kPitches[kFrame - 1], 4.8f);
}

// Encostado na base, ao lado da eclusa: virando-se até ficar de costas para ela, e dali olhando para cima e para baixo.
template <int kFrame> void prepare_base_wall() {
    constexpr struct { float yaw, pitch; } kViews[] = {{0.0f, 10.0f}, {-60.0f, 10.0f}, {-120.0f, 10.0f}, {-180.0f, 10.0f}, {-180.0f, -45.0f}, {-180.0f, 60.0f}};
    Spot spot{g_base_x + 7, g_base_y + 30};
    const float ground = terrain_support_y(*g_world, (float)spot.x, (float)spot.z);
    while (spot.z > g_base_y - 10 && terrain_support_y(*g_world, (float)spot.x, (float)(spot.z - 2)) < ground + 1.2f) --spot.z;
    stand(spot, kViews[kFrame - 1].yaw + 180.0f, kViews[kFrame - 1].pitch, 4.8f);
}

// Mirando e ao volante a vista vai aos mesmos extremos.
void prepare_aiming() {
    stand(open_ground(7), 25.0f, 10.0f, 4.8f);
    g_selected = Block::LaserPistol;
}
template <int kPitch> void aim_pitched() {
    simulate_mouse_button(MOUSE_BUTTON_RIGHT, true);
    if (aim_camera_active()) g_camera.pitch = (float)kPitch;
}

void prepare_wheel() {
    const Spot at = open_ground(10);
    rover::place_at((float)at.x, (float)at.z, 25.0f);
    stand({at.x + 2, at.z}, 25.0f, 10.0f, 9.0f);
    if (!rover::enter()) throw SceneError("o rover nao apareceu");
}
template <int kPitch> void drive_pitched() { g_camera.pitch = (float)kPitch; }

}  // namespace

void add_camera_scenes(std::vector<VerifyScene>& scenes) {
    const VerifyScene all[] = {
        {"cam_ceu_1",    "câmera: no horizonte",                               prepare_sky<1>},
        {"cam_ceu_2",    "câmera: começando a olhar para cima",                prepare_sky<2>},
        {"cam_ceu_3",    "câmera: escorregando para junto do ombro",           prepare_sky<3>},
        {"cam_ceu_4",    "câmera: céu, astronauta na beirada",                 prepare_sky<4>},
        {"cam_ceu_5",    "câmera: céu quase a pino, sem o astronauta na frente", prepare_sky<5>},
        {"cam_ceu_6",    "câmera: quase a pino para baixo",                    prepare_sky<6>},
        {"cam_parede_1", "câmera: de frente para o paredão",                   prepare_wall<1>},
        {"cam_parede_2", "câmera: paredão de lado",                            prepare_wall<2>},
        {"cam_parede_3", "câmera: paredão quase nas costas",                   prepare_wall<3>},
        {"cam_parede_4", "câmera: rente ao paredão",                           prepare_wall<4>},
        {"cam_parede_5", "câmera: apertada contra o paredão",                  prepare_wall<5>},
        {"cam_parede_6", "câmera: costas no paredão, por cima do ombro",       prepare_wall<6>},
        {"cam_buraco_1", "câmera: do fundo do buraco para o céu",              prepare_hole<1>},
        {"cam_buraco_2", "câmera: parede do buraco",                           prepare_hole<2>},
        {"cam_buraco_3", "câmera: buraco na inclinação de costume",            prepare_hole<3>},
        {"cam_buraco_4", "câmera: fundo do buraco visto de cima",              prepare_hole<4>},
        {"cam_buraco_5", "câmera: buraco de uma coluna, para o céu",           prepare_hole<5>},
        {"cam_buraco_6", "câmera: buraco de uma coluna, para baixo",           prepare_hole<6>},
        {"cam_base_1",   "câmera: de frente para a base",                      prepare_base_wall<1>},
        {"cam_base_2",   "câmera: base de lado",                               prepare_base_wall<2>},
        {"cam_base_3",   "câmera: base quase nas costas",                      prepare_base_wall<3>},
        {"cam_base_4",   "câmera: de costas para a base",                      prepare_base_wall<4>},
        {"cam_base_5",   "câmera: de costas para a base, olhando o céu",       prepare_base_wall<5>},
        {"cam_base_6",   "câmera: de costas para a base, olhando para baixo",  prepare_base_wall<6>},
        {"cam_mira_1",   "câmera: mirando para o alto",                        prepare_aiming, aim_pitched<-35>},
        {"cam_mira_2",   "câmera: mirando quase a pino",                       prepare_aiming, aim_pitched<-75>},
        {"cam_mira_3",   "câmera: mirando para os pés",                        prepare_aiming, aim_pitched<75>},
        {"cam_volante_1", "câmera: ao volante, olhando para o alto",           prepare_wheel, drive_pitched<-25>},
        {"cam_volante_2", "câmera: ao volante, quase a pino",                  prepare_wheel, drive_pitched<-75>},
        {"cam_volante_3", "câmera: ao volante, vista de cima",                 prepare_wheel, drive_pitched<80>},
    };
    scenes.insert(scenes.end(), std::begin(all), std::end(all));
}
