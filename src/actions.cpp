#include "actions.h"

#include "game_state.h"
#include "input.h"
#include "raylib_platform.h"
#include "session_state.h"

#include <array>

extern GameSettings g_settings;

namespace {

constexpr int kMouse = 1000;            // na coluna das teclas: kMouse + MOUSE_BUTTON_*

struct Binding {
    Act act;
    const char* name;                   // como a dica chama a tecla
    std::array<int, 2> keys;
    std::array<int, 2> buttons;         // no controle; o primeiro é o que a dica mostra
};

constexpr int A = GAMEPAD_BUTTON_RIGHT_FACE_DOWN, B = GAMEPAD_BUTTON_RIGHT_FACE_RIGHT, X = GAMEPAD_BUTTON_RIGHT_FACE_LEFT,
              Y = GAMEPAD_BUTTON_RIGHT_FACE_UP, LB = GAMEPAD_BUTTON_LEFT_TRIGGER_1, RB = GAMEPAD_BUTTON_RIGHT_TRIGGER_1,
              LT = GAMEPAD_BUTTON_LEFT_TRIGGER_2, RT = GAMEPAD_BUTTON_RIGHT_TRIGGER_2, L3 = GAMEPAD_BUTTON_LEFT_THUMB,
              R3 = GAMEPAD_BUTTON_RIGHT_THUMB, kView = GAMEPAD_BUTTON_MIDDLE_LEFT, kMenu = GAMEPAD_BUTTON_MIDDLE_RIGHT,
              kPadUp = GAMEPAD_BUTTON_LEFT_FACE_UP, kPadDown = GAMEPAD_BUTTON_LEFT_FACE_DOWN,
              kPadLeft = GAMEPAD_BUTTON_LEFT_FACE_LEFT, kPadRight = GAMEPAD_BUTTON_LEFT_FACE_RIGHT;

constexpr std::array<Binding, (size_t)Act::Count> kBindings = {{
    {Act::Run, "Shift", {KEY_LEFT_SHIFT, KEY_RIGHT_SHIFT}, {L3}},
    {Act::Jump, "Espaço", {KEY_SPACE}, {A}},
    {Act::Descend, "Ctrl", {KEY_LEFT_CONTROL, KEY_RIGHT_CONTROL}, {B}},
    {Act::Interact, "E", {KEY_E}, {X}},
    {Act::Use, "botão esquerdo", {kMouse + MOUSE_BUTTON_LEFT}, {RT}},
    {Act::UseKey, "E", {KEY_E}, {}},
    {Act::Aim, "botão direito", {kMouse + MOUSE_BUTTON_RIGHT}, {LT}},
    {Act::Place, "botão direito", {kMouse + MOUSE_BUTTON_RIGHT}, {}},   // no controle: Aim mostra, Use coloca
    {Act::SwapWeapon, "P", {KEY_P}, {RB}},
    {Act::PrevElement, "roda", {}, {kPadLeft}},
    {Act::NextElement, "roda", {}, {kPadRight}},
    {Act::EnterExit, "V", {KEY_V}, {Y}},
    {Act::Pulse, "Q", {KEY_Q}, {kPadUp}},
    {Act::Scanner, "T", {KEY_T}, {kPadDown}},
    {Act::Build, "B", {KEY_B, KEY_TAB}, {B}},
    {Act::Map, "M", {KEY_M}, {kView}},
    {Act::Wheel, "", {}, {LB}},
    {Act::Pause, "Esc", {KEY_ESCAPE}, {kMenu}},
    {Act::CameraRange, "roda", {}, {R3}},
    {Act::DialIn, "+", {KEY_EQUAL, KEY_KP_ADD}, {}},
    {Act::DialOut, "-", {KEY_MINUS, KEY_KP_SUBTRACT}, {}},

    {Act::RepairSuit, "F", {KEY_F}, {}},
    {Act::Refine, "G", {KEY_G}, {}},
    {Act::MakeParts, "N", {KEY_N}, {}},
    {Act::UpgradeModule, "R", {KEY_R}, {}},
    {Act::UpgradeWeapon, "U", {KEY_U}, {}},
    {Act::Recall, "H", {KEY_H}, {}},

    {Act::Handbrake, "Espaço", {KEY_SPACE}, {A}},
    {Act::Headlight, "L", {KEY_L}, {RB}},
    {Act::RightRover, "R", {KEY_R}, {}},
    {Act::RepairRover, "F", {KEY_F}, {}},

    // As setas apontam para as opções na tela; X e B, usados logo antes, confirmariam sem querer.
    {Act::OptionOne, "1", {KEY_ONE}, {kPadLeft}},
    {Act::OptionTwo, "2", {KEY_TWO}, {kPadRight}},
    {Act::SkipScene, "Espaço", {KEY_SPACE}, {A}},

    {Act::Up, "W", {KEY_W, KEY_UP}, {kPadUp, kLeftStickUp}},
    {Act::Down, "S", {KEY_S, KEY_DOWN}, {kPadDown, kLeftStickDown}},
    {Act::Left, "A", {KEY_A, KEY_LEFT}, {kPadLeft, kLeftStickLeft}},
    {Act::Right, "D", {KEY_D, KEY_RIGHT}, {kPadRight, kLeftStickRight}},
    {Act::Confirm, "Enter", {KEY_ENTER}, {A}},
    {Act::Back, "Esc", {KEY_ESCAPE}, {B}},
    {Act::TabLeft, "Q", {KEY_Q}, {LB}},
    {Act::TabRight, "E", {KEY_E}, {RB}},
    {Act::Erase, "Del", {KEY_DELETE}, {Y}},
    {Act::QuickSave, "F5", {KEY_F5}, {}},
    {Act::QuickLoad, "F9", {KEY_F9}, {}},

    {Act::MapMark, "botão esquerdo", {}, {A}},          // no mouse, o clique com a posição do cursor
    {Act::MapUnmark, "botão direito", {KEY_R}, {X}},
    {Act::MapClear, "C", {KEY_C}, {Y}},
    {Act::MapIn, "roda", {}, {RT}},
    {Act::MapOut, "roda", {}, {LT}},
    {Act::MapPrev, "", {}, {LB}},
    {Act::MapNext, "", {}, {RB}},
}};

constexpr bool in_order() {
    for (size_t i = 0; i < kBindings.size(); ++i)
        if ((size_t)kBindings[i].act != i) return false;
    return true;
}
static_assert(in_order(), "a tabela segue a ordem de Act");

const Binding& binding(Act act) { return kBindings[(size_t)act]; }

// O lugar de um jogador: o que lhe deram e o que ele está usando agora (nunca Auto).
struct Seat {
    Device assigned = Device::None;
    Device active = Device::None;
    Device latest = active;             // o último em que mexeu; passa a valer depois do descanso da troca
    float since_switch = 1.0f;          // segundos desde a última troca de aparelho
    bool running = false;               // o clique do analógico liga a corrida
    bool clicking = false;
};
std::array<Seat, kMaxPlayers> s_seats{Seat{Device::Auto, Device::Desk}, Seat{}};
SESSION_STATE(s_seats);

struct PadWatch {
    unsigned held = 0;                  // botões, gatilhos e direções do analógico esquerdo, um bit cada
    unsigned waiting = 0;               // já estavam apertados quando a tela trocou: ainda não contam
};
std::array<PadWatch, kPadCount> s_pads{};
SESSION_STATE(s_pads);

int s_screen = -1, s_news = 0;
unsigned s_lost = 0;                    // um bit por jogador que ficou sem o controle
bool s_focused = true;
int s_connected = -1;                   // um bit por controle no quadro anterior; -1 = ainda sem leitura
SESSION_STATE(s_focused);
SESSION_STATE(s_screen);
SESSION_STATE(s_lost);
SESSION_STATE(s_news);
SESSION_STATE(s_connected);

Device device_of_pad(int pad) { return (Device)((int)Device::Pad1 + pad); }
Seat& seat_of(int player) { return s_seats[(size_t)player]; }

// Preso a um controle que não está ligado.
bool orphan(const Seat& seat) {
    return seat.assigned >= Device::Pad1 && !pad_connected((int)seat.assigned - (int)Device::Pad1);
}

// Quem perde o controle fixo continua pelo teclado e mouse até ele voltar. Não toma o de quem já os usa, e com dois
// sem controle só o primeiro fica com eles.
bool hears_desk(const Seat& seat) {
    if (seat.assigned == Device::Auto || seat.assigned == Device::Desk) return true;
    if (!orphan(seat)) return false;
    for (const Seat& other : s_seats)
        if (other.assigned == Device::Desk) return false;
    for (const Seat& other : s_seats)
        if (orphan(other)) return &other == &seat;
    return false;
}

bool hears_pad(const Seat& seat, int pad) {
    return pad_connected(pad) && (seat.assigned == Device::Auto || seat.assigned == device_of_pad(pad));
}

Vec2 stick(int pad, int axis_x, int axis_y) { return {pad_axis(pad, axis_x), -pad_axis(pad, axis_y)}; }
Vec2 left_stick(int pad) { return stick(pad, GAMEPAD_AXIS_LEFT_X, GAMEPAD_AXIS_LEFT_Y); }
Vec2 right_stick(int pad) { return stick(pad, GAMEPAD_AXIS_RIGHT_X, GAMEPAD_AXIS_RIGHT_Y); }

// Na diagonal vale o eixo maior: um menu nunca anda para dois lados. Entrar pede mais inclinação que continuar, para
// a direção não piscar com o polegar parado na fronteira.
unsigned stick_direction(Vec2 tilt, unsigned before) {
    constexpr float kEnter = 0.55f, kStay = 0.35f;
    const bool vertical = std::fabs(tilt.y) >= std::fabs(tilt.x);
    const int button = vertical ? (tilt.y > 0.0f ? kLeftStickUp : kLeftStickDown) : (tilt.x > 0.0f ? kLeftStickRight : kLeftStickLeft);
    const float reach = vertical ? std::fabs(tilt.y) : std::fabs(tilt.x);
    return reach > (before >> button & 1u ? kStay : kEnter) ? 1u << button : 0u;
}

unsigned read_buttons(int pad, unsigned before) {
    unsigned held = 0;
    for (int button = GAMEPAD_BUTTON_LEFT_FACE_UP; button <= GAMEPAD_BUTTON_RIGHT_THUMB; ++button)
        if (pad_button_down(pad, button)) held |= 1u << button;
    constexpr float kPulled = 0.5f;
    if (pad_axis(pad, GAMEPAD_AXIS_LEFT_TRIGGER) > kPulled) held |= 1u << LT;
    if (pad_axis(pad, GAMEPAD_AXIS_RIGHT_TRIGGER) > kPulled) held |= 1u << RT;
    return held | stick_direction(left_stick(pad), before);
}

bool pad_used(int pad) {
    const float touched = g_settings.pad_dead_zone + 0.10f;     // analógico gasto não conta como uso
    return s_pads[(size_t)pad].held != 0 || vec2_length(left_stick(pad)) > touched || vec2_length(right_stick(pad)) > touched;
}

bool desk_down(const Binding& b) {
    for (const int key : b.keys)
        if (key >= kMouse ? mouse_button_down(key - kMouse) : key && key_down(key)) return true;
    return false;
}

// O maior dos analógicos que o jogador ouve.
Vec2 widest_stick(int player, Vec2 (*read)(int), float curve) {
    Vec2 best{};
    for (int pad = 0; pad < kPadCount; ++pad) {
        if (!hears_pad(seat_of(player), pad)) continue;
        const Vec2 now = shape_stick(read(pad), g_settings.pad_dead_zone, curve);
        if (vec2_length(now) > vec2_length(best)) best = now;
    }
    return best;
}

Vec2 desk_move(int player) {
    if (!hears_desk(seat_of(player))) return {};
    const auto way = [](Act plus, Act minus) { return (float)desk_down(binding(plus)) - (float)desk_down(binding(minus)); };
    return {way(Act::Right, Act::Left), way(Act::Up, Act::Down)};
}

float trigger(int player, int axis) {
    constexpr float kSlack = 0.06f;
    const int button = axis == GAMEPAD_AXIS_LEFT_TRIGGER ? LT : RT;
    float pull = 0.0f;
    for (int pad = 0; pad < kPadCount; ++pad) {
        if (!hears_pad(seat_of(player), pad) || s_pads[(size_t)pad].waiting >> button & 1u) continue;
        pull = std::max({pull, pad_axis(pad, axis), pad_button_down(pad, button) ? 0.55f : 0.0f});
    }
    return std::max(0.0f, (pull - kSlack)/(1.0f - kSlack));
}

void follow_last_used(Seat& seat, bool desk, float dt) {
    if (seat.assigned != Device::Auto) return;
    seat.since_switch += dt;
    if (desk) seat.latest = Device::Desk;
    for (int pad = 0; pad < kPadCount; ++pad)
        if (pad_connected(pad) && pad_used(pad)) seat.latest = device_of_pad(pad);
    constexpr float kRest = 0.5f;       // dois aparelhos ao mesmo tempo não fazem as dicas piscarem
    if (seat.latest == seat.active || seat.since_switch < kRest) return;
    seat.active = seat.latest;
    seat.since_switch = 0.0f;
}

void watch_connections() {
    int connected = 0;
    for (int pad = 0; pad < kPadCount; ++pad)
        if (pad_connected(pad)) connected |= 1 << pad;
    const int before = s_connected < 0 ? connected : s_connected;
    const int lost = before & ~connected;
    const auto is_lost = [&](Device device) { return device >= Device::Pad1 && (lost >> ((int)device - (int)Device::Pad1) & 1); };
    if (connected & ~before) s_news = 1;
    if (lost) s_news = -1;
    s_connected = connected;
    for (int player = 0; player < kMaxPlayers; ++player) {
        Seat& seat = seat_of(player);
        const bool on_it = is_lost(seat.active);
        if (on_it) s_lost |= 1u << player;
        if (seat.assigned != Device::Auto) {
            if (seat.assigned >= Device::Pad1) seat.active = seat.latest = hears_desk(seat) ? Device::Desk : seat.assigned;
            continue;
        }
        if (on_it) seat.active = Device::Desk;
        if (is_lost(seat.latest)) seat.latest = Device::Desk;
    }
}

// Um clique liga; desliga com outro, ao mirar ou ao aliviar o analógico.
void update_run(int player) {
    constexpr float kEased = 0.5f;
    Seat& seat = seat_of(player);
    const int pad = pad_of(player);
    const bool click = pad >= 0 && ((s_pads[(size_t)pad].held & ~s_pads[(size_t)pad].waiting) >> L3 & 1u);
    if (click && !seat.clicking) seat.running = !seat.running;
    seat.clicking = click;
    const bool eased = !click && vec2_length(widest_stick(player, left_stick, 1.0f)) < kEased;
    if (pad < 0 || eased || act_down(Act::Aim, player)) seat.running = false;
}

}  // namespace

