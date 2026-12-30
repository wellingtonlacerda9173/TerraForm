#pragma once

// Helena em pessoa: sai do Posto Vesper, acompanha o jogador a pe' ou no rover e depois vive na base. Ela anda
// pelo rastro do jogador, entao passa por onde ele passou e nunca prende a missao; as criaturas nao a atacam.
// Nada dela vai para o save: o lugar sai dos sinais da campanha (kHelenaMet, kHelenaHome).

#include "anim/skeleton.h"
#include "gfx/gfx.h"
#include "math_core.h"

namespace campaign {

void helena_load();                         // com a janela aberta
void helena_unload();

void helena_update(float dt);
void helena_draw(gfx::Pass pass);
void helena_draw_seated(gfx::Pass pass, const anim::Joint& seat);   // no banco do passageiro

bool helena_visible();                      // esta' no mundo (a pe' ou no rover)
bool helena_aboard();
Vec3 helena_position();

}  // namespace campaign
