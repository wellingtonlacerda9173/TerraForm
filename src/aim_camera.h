#pragma once

#include "math_core.h"

// Câmera de mira: segurando o botão direito com a pistola na mão, a câmera vai para trás do ombro direito
// e o mouse passa a girar a vista, com a mira no centro da tela. Soltar desfaz tudo. É a única exceção à
// regra "a câmera só gira com o botão do meio" (pedido do jogador).

void aim_camera_update(float dt);       // uma vez por quadro, antes do movimento do jogador
void aim_camera_apply();                // última coisa de update_camera_for_frame()
bool aim_camera_active();

// Onde a mira bate no mundo: criatura, chão ou, sem nada no caminho, um ponto a 40 m.
Vec3 aim_point();