void actions_assign(int player, Device device) {
    Seat& seat = seat_of(player);
    seat.assigned = device;
    seat.active = seat.latest = device == Device::Auto ? Device::Desk : device;
}

Device actions_assigned(int player) { return seat_of(player).assigned; }

void actions_update(int screen, float dt) {
    input_poll_pads();
    watch_connections();
    // Voltar ao jogo vale como trocar de tela: o botão que já vem apertado não é um aperto novo.
    const bool focused = input_has_focus();
    const bool changed = (s_screen >= 0 && screen != s_screen) || (focused && !s_focused);
    s_screen = screen;
    s_focused = focused;
    for (int pad = 0; pad < kPadCount; ++pad) {
        PadWatch& watch = s_pads[(size_t)pad];
        watch.held = read_buttons(pad, watch.held);
        watch.waiting = changed ? watch.held : watch.waiting & watch.held;
    }
    const bool desk = desk_used(dt);
    bool someone_at_desk = false;
    for (int player = 0; player < kMaxPlayers; ++player) {
        follow_last_used(seat_of(player), desk, dt);
        update_run(player);
        someone_at_desk = someone_at_desk || seat_of(player).active == Device::Desk;
    }
    input_show_cursor(someone_at_desk);
}

bool act_down(Act act, int player) {
    const Seat& seat = seat_of(player);
    const Binding& b = binding(act);
    if (hears_desk(seat) && desk_down(b)) return true;
    if (act == Act::Run) return seat.running;
    for (int pad = 0; pad < kPadCount; ++pad) {
        if (!hears_pad(seat, pad)) continue;
        const unsigned held = s_pads[(size_t)pad].held & ~s_pads[(size_t)pad].waiting;
        for (const int button : b.buttons)
            if (button && held >> button & 1u) return true;
    }
    return false;
}

