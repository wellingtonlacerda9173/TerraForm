#pragma once

#include "gfx/gfx.h"
#include "math_core.h"

// O corpo do jogador: lê g_player, a física e a arma, monta a pose (anim::Biped) e desenha o astronauta
// com o que ele leva (player_gear.h).
void player_visual_load();              // com a janela aberta; se o modelo faltar, desenha um vulto simples
void player_visual_unload();

void player_visual_update();            // uma vez por quadro desenhado, antes da luz
void player_visual_draw(gfx::Pass pass);

struct PlayerLights {
    Vector3 headlamp{};                 // um passo à frente do rosto
    Vector3 jet{};                      // entre as duas chamas
    bool jet_on = false;
};
PlayerLights player_visual_lights();

// Milissegundos de CPU por quadro com pose e desenho do jogador, em média, desde a última leitura.
double player_visual_take_cpu_ms();
