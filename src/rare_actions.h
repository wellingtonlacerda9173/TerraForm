#pragma once

#include "actions.h"

#include <string>

struct CraftCost;

// As ações raras: no teclado cada uma tem a sua tecla; no controle moram na roda de ações. A regra é a mesma para os
// dois, e "por que não dá" vem separado de "fazer" para a roda mostrar o motivo antes de alguém escolher.
struct Refusal {
    std::string why;            // vazio = pode
    bool settled = false;       // já está feito: é notícia, não problema
};
Refusal rare_refusal(Act act);
CraftCost rare_cost(Act act);           // o que gasta agora; tudo zero = nada
void do_rare(Act act);                  // faz, ou avisa por que não
void rare_actions_update(float dt);     // a Oficina termina a leva em que está

// A pistola se fabrica em qualquer lugar, sem Oficina (pedido do jogador), e uma só vez.
void craft_laser_pistol();