bool act_pressed(Act act, bool& prev, int player) {
    const bool now = act_down(act, player), pressed = now && !prev;
    prev = now;
    return pressed;
}

Vec2 act_move(int player) {
    const Vec2 keys = desk_move(player);
    if (keys.x != 0.0f || keys.y != 0.0f) return keys;
    constexpr float kSlowest = 0.25f;   // abaixo disso o passo não parece andar
    const Vec2 tilt = widest_stick(player, left_stick, 1.0f);
    const float reach = vec2_length(tilt);
    return reach > 0.0f ? vec2_scale(tilt, (kSlowest + (1.0f - kSlowest)*reach)/reach) : tilt;
}

Vec2 act_drive(int player) {
    const Vec2 keys = desk_move(player);
    if (keys.x != 0.0f || keys.y != 0.0f) return keys;
    return {widest_stick(player, left_stick, 1.0f).x,
            trigger(player, GAMEPAD_AXIS_RIGHT_TRIGGER) - trigger(player, GAMEPAD_AXIS_LEFT_TRIGGER)};
}

Vec2 act_look(int player) { return widest_stick(player, right_stick, 1.8f); }
Vec2 act_choose(int player) { return widest_stick(player, right_stick, 1.0f); }

int act_hotbar(int player) {
    int chosen = -1;
    if (hears_desk(seat_of(player)))
        for (int i = 0; i < 6; ++i)
            if (key_down(KEY_ONE + i)) chosen = i;
    return chosen;
}

