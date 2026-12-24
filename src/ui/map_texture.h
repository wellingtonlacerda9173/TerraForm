#pragma once

// Relevo sombreado do mundo, uma coluna por pixel. Calculado uma vez por mundo, em blocos de 64x64, e
// refeito so' no retangulo que mudou. O mostrador e o mapa-mundi desenham esta textura.

#include "raylib_platform.h"

namespace ui {

constexpr int kBlocoMapa = 64;

void mapa_textura_marcar(int x, int y);        // chamado por terrain_mesh_mark_dirty
int mapa_textura_atualizar(int max_pixels);    // uma fatia; devolve quantos pixels recalculou
int mapa_textura_garantir(int x0, int y0, int x1, int y1);   // fecha ja' o que falta nesta area
Color mapa_textura_pixel(int x, int y);
void mapa_textura_nevoa(bool ligada);          // g_minimap.explored escurece o que nao foi visto

Texture2D mapa_textura();                      // sobe para a GPU o que mudou
void mapa_textura_mipmaps();                   // para a vista afastada
void mapa_textura_descarregar();

}  // namespace ui
