#pragma once

#include "blocks.h"   // Block

// ============= SUCATA DOS PONTOS DE INTERESSE =============
// Destrocos de foguete, antena, tubos e vidro, com malhas assadas por tools/gen_props.py em
// src/generated_props.h. O bloco continua existindo na camada de objeto: so' o desenho troca o cubo por
// uma peca que ocupa o mesmo volume. Pedra e minerio sao desenhados com o solo (src/terrain/rocks.h).

bool scrap_mesh_supported(Block b);

// Enfileira uma peca. `base_y` e' o topo do terreno do tile. Acumular e emitir de uma vez evita trocar de
// primitiva a cada bloco.
void scrap_mesh_queue(Block block, int tx, int tz, float base_y, float r, float g, float b, float a);

// Emite a fila num unico rlBegin(RL_TRIANGLES). Deixa o lote de volta em RL_QUADS com o atlas ligado.
void scrap_mesh_flush();