int pad_of(int player) {
    const Device active = seat_of(player).active;
    return active >= Device::Pad1 ? (int)active - (int)Device::Pad1 : -1;
}
bool uses_pad(int player) { return pad_of(player) >= 0; }

void act_let_go(Act act, int player) {
    if (!uses_pad(player)) return;
    PadWatch& watch = s_pads[(size_t)pad_of(player)];
    for (const int button : binding(act).buttons)
        if (button) watch.waiting |= watch.held & 1u << button;
}

bool act_released(Act act, int player) {
    const int pad = pad_of(player);
    if (pad < 0 || !pad_connected(pad)) return false;
    for (const int button : binding(act).buttons)
        if (button && s_pads[(size_t)pad].held >> button & 1u) return false;
    return true;
}

void act_take_pad(int player) {
    Seat& seat = seat_of(player);
    for (int pad = 0; pad < kPadCount && !uses_pad(player); ++pad)
        if (hears_pad(seat, pad)) seat.active = seat.latest = device_of_pad(pad);
}

bool HoldRepeat::step(bool down, float dt) {
    const bool first = down && !held;
    held = down;
    if (!down) return false;
    since = first ? 0.0f : since + dt;
    wait = first ? 0.35f : wait - dt;
    if (first || wait > 0.0f) return first;
    wait += since >= 1.5f ? 0.03f : 0.08f;
    return true;
}

