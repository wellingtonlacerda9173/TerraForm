#include "input.h"

#include "raylib_platform.h"

#include <array>

// ============= Input (raw keyboard polling) =============
// Extracted verbatim from main.cpp (original lines ~1787-1796) - see input.h for the full
// extraction-stage description of why key_pressed() loses "static" and why the g_prev_*
// debounce-state globals stay behind in main.cpp.

static bool g_simulated = false;
static std::vector<int> g_sim_keys;      // teclas apertadas agora
static std::vector<int> g_sim_buttons;   // botoes do mouse apertados agora
static Vec2 g_sim_mouse = {0.0f, 0.0f};
static Vec2 g_sim_motion = {0.0f, 0.0f};
static Vec2 g_seen_mouse = {0.0f, 0.0f}; // onde o mouse simulado estava na ultima desk_used()
static float g_mouse_travel = 0.0f;      // pixels andados ha' pouco: vai esquecendo com o tempo
static size_t g_desk_held = 0;           // teclas e botoes do mouse apertados na ultima desk_used()

static bool is_held(const std::vector<int>& held, int code) {
    return std::find(held.begin(), held.end(), code) != held.end();
}

static void set_held(std::vector<int>& held, int code, bool down) {
    held.erase(std::remove(held.begin(), held.end(), code), held.end());
    if (down) held.push_back(code);
}

bool key_down(int vk) {
    return g_simulated ? is_held(g_sim_keys, vk) : IsKeyDown(vk);
}

bool key_pressed(int vk, bool& prev) {
    bool cur = key_down(vk);
    bool pressed = cur && !prev;
    prev = cur;
    return pressed;
}

// O cursor do sistema tem um dono so': a mira, o giro da vista e o "sem seta" do controle sao pedidos, e o modo
// sai da soma deles. ShowCursor()/HideCursor() da raylib soltam um cursor preso, entao ninguem os chama por fora.
static bool g_captured = false;         // a mira
static bool g_view_captured = false;    // o giro da vista (botao do meio ou "girar sempre")
static bool g_cursor_shown = true;
static bool g_sim_focus = true;
static bool g_focus_dropped = false;  // a janela saiu da frente desde a ultima foto dos controles
static bool g_away = false;           // este quadro ainda conta como fora da frente

CursorMode input_cursor_mode() {
    if (g_captured || g_view_captured) return CursorMode::Locked;
    return g_cursor_shown ? CursorMode::Shown : CursorMode::Hidden;
}

static void request_cursor(bool& request, bool value) {
    const CursorMode before = input_cursor_mode();
    request = value;
    const CursorMode now = input_cursor_mode();
    if (now == before || g_simulated) return;
    if (now == CursorMode::Locked) return DisableCursor();
    if (before == CursorMode::Locked) EnableCursor();
    if (now == CursorMode::Hidden) HideCursor();
    else ShowCursor();
}

void input_capture_mouse(bool captured) { request_cursor(g_captured, captured); }
void input_capture_view(bool captured) { request_cursor(g_view_captured, captured); }
void input_show_cursor(bool shown) { request_cursor(g_cursor_shown, shown); }
bool input_mouse_captured() { return g_captured; }

Vec2 mouse_delta() {
    if (g_simulated) return g_sim_motion;
    const Vector2 delta = GetMouseDelta();
    return {delta.x, delta.y};
}

Vec2 mouse_position() {
    if (g_captured) return {(float)GetScreenWidth()*0.5f, (float)GetScreenHeight()*0.5f};
    if (g_simulated) return g_sim_mouse;
    Vector2 p = GetMousePosition();
    return {p.x, p.y};
}

bool mouse_button_down(int button) {
    return g_simulated ? is_held(g_sim_buttons, button) : IsMouseButtonDown(button);
}

static size_t desk_held() {
    if (g_simulated) return g_sim_keys.size() + g_sim_buttons.size();
    size_t held = 0;
    for (int button = MOUSE_BUTTON_LEFT; button <= MOUSE_BUTTON_MIDDLE; ++button) held += IsMouseButtonDown(button);
    for (int key = KEY_SPACE; key <= KEY_KB_MENU; ++key) held += IsKeyDown(key);
    return held;
}

static Vec2 desk_travel() {
    if (!g_simulated) return mouse_delta();
    const Vec2 moved{g_sim_mouse.x - g_seen_mouse.x, g_sim_mouse.y - g_seen_mouse.y};
    g_seen_mouse = g_sim_mouse;
    return moved;
}

