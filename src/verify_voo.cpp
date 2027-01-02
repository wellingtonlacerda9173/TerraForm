#include "verify_voo.h"

#include "aim_camera.h"
#include "camera.h"
#include "game_state.h"
#include "input.h"
#include "inventory_crafting.h"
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

// ============= Voo =============
// Cada sequência é um roteiro de teclas a partir do passo kCalm, quando o terreno em volta já carregou; cada quadro para
// num passo do roteiro.
constexpr int kCalm = 45;
int s_step = 0;
SESSION_STATE(s_step);

void keys(bool up, int way) {       // way: 1 para a direita da tela, -1 para a esquerda
    simulate_key(KEY_SPACE, up);
    simulate_key(KEY_D, way > 0);
    simulate_key(KEY_A, way < 0);
    simulate_key(KEY_LEFT_SHIFT, way != 0);
}

// De lado para a câmera, com a base às costas dela, parado a `altitude` do chão.
void side_view(float altitude, float pitch, float distance) {
    stand(open_ground(9), 270.0f, pitch, distance);
    g_camera.yaw = 180.0f;
    g_player.pos_y += altitude;
    reset_player_physics_runtime(true);
}

template <int kStep> bool reached() { return s_step >= kCalm + kStep; }

void prepare_rise() { side_view(0.0f, 6.0f, 3.8f); }
void rise() {
    const int t = ++s_step - kCalm;
    keys(t >= 0 && t < 75, 0);
}

// Sustenta-se até o roteiro começar.
void prepare_ahead() { side_view(6.0f, 6.0f, 3.2f); }
void hover() { simulate_key(KEY_SPACE, g_player.vel_y < 0.3f); }
void fly_ahead() {
    const int t = ++s_step - kCalm;
    keys(false, t >= 0 ? 1 : 0);
    hover();
}
void prepare_ahead_behind() {
    prepare_ahead();
    g_camera.yaw = 90.0f;
}
void fly_ahead_behind() {
    const int t = ++s_step - kCalm;
    simulate_key(KEY_W, t >= 0);
    simulate_key(KEY_LEFT_SHIFT, t >= 0);
    hover();
}

// Cem passos para a frente, solta, e depois puxa para trás.
void fly_and_brake() {
    const int t = ++s_step - kCalm;
    keys(false, t < 0 ? 0 : (t < 100 ? 1 : (t < 130 ? 0 : -1)));
    hover();
}

void prepare_landing() { side_view(26.0f, 8.0f, 4.2f); }
void fall() {
    // Segura no ar até o terreno carregar, e então deixa cair.
    if (s_step < kCalm) hover();
    else simulate_key(KEY_SPACE, false);
    if (s_step < kCalm || g_physics.landing_dust_timer > 0.0f || g_player.landing_assist_active) ++s_step;
}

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

        {"voo_sobe_1",   "voo: pulou e o jato está pegando",                   prepare_rise, rise, reached<11>, 1},
        {"voo_sobe_2",   "voo: o empuxo vencendo o peso",                      prepare_rise, rise, reached<22>, 1},
        {"voo_sobe_3",   "voo: subindo a todo empuxo",                         prepare_rise, rise, reached<45>, 1},
        {"voo_sobe_4",   "voo: soltou e ainda sobe",                           prepare_rise, rise, reached<88>, 1},
        {"voo_sobe_5",   "voo: o alto do arco",                                prepare_rise, rise, reached<104>, 1},
        {"voo_sobe_6",   "voo: caindo",                                        prepare_rise, rise, reached<128>, 1},
        {"voo_frente_1", "voo: pairando",                                      prepare_ahead, fly_ahead, reached<-4>, 1},
        {"voo_frente_2", "voo: o tronco inclina, as pernas ficam",             prepare_ahead, fly_ahead, reached<8>, 1},
        {"voo_frente_3", "voo: inclinado, ganhando embalo",                    prepare_ahead, fly_ahead, reached<22>, 1},
        {"voo_frente_4", "voo: as pernas chegaram",                            prepare_ahead, fly_ahead, reached<45>, 1},
        {"voo_frente_5", "voo: velocidade de cruzeiro",                        prepare_ahead, fly_ahead, reached<100>, 1},
        {"voo_frente_6", "voo: cruzeiro visto de trás",                        prepare_ahead_behind, fly_ahead_behind, reached<100>, 1},
        {"voo_freia_1",  "voo: soltou a direção e segue no embalo",            prepare_ahead, fly_and_brake, reached<104>, 1},
        {"voo_freia_2",  "voo: o corpo se ajeita",                             prepare_ahead, fly_and_brake, reached<118>, 1},
        {"voo_freia_3",  "voo: puxa para trás",                                prepare_ahead, fly_and_brake, reached<138>, 1},
        {"voo_freia_4",  "voo: freando, as pernas passam à frente",            prepare_ahead, fly_and_brake, reached<150>, 1},
        {"voo_freia_5",  "voo: quase parado",                                  prepare_ahead, fly_and_brake, reached<168>, 1},
        {"voo_freia_6",  "voo: de volta para o outro lado",                    prepare_ahead, fly_and_brake, reached<200>, 1},
        {"voo_pouso_1",  "voo: caindo, o propulsor acaba de acender",          prepare_landing, fall, reached<2>, 1},
        {"voo_pouso_2",  "voo: freando com força",                             prepare_landing, fall, reached<9>, 1},
        {"voo_pouso_3",  "voo: a poeira abre antes de tocar o chão",           prepare_landing, fall, reached<18>, 1},
        {"voo_pouso_4",  "voo: tocou o chão",                                  prepare_landing, fall, reached<25>, 1},
        {"voo_pouso_5",  "voo: joelhos dobrando",                              prepare_landing, fall, reached<32>, 1},
        {"voo_pouso_6",  "voo: de pé outra vez",                               prepare_landing, fall, reached<60>, 1},
    };
    scenes.insert(scenes.end(), std::begin(all), std::end(all));
}
