#include "game_clock.h"

#include "raylib_platform.h"
#include "session_state.h"

#include <cmath>

// Passo fixo: 0 = desligado (relogio real da raylib).
static float g_fixed_step = 0.0f;
static uint64_t g_fixed_ticks = 0;

static double g_animation_time = 0.0;
SESSION_STATE(g_animation_time);

double game_time() {
    // Multiplicar o numero de passos (em vez de ir somando) evita que o erro de arredondamento
    // acumulado dependa de quantos passos ja rodaram antes.
    if (g_fixed_step > 0.0f) return (double)g_fixed_ticks * (double)g_fixed_step;
    return GetTime();
}

float game_frame_time() {
    return g_fixed_step > 0.0f ? g_fixed_step : GetFrameTime();
}

int game_fps() {
    return g_fixed_step > 0.0f ? (int)std::lround(1.0f / g_fixed_step) : GetFPS();
}

void game_clock_use_fixed_step(float step_seconds) {
    g_fixed_step = step_seconds;
    g_fixed_ticks = 0;
}

bool game_clock_is_fixed() { return g_fixed_step > 0.0f; }

void game_clock_advance() {
    if (g_fixed_step > 0.0f) ++g_fixed_ticks;
}

void animation_clock_advance(float dt) { g_animation_time += dt; }

float animation_cycle(double speed, double cycle) { return (float)std::fmod(g_animation_time * speed, cycle); }
