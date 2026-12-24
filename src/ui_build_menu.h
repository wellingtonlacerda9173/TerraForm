#pragma once

// ============= Menu de Construcao da Colonia (tecla B) =============
// maquetes/construcao.html. Nao declara regra de construcao: custo, desbloqueio e producao vem de
// modules_building.h e inventory_crafting.h; aqui so' ficam os textos e icones da tela.

#include "blocks.h"

enum class ResultadoObra { Iniciada, JaEmObra, Bloqueada, SemRecursos, SemEspaco };
ResultadoObra construir_modulo(Block tipo);

// No-op com o menu fechado. Chamar de render_world(), depois do HUD.
void render_build_menu(int win_w, int win_h);

// Devolve true quando o menu esta aberto (consome o frame de input).
bool update_build_menu_input();
