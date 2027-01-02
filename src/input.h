#pragma once

#include "math_core.h"   // Vec2

#include <string>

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

// Cursor escondido e preso enquanto a mira gira a vista (aim_camera.h): mouse_position() passa a ser o
// centro da janela e quem gira a vista le mouse_delta(), em pixels desde o quadro anterior.
void input_capture_mouse(bool captured);
bool input_mouse_captured();                    // pela mira
void input_capture_view(bool captured);         // o giro comum da vista: prende sem mexer em mouse_position()
Vec2 mouse_delta();
void input_show_cursor(bool shown);             // quem joga com controle nao ve a seta do sistema
enum class CursorMode { Shown, Hidden, Locked };
CursorMode input_cursor_mode();                 // o que vale na janela, somados os tres pedidos

// Uma vez por quadro: alguem apertou uma tecla ou andou com o mouse mais que um esbarrao na mesa.
bool desk_used(float dt);

// ============= Controle =============
// Leitura crua, com os botoes e eixos da raylib (GAMEPAD_BUTTON_*, GAMEPAD_AXIS_*). O jogo nao pergunta aqui:
// pergunta pela acao do jogador (actions.h), que sabe de quem e' cada controle.
constexpr int kPadCount = 4;
void input_poll_pads();                     // uma vez por quadro: tudo abaixo le a foto que ela tira
bool pad_connected(int pad);
bool pad_button_down(int pad, int button);
float pad_axis(int pad, int axis);          // analogico de -1 a 1 (para baixo e' positivo); gatilho de 0 a 1
const std::string& pad_name(int pad);
bool input_has_focus();                     // a janela do jogo esta' na frente
// Minimizada, o laco para dentro da raylib e o jogo nunca ve o quadro sem foco: quem recebe o aviso da janela conta
// aqui, e a proxima foto dos controles vale como um quadro fora da frente.
void input_focus_dropped();

// ============= Entrada simulada =============
// Modo de verificacao e testes: teclado, mouse e controles reais passam a ser ignorados e tudo fica solto ate'
// alguem apertar por aqui. Chamar input_simulation_start() de novo solta tudo outra vez.
void input_simulation_start();
bool input_is_simulated();
void simulate_key(int vk, bool down);
void simulate_mouse_position(float x, float y);
void simulate_mouse_motion(float dx, float dy);     // pixels por quadro, ate' dizer outra coisa
void simulate_mouse_button(int button, bool down);
void simulate_pad(int pad, bool connected, const char* name = "Xbox Controller");
void simulate_pad_button(int pad, int button, bool down);       // estes dois ja' conectam o controle
void simulate_pad_axis(int pad, int axis, float value);
void simulate_focus(bool focused);          // a janela saiu da frente ou voltou
