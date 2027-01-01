#pragma once

#include "anim/skeleton.h"
#include "gfx/gfx.h"
#include "gfx/model.h"
#include "math_core.h"

// O corpo do jogador: lê g_player, a física e a arma, monta a pose (anim::Biped) e desenha o astronauta
// com o que ele leva (player_gear.h).
void player_visual_load();              // com a janela aberta; se o modelo faltar, desenha um vulto simples
void player_visual_unload();

void player_visual_update();            // uma vez por quadro desenhado, antes da luz
void player_visual_draw(gfx::Pass pass);
void player_visual_draw_seated(gfx::Pass pass, const anim::Joint& seat);     // ao volante; `seat`: em cima do assento
void draw_seated_astronaut(gfx::Pass pass, const gfx::Model& model, const gfx::ModelLook& look, const anim::Joint& seat, bool at_wheel);

struct PlayerLights {
    Vector3 headlamp{};                 // um passo à frente do rosto
    Vector3 jet{};                      // entre as duas chamas
    bool jet_on = false;
};
PlayerLights player_visual_lights();

float player_visual_stride();           // fase do passo, 0..1; 0 = o pé esquerdo toca o chão
bool player_visual_planted(int foot);   // 0 esquerdo, 1 direito: apoiado no chão neste quadro
float player_visual_run();              // 0 andando, 1 correndo
