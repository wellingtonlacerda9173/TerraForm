#include "input.h"

#include "raylib_platform.h"

// ============= Input (raw keyboard polling) =============
// Extracted verbatim from main.cpp (original lines ~1787-1796) - see input.h for the full
// extraction-stage description of why key_pressed() loses "static" and why the g_prev_*
// debounce-state globals stay behind in main.cpp.

static bool g_simulated = false;
static std::vector<int> g_sim_keys;      // teclas apertadas agora
static std::vector<int> g_sim_buttons;   // botoes do mouse apertados agora
static Vec2 g_sim_mouse = {0.0f, 0.0f};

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

static bool g_captured = false;

void input_capture_mouse(bool captured) {
    if (captured == g_captured) return;
    g_captured = captured;
    if (g_simulated) return;
    if (captured) DisableCursor();
    else EnableCursor();
}

bool input_mouse_captured() { return g_captured; }

Vec2 mouse_delta() {
    if (g_simulated) return {0.0f, 0.0f};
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

void input_simulation_start() {
    g_simulated = true;
    g_captured = false;
    g_sim_keys.clear();
    g_sim_buttons.clear();
}

bool input_is_simulated() { return g_simulated; }

void simulate_key(int vk, bool down) { set_held(g_sim_keys, vk, down); }

void simulate_mouse_position(float x, float y) { g_sim_mouse = {x, y}; }

void simulate_mouse_button(int button, bool down) { set_held(g_sim_buttons, button, down); }
