#pragma once

#include "math_core.h"

// Câmera de mira: segurando o botão direito com a pistola na mão, a câmera vai para trás do ombro direito, a vista fecha
// e o mouse passa a girá-la, com a mira no centro da tela. Havendo uma criatura por perto, a vista vai até ela
// (target_focus.h). Soltar desfaz tudo. É a única exceção à
// regra "a câmera só gira com o botão do meio" (pedido do jogador).
//
// No controle o gatilho faz o mesmo, e o analógico direito gira a vista sempre: ali ele não serve a mais nada.

void pad_camera_update(float dt);       // o analógico direito: a pé, mirando e ao volante
void aim_camera_update(float dt);       // uma vez por quadro, antes do movimento do jogador
void aim_camera_apply();                // última coisa de update_camera_for_frame()
bool aim_camera_active();
float aim_camera_closeness();           // 0 câmera comum, 1 sobre o ombro e com a vista fechada

// Para onde o jogador aponta, a partir da câmera: o cursor ou, com controle, o centro da tela.
Vec3 aim_ray();
// Onde a mira bate no mundo: criatura, chão ou, sem nada no caminho, um ponto a 40 m.
Vec3 aim_point();
// O ponto está a menos de `margin` do chão, da água ou de uma construção, ou dentro deles.
bool aim_blocked(const Vec3& point, float margin);
