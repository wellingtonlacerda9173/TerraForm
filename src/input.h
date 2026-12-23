#pragma once

#include "math_core.h"   // Vec2

// ============= Input (raw keyboard polling) =============
// Extracted verbatim from main.cpp (original lines ~1787-1796): the two lowest-level
// keyboard-polling primitives used throughout gameplay/menu/building-interaction input
// code. This is the second-to-last extraction stage of the whole refactor plan.
//
// This file deliberately does NOT own the ~18 g_prev_<key> per-key debounce-state globals
// (g_prev_esc/g_prev_enter/g_prev_f5/g_prev_f9/g_prev_l/g_prev_q/g_prev_f3/g_prev_f6/
// g_prev_f7/g_prev_h/g_prev_tab/g_prev_b/g_prev_m/g_prev_r/g_prev_c/g_prev_lmb/g_prev_rmb/
// g_prev_e) - those stay defined in main.cpp, near the top, since they are read/written
// almost entirely by update_game()'s hotkey-polling code, which itself stays in main.cpp
// (the intentional final orchestrator, per the plan). This module only supplies the raw,
// stateless polling primitives; main.cpp still owns the per-key state and passes it in.
//
// key_down() was already non-static before this stage: building_interaction.cpp's
// update_build_menu_input()/update_mining_and_placement() (an earlier extraction stage)
// already call it from another translation unit. key_pressed() loses "static" here for the
// same reason every other function in this codebase's extraction stages does: it is now
// defined in a different translation unit than its only caller (update_game(), which stays
// in main.cpp) - grep across all of src/ confirms no other call sites exist anywhere.
bool key_down(int vk);
bool key_pressed(int vk, bool& prev);

// Mouse, pelo mesmo motivo de key_down(): um caminho so' de leitura. Quem chama a raylib direto le o
// mouse real do dono da maquina e escapa da entrada simulada (tests/test_fontes.cpp reprova).
Vec2 mouse_position();              // pixels da janela
bool mouse_button_down(int button);

// Cursor escondido e preso enquanto o mouse gira a vista (aim_camera.h): mouse_position() passa a ser o
// centro da janela e quem gira a vista le mouse_delta(), em pixels desde o quadro anterior.
void input_capture_mouse(bool captured);
bool input_mouse_captured();
Vec2 mouse_delta();

// ============= Entrada simulada =============
// Modo de verificacao e testes: teclado e mouse reais passam a ser ignorados e tudo fica solto ate'
// alguem apertar por aqui. Chamar input_simulation_start() de novo solta tudo outra vez.
void input_simulation_start();
bool input_is_simulated();
void simulate_key(int vk, bool down);
void simulate_mouse_position(float x, float y);
void simulate_mouse_button(int button, bool down);