bool desk_used(float dt) {
    constexpr float kPixels = 12.0f, kSeconds = 0.2f;
    g_mouse_travel = std::max(0.0f, g_mouse_travel - dt*kPixels/kSeconds) + vec2_length(desk_travel());
    const size_t held = desk_held();
    // So' o aperto conta: um livro esquecido em cima do teclado nao rouba as dicas de quem joga com controle.
    const bool used = held > g_desk_held || g_mouse_travel > kPixels || (!g_simulated && GetMouseWheelMove() != 0.0f);
    g_desk_held = held;
    if (used) g_mouse_travel = 0.0f;
    return used;
}

// ============= Controle =============
struct Pad {
    bool connected = false;
    unsigned buttons = 0;               // um bit por GAMEPAD_BUTTON_*
    std::array<float, 6> axes{};
    std::string name;
};
static std::array<Pad, kPadCount> g_pads;

// Da GLFW que vem dentro da raylib. IsGamepadAvailable() aceita volante, manche e ate' teclado que se diz joystick;
// sem traducao para o desenho de um controle, a raylib devolve tudo zerado, e zero num gatilho e' meio curso.
extern "C" int glfwJoystickIsGamepad(int pad);

void input_poll_pads() {
    g_away = g_focus_dropped;
    g_focus_dropped = false;
    if (g_simulated) return;
    for (int i = 0; i < kPadCount; ++i) {
        Pad now;
        now.connected = IsGamepadAvailable(i) && glfwJoystickIsGamepad(i);
        if (now.connected) now.name = GetGamepadName(i);
        // Em segundo plano o controle continua ligado, mas quem esta' jogando e' outra janela.
        if (now.connected && input_has_focus()) {
            for (int button = GAMEPAD_BUTTON_LEFT_FACE_UP; button <= GAMEPAD_BUTTON_RIGHT_THUMB; ++button)
                if (IsGamepadButtonDown(i, button)) now.buttons |= 1u << button;
            for (int axis = GAMEPAD_AXIS_LEFT_X; axis <= GAMEPAD_AXIS_RIGHT_Y; ++axis) now.axes[(size_t)axis] = GetGamepadAxisMovement(i, axis);
            for (const int axis : {GAMEPAD_AXIS_LEFT_TRIGGER, GAMEPAD_AXIS_RIGHT_TRIGGER})
                now.axes[(size_t)axis] = 0.5f*(GetGamepadAxisMovement(i, axis) + 1.0f);
        }
        g_pads[(size_t)i] = now;
    }
}

bool pad_connected(int pad) { return g_pads[(size_t)pad].connected; }
// O controle de verdade ja' e' zerado na foto, em input_poll_pads(); o simulado, aqui na leitura.
static bool sim_away() { return g_simulated && !input_has_focus(); }
bool pad_button_down(int pad, int button) { return !sim_away() && (g_pads[(size_t)pad].buttons >> button & 1u); }
float pad_axis(int pad, int axis) { return sim_away() ? 0.0f : g_pads[(size_t)pad].axes[(size_t)axis]; }
const std::string& pad_name(int pad) { return g_pads[(size_t)pad].name; }
bool input_has_focus() { return !g_away && (g_simulated ? g_sim_focus : IsWindowFocused()); }
void input_focus_dropped() { g_focus_dropped = true; }

// ============= Entrada simulada =============
void simulate_focus(bool focused) {
    g_sim_focus = focused;
    if (!focused) input_focus_dropped();
}

void input_simulation_start() {
    g_simulated = true;
    g_captured = g_view_captured = false;
    g_cursor_shown = g_sim_focus = true;
    g_focus_dropped = g_away = false;
    g_sim_keys.clear();
    g_sim_buttons.clear();
    g_seen_mouse = g_sim_mouse;
    g_sim_motion = {};
    g_mouse_travel = 0.0f;
    g_desk_held = 0;
    g_pads.fill({});
}

bool input_is_simulated() { return g_simulated; }

void simulate_key(int vk, bool down) { set_held(g_sim_keys, vk, down); }

void simulate_mouse_position(float x, float y) { g_sim_mouse = {x, y}; }

void simulate_mouse_motion(float dx, float dy) { g_sim_motion = {dx, dy}; }

void simulate_mouse_button(int button, bool down) { set_held(g_sim_buttons, button, down); }

void simulate_pad(int pad, bool connected, const char* name) {
    g_pads[(size_t)pad] = {};
    g_pads[(size_t)pad].connected = connected;
    if (connected) g_pads[(size_t)pad].name = name;
}

void simulate_pad_button(int pad, int button, bool down) {
    if (!pad_connected(pad)) simulate_pad(pad, true);
    unsigned& buttons = g_pads[(size_t)pad].buttons;
    buttons = down ? buttons | 1u << button : buttons & ~(1u << button);
}

void simulate_pad_axis(int pad, int axis, float value) {
    if (!pad_connected(pad)) simulate_pad(pad, true);
    g_pads[(size_t)pad].axes[(size_t)axis] = value;
}
