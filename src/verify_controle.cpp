#include "verify_controle.h"

#include "actions.h"
#include "blocks.h"
#include "camera.h"
#include "creatures.h"
#include "game_state.h"
#include "input.h"
#include "inventory_crafting.h"
#include "modules_building.h"
#include "player_physics.h"
#include "raylib_platform.h"
#include "save_load.h"
#include "session_state.h"
#include "ui/action_wheel.h"
#include "ui/menu_state.h"
#include "ui_menu.h"
#include "vehicle/rover.h"
#include "verify_places.h"
#include "world.h"
#include "world_slots.h"

#include <cmath>
#include <cstring>
#include <iterator>
#include <utility>

extern float g_day_time, g_suit_integrity, g_mine_progress;
extern int g_base_x, g_base_y;
extern GameSettings g_settings;

namespace {

constexpr const char* kXbox = "Xbox Controller";
constexpr const char* kPlayStation = "PS5 Controller";

// Ligado e em uso, com os analogicos soltos.
void take_pad(const char* name = kXbox) {
    simulate_pad(0, true, name);
    simulate_pad_axis(0, GAMEPAD_AXIS_LEFT_X, 1.0f);
    actions_update(0, 1.0f);
    simulate_pad_axis(0, GAMEPAD_AXIS_LEFT_X, 0.0f);
    take_pad_news();
}

// A mesma montagem de uma cena de teclado.
void as_in(const char* name) {
    for (const VerifyScene& scene : verify_scenes())
        if (std::strcmp(scene.name, name) == 0) return scene.prepare();
    throw SceneError(std::string("cena de base ausente: ") + name);
}
void with_pad(const char* name) {
    as_in(name);
    take_pad();
}

void prepare_lost() {
    with_pad("base_dia");
    simulate_pad(0, false);
}
void come_back() { if (g_state == GameState::Paused && !ui::g_menu.controle_voltou) simulate_pad(0, true, kXbox); }
// No decimo passo: o que ja' estava ligado no primeiro nao e' novidade.
void plug_in() {
    static int step = 0;
    SESSION_STATE(step);
    if (++step == 10) simulate_pad(0, true, kXbox);
}

void settings(int tab, int focus) {
    as_in("configuracoes");
    menu_preview_settings(tab, focus);
}
void prepare_settings_off() { settings(ui::kAbaControle, 0); }
void prepare_settings_pad() {
    settings(ui::kAbaControle, 5);
    take_pad();
}
void try_pad() {
    simulate_pad_axis(0, GAMEPAD_AXIS_LEFT_X, 0.10f);           // dentro da zona morta
    simulate_pad_axis(0, GAMEPAD_AXIS_RIGHT_X, 0.62f);
    simulate_pad_axis(0, GAMEPAD_AXIS_RIGHT_Y, -0.48f);
    simulate_pad_axis(0, GAMEPAD_AXIS_RIGHT_TRIGGER, 0.65f);
}
void buttons(int view, const char* name) {
    settings(ui::kAbaBotoes, 0);
    ui::g_menu.vista_botoes = view;
    take_pad(name);
}
void prepare_buttons() { buttons(0, kXbox); }
void prepare_buttons_play() { buttons(0, kPlayStation); }
void prepare_buttons_rover() { buttons(1, kXbox); }
void prepare_buttons_menus() { buttons(2, kXbox); }

// Botao apertado antes de a tela da cena entrar nao conta: o primeiro passo fica sem apertar nada.
bool on_screen() {
    static bool entered = false;
    SESSION_STATE(entered);
    return std::exchange(entered, true);
}
void hold_left() { if (on_screen()) simulate_pad_button(0, act_button(Act::OptionOne), true); }
void prepare_erase() {
    if (!save_game(world_slot_path(1).c_str())) throw SceneError("nao deu para salvar o mundo que a cena apaga");
    with_pad("menu_mundos");
}
void hold_y() { if (on_screen()) simulate_pad_button(0, act_button(Act::Erase), true); }
void hold_x() { if (on_screen()) simulate_pad_button(0, act_button(Act::Interact), true); }

// ---- Campo aberto, com o jogador de costas para a camera ----
Spot s_ahead;                   // a coluna tres metros 'a frente dele

void open_field(float pitch) {
    g_day_time = 0.42f*kDayLength;
    const Spot at = nearest_open_ground({g_base_x, g_base_y + 90}, 9);
    g_player.rotation = g_player.target_rotation = 0.0f;
    teleport_player_to(at.x, at.z);
    g_camera.yaw = 180.0f;
    g_camera.pitch = pitch;
    g_camera.distance = 4.8f;
    g_selected = Block::Stone;
    g_inventory[(int)Block::Stone] = 124;
    s_ahead = {at.x, at.z + 3};
}

void prepare_target() {
    open_field(20.0f);
    g_world->set(s_ahead.x, s_ahead.z, Block::Crystal);
    g_world->set(s_ahead.x - 2, s_ahead.z + 1, Block::Iron);
    take_pad();
}
void dig() { if (on_screen()) simulate_pad_axis(0, GAMEPAD_AXIS_RIGHT_TRIGGER, 1.0f); }
bool half_dug() { return g_mine_progress > 0.0f && g_player.is_mining; }

void prepare_place() {
    open_field(20.0f);
    take_pad();
}
void show_block() { if (on_screen()) simulate_pad_axis(0, GAMEPAD_AXIS_LEFT_TRIGGER, 1.0f); }
void prepare_no_room() {
    prepare_place();
    g_world->set(s_ahead.x, s_ahead.z, Block::Workshop);
}
void next_element() {
    static int step = 0;
    SESSION_STATE(step);
    simulate_pad_button(0, act_button(Act::NextElement), ++step % 20 < 3);
}

void prepare_aim() {
    as_in("pistola_mira");
    take_pad();
    g_settings.pad_aim_assist = 2;
}

// ---- Roda ----
void wheel(int sector) {
    if (!on_screen()) return;
    const float angle = (float)sector*45.0f*DEG2RAD;
    simulate_pad_button(0, act_button(Act::Wheel), true);
    simulate_pad_axis(0, GAMEPAD_AXIS_RIGHT_X, std::sin(angle));
    simulate_pad_axis(0, GAMEPAD_AXIS_RIGHT_Y, -std::cos(angle));
}
void wheel_repair() { wheel(0); }
void wheel_refine() { wheel(1); }
void wheel_rover() { wheel(7); }
bool wheel_open() { return ui::roda_setor() >= 0; }

void prepare_wheel(const char* name) {
    open_field(14.0f);
    g_suit_integrity = 78.0f;
    g_inventory[(int)Block::Metal] = g_inventory[(int)Block::Iron] = g_inventory[(int)Block::Components] = 20;
    take_pad(name);
}
void prepare_wheel_xbox() { prepare_wheel(kXbox); }
void prepare_wheel_play() { prepare_wheel(kPlayStation); }

// ---- Rover ----
void prepare_rover() {
    open_field(15.0f);
    const Spot at{s_ahead.x + 3, s_ahead.z};
    rover::place_at((float)at.x, (float)at.z, 200.0f);
    teleport_player_to(at.x - 2, at.z);
    if (!rover::enter()) throw SceneError("o rover nao apareceu");
    take_pad();
}
void prepare_first_drive() {
    g_onboarding.shown_rover = false;       // a dica de quem entra pela primeira vez
    prepare_rover();
}
void drive() {
    if (!on_screen()) return;
    simulate_pad_axis(0, GAMEPAD_AXIS_RIGHT_TRIGGER, 0.8f);
    simulate_pad_axis(0, GAMEPAD_AXIS_LEFT_X, 0.25f);
}
void prepare_rover_door() {
    open_field(15.0f);
    rover::place_at((float)s_ahead.x + 1.5f, (float)s_ahead.z - 1.0f, 200.0f);
    take_pad();
}

}  // namespace

