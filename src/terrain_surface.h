#pragma once

#include "math_core.h"   // Vec3

struct World;

// ============================================================================
// SUPERFICIE DO SOLO: a unica resposta para "onde esta o chao?"
// ============================================================================
// O mundo guarda uma altura inteira por coluna, em degraus de kHeightScale. Estas funcoes transformam
// a escada num relevo continuo, e desenho, fisica, camera, criaturas, mira e itens leem todos o mesmo
// relevo: o pe toca onde o olho ve. Ninguem mais usa height_at() * kHeightScale para pousar algo.
//
// MEIA-GRADE: um vertice a cada 0,5 m, em x = hx * 0,5 e z = hz * 0,5.
//   hx e hz pares   -> centro da coluna (hx / 2, hz / 2)
//   so' um impar    -> meio da aresta entre duas colunas
//   os dois impares -> canto entre quatro colunas
//
// DIAGONAL de cada celula de 0,5 m, que o desenho TEM de repetir: a que liga um centro a um canto.
//   (hx + hz) PAR   -> de (hx, hz)     a (hx + 1, hz + 1)
//   (hx + hz) IMPAR -> de (hx + 1, hz) a (hx, hz + 1)
// Cada coluna e' um leque de oito triangulos em volta do proprio centro:
//
//      canto ---- aresta ---- canto
//        |  \       |       /  |
//        |     \    |    /     |
//      aresta --- CENTRO --- aresta
//        |     /    |    \     |
//        |  /       |       \  |
//      canto ---- aresta ---- canto
//
// Tudo aqui e' funcao pura do mundo: sem cache, sem global, sem depender de como o mundo foi criado.
// Fora do mapa repete-se a coluna da borda.

// Solo solido. Sob a agua e' o LEITO, nao a superficie dela.
float terrain_surface_y(const World& world, float x, float z);

// Normal do triangulo sob o ponto.
Vec3 terrain_surface_normal(const World& world, float x, float z);

// Superficie da agua, onde ela cobre o solo. A agua avanca pela metade vizinha da coluna de margem ate
// onde a praia aflora, entao quem desenha estende o plano ate o centro dessa coluna.
bool terrain_water_level(const World& world, float x, float z, float& out_y);

// Onde algo solido pousa: o solo, ou o topo do que a coluna sob o ponto sustenta (objeto, modulo, pilha).
float terrain_support_y(const World& world, float x, float z);

// O mesmo para o que boia: na agua, a superficie dela.
float terrain_rest_y(const World& world, float x, float z);

// Teto do solo na coluna: nenhum ponto dela passa daqui. Custa uma fracao de terrain_surface_y e serve
// para descartar depressa as amostras de um raio que ainda voam alto.
float terrain_ceiling_y(const World& world, int tx, int tz);

// Altura de um vertice da meia-grade.
float terrain_grid_y(const World& world, int hx, int hz);

// O mesmo que terrain_grid_y para nx * nz vertices a partir de (hx0, hz0), linha a linha em z, com cada
// coluna calculada uma vez so'. E' a entrada para quem monta malha.
void terrain_grid_fill(const World& world, int hx0, int hz0, int nx, int nz, float* out_y);

// Coluna plana e exata, de borda a borda: estrutura e piso da base, modulo ou bloco empilhado.
bool terrain_tile_is_rigid(const World& world, int tx, int tz);

// Ate quantas colunas de distancia uma mudanca (altura, tipo de solo, objeto ou pilha) mexe na
// superficie. Quem guarda malha refaz tudo o que estiver a esse alcance da coluna alterada.
constexpr int kTerrainSurfaceReach = 6;
