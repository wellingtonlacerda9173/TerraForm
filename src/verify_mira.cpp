#include "verify_mira.h"

#include "actions.h"
#include "camera.h"
#include "creatures.h"
#include "game_state.h"
#include "input.h"
#include "inventory_crafting.h"
#include "player_physics.h"
#include "raylib_platform.h"
#include "session_state.h"
#include "target_focus.h"
#include "verify_places.h"
#include "world.h"

#include <cmath>
#include <iterator>

extern float g_day_time;
extern int g_base_x, g_base_y;

namespace {

struct Beast { EnemyType type; float ahead, right, turned; };   // metros a partir do jogador; 0 graus = de frente para ele

// Jogador de costas para a base, criaturas paradas à frente dele.
void stand_before(std::initializer_list<Beast> beasts, int pistol = 1) {
    const Spot at = nearest_open_ground({g_base_x, g_base_y + 90}, 9);
    g_day_time = 0.42f*kDayLength;
    g_player.rotation = g_player.target_rotation = 0.0f;
    teleport_player_to(at.x, at.z);
    g_camera.yaw = 180.0f;
    g_camera.pitch = 8.0f;
    g_camera.distance = 4.8f;
    g_inventory[(int)Block::LaserPistol] = pistol;
    g_selected = Block::LaserPistol;
    notify_player_respawned();                                  // elas ignoram o jogador e ficam na pose
    creatures_set_wild_spawns(false);
    g_creatures.clear();
    for (const Beast& beast : beasts) {
        Creature creature = make_creature(beast.type, g_player.pos.x - beast.right, g_player.pos.y + beast.ahead);
        creature.yaw = (beast.turned - 90.0f)*DEG2RAD;
        creature.wander_timer = 60.0f;
        g_creatures.push_back(creature);
    }
}

void take_pad() {
    simulate_pad(0, true);
    simulate_pad_axis(0, GAMEPAD_AXIS_LEFT_X, 1.0f);
    actions_update(0, 1.0f);
    simulate_pad_axis(0, GAMEPAD_AXIS_LEFT_X, 0.0f);
    take_pad_news();
}

// Quem usa o mouse aponta o cursor para perto da primeira criatura antes de mirar.
void point_near_first() {
    if (g_creatures.empty()) throw SceneError("a criatura da cena sumiu");
    const Creature& c = g_creatures.front();
    float x = 0.0f, y = 0.0f;
    if (world_to_screen({c.x + 0.8f, c.y + 1.2f, c.z}, GetScreenWidth(), GetScreenHeight(), x, y)) simulate_mouse_position(x, y);
}

void hold_aim() {
    if (uses_pad()) return simulate_pad_axis(0, GAMEPAD_AXIS_LEFT_TRIGGER, 1.0f);
    if (!input_mouse_captured()) point_near_first();
    simulate_mouse_button(MOUSE_BUTTON_RIGHT, true);
}

int s_step = 0;
SESSION_STATE(s_step);

// Com o alvo em foco, um safanão do mouse para a direita.
void swing_right() {
    hold_aim();
    const int t = ++s_step;
    simulate_mouse_motion(t >= 70 && t < 74 ? 120.0f : 0.0f, 0.0f);
}

// Ajuste fino com o mouse até o ponto fraco.
void settle_on_core() {
    hold_aim();
    const Creature& c = g_creatures.front();
    if (!target_focus_held() || !c.body.ready()) return;
    const Vector3 core = c.body.at(c.body.rig()->core).position;
    float x = 0.0f, y = 0.0f;
    if (!world_to_screen({core.x, core.y, core.z}, GetScreenWidth(), GetScreenHeight(), x, y)) return;
    simulate_mouse_motion(0.06f*(x - 0.5f*(float)GetScreenWidth()), 0.06f*(y - 0.5f*(float)GetScreenHeight()));
}
bool on_core() {
    const std::optional<FocusMark> mark = target_focus_mark();
    return mark && mark->weak;
}

void prepare_near() { stand_before({{EnemyType::Stalker, 7.0f, 2.0f, 20.0f}}); }
void prepare_far() { stand_before({{EnemyType::Brute, 30.0f, -5.0f, 40.0f}}); }
void prepare_two() { stand_before({{EnemyType::Stalker, 11.0f, -2.5f, 0.0f}, {EnemyType::Brute, 13.0f, 3.5f, -20.0f}}); }
void prepare_weak() { stand_before({{EnemyType::Brute, 8.0f, 1.0f, 180.0f}}); }

template <void (*kPrepare)()> void with_pad() {
    kPrepare();
    take_pad();
}

}  // namespace

void add_aim_scenes(std::vector<VerifyScene>& scenes) {
    const VerifyScene added[] = {
        {"mira_foco_perto",     "mirando com o mouse: a vista na criatura perto",                prepare_near, hold_aim},
        {"mira_foco_longe",     "mirando com o mouse: a vista na criatura longe",                prepare_far, hold_aim},
        {"mira_foco_dois",      "duas criaturas: em foco a mais perto da mira",                  prepare_two, hold_aim},
        {"mira_foco_troca",     "as mesmas duas, depois de um movimento forte para a direita",   prepare_two, swing_right, nullptr, 120},
        {"mira_foco_fraco",     "a mira no ponto fraco: a marca fecha e acende",                 prepare_weak, settle_on_core, on_core, 120},
        {"mira_foco_perto_ctl", "mirando com o controle: a vista na criatura perto",             with_pad<prepare_near>, hold_aim},
        {"mira_foco_longe_ctl", "mirando com o controle: a vista na criatura longe",             with_pad<prepare_far>, hold_aim},
        {"mira_foco_dois_ctl",  "duas criaturas, com o controle",                                with_pad<prepare_two>, hold_aim},
    };
    scenes.insert(scenes.end(), std::begin(added), std::end(added));
}