int take_lost_pad() {
    for (int player = 0; player < kMaxPlayers; ++player) {
        if (!(s_lost >> player & 1u)) continue;
        s_lost &= ~(1u << player);
        return player;
    }
    return -1;
}

int take_pad_news() {
    const int news = s_news;
    s_news = 0;
    return news;
}

Vec2 shape_stick(Vec2 raw, float dead_zone, float curve) {
    constexpr float kEdge = 0.95f;      // analógico gasto não chega a 1
    const float length = vec2_length(raw);
    if (length <= dead_zone) return {};
    const float reach = std::pow(clamp01((length - dead_zone)/(kEdge - dead_zone)), curve);
    return vec2_scale(raw, reach/length);
}

PadStyle pad_style(int player) {
    if (g_settings.pad_glyphs != 0) return g_settings.pad_glyphs == 1 ? PadStyle::Xbox : PadStyle::PlayStation;
    const int pad = pad_of(player);
    if (pad < 0) return PadStyle::Xbox;
    const std::string& name = pad_name(pad);
    const auto says = [&](const char* word) { return name.find(word) != std::string::npos; };
    if (says("Xbox") || says("XInput")) return PadStyle::Xbox;
    // "Wireless Controller", sozinho, é como o Windows chama os da Sony.
    return says("PS3") || says("PS4") || says("PS5") || says("PLAYSTATION") || says("DualShock") || says("DualSense") ||
                   says("Sony") || name == "Wireless Controller"
               ? PadStyle::PlayStation : PadStyle::Xbox;
}

const char* act_key(Act act) { return binding(act).name; }
int act_button(Act act) { return binding(act).buttons[0]; }