void add_pad_scenes(std::vector<VerifyScene>& scenes) {
    const VerifyScene added[] = {
        {"ctl_titulo",          "titulo com os botoes do controle no rodape",                       [] { with_pad("menu_titulo"); }, nullptr, nullptr, 75, false},
        {"ctl_mundos",          "lista de mundos, foco e rodape do controle",                       [] { with_pad("menu_mundos"); }, nullptr, nullptr, 75, false},
        {"ctl_mundos_novo",     "novo mundo pelo controle",                                         [] { with_pad("menu_novo_mundo"); }, nullptr, nullptr, 75, false},
        {"ctl_pausa",           "pausa com o controle",                                             [] { with_pad("pausa"); }},
        {"ctl_pausa_confirmar", "pausa esperando confirmar a saida, com o botao A",                 [] { with_pad("pausa_confirmar"); }},
        {"ctl_morte",           "morte com o controle",                                             [] { with_pad("morte"); }, nullptr, nullptr, 90},
        {"ctl_desligado",       "a partida parada porque o controle se desligou",                   prepare_lost},
        {"ctl_devolta",         "o controle voltou",                                                prepare_lost, come_back},
        {"ctl_ligado",          "aviso de controle conectado, no jogo",                             [] { as_in("base_dia"); }, plug_in, nullptr, 45},
        {"ctl_ajustes",         "aba Controle com o teste ao vivo",                                 prepare_settings_pad, try_pad},
        {"ctl_ajustes_sem",     "aba Controle sem nenhum ligado",                                   prepare_settings_off},
        {"ctl_botoes",          "aba Botoes, a pe', Xbox",                                          prepare_buttons},
        {"ctl_botoes_play",     "aba Botoes, a pe', PlayStation",                                   prepare_buttons_play},
        {"ctl_botoes_rover",    "aba Botoes, no rover",                                             prepare_buttons_rover},
        {"ctl_botoes_menus",    "aba Botoes, nos menus",                                            prepare_buttons_menus},
        {"ctl_mapa",            "mapa com a mira no centro e os botoes",                            [] { with_pad("mapa_mundi"); }, nullptr, nullptr, 20},
        {"ctl_construcao",      "construcao com o controle",                                        [] { with_pad("menu_construcao"); }},
        {"ctl_escolha",         "escolha respondida com o direcional",                              [] { with_pad("hud_escolha"); }, hold_left, nullptr, 20},
        {"ctl_cena",            "cena com o botao de pular",                                        [] { with_pad("camp_acordar"); }, nullptr, nullptr, 330},
        {"ctl_dicas",           "painel da eclusa: segurar X",                                      [] { with_pad("camp_religar"); }, hold_x, nullptr, 30},
        {"ctl_alvo",            "anel e nome do que esta' no centro da tela",                       prepare_target},
        {"ctl_minerando",       "progresso da mineracao no centro",                                 prepare_target, dig, half_dug, 30},
        {"ctl_colocar",         "gatilho segurado: o bloco que vai ser colocado",                   prepare_place, show_block},
        {"ctl_naocabe",         "o mesmo, com o motivo de nao caber",                               prepare_no_room, show_block},
        {"ctl_elementos",       "barra de elementos trocada pelo direcional",                       prepare_place, next_element, nullptr, 50},
        {"ctl_mira",            "mira da pistola no gatilho, com a ajuda puxando para a criatura",  prepare_aim, show_block},
        {"ctl_roda",            "roda de acoes com custo",                                          prepare_wheel_xbox, wheel_repair, wheel_open, 45},
        {"ctl_roda_motivo",     "roda: o motivo de nao dar",                                        prepare_wheel_xbox, wheel_refine, wheel_open, 45},
        {"ctl_roda_play",       "roda com os simbolos da PlayStation",                              prepare_wheel_play, wheel_repair, wheel_open, 45},
        {"ctl_roda_rover",      "roda ao volante",                                                  prepare_rover, wheel_rover, wheel_open, 60},
        {"ctl_rover",           "painel do rover com os botoes",                                    prepare_first_drive, drive, nullptr, 120},
        {"ctl_rover_porta",     "dica de entrar no rover",                                          prepare_rover_door},
        // Por ultimo: o mundo salvo que ela apaga faria "Continuar" aparecer no titulo das outras.
        {"ctl_mundos_apagar",   "Y segurado: o anel de apagar enchendo",                            prepare_erase, hold_y, nullptr, 55, false},
    };
    scenes.insert(scenes.end(), std::begin(added), std::end(added));
}
