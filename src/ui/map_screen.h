#pragma once

// Mapa-mundi (tecla M), docs/design/interface.md.

#include "raylib_platform.h"

#include <string>
#include <vector>

namespace ui {

// Lugares da campanha no mapa e no mostrador. Vazia ate' a campanha preencher; a rota pontilhada vai ate'
// o primeiro com missao = true (sem nenhum, ate' o marcador ativo).
struct LocalMapa {
    int x = 0, y = 0;            // coluna do mundo
    std::string icone;           // nome em assets/ui/icons.json
    std::string nome;            // vazio: so' o icone
    bool missao = false;
};
std::vector<LocalMapa>& locais_do_mapa();

// Onde o mundo cai na tela, em px de referencia.
struct VistaMapa {
    float cx = 0, cy = 0;        // coluna no centro da tela
    float k = 1;                 // px de referencia por coluna
    float vw = 1920, vh = 1080;
    float s = 1;                 // px reais por px de referencia
    Vector2 tela(float x, float y) const { return {(x - cx) * k + vw * 0.5f, (y - cy) * k + vh * 0.5f}; }
    Vector2 coluna(float rx, float ry) const { return {(rx - vw * 0.5f) / k + cx, (ry - vh * 0.5f) / k + cy}; }
};
VistaMapa vista_do_mapa(int largura_px, int altura_px, float escala_ui);
void mapa_abrir();                       // centrado no jogador
void mapa_zoom_no_cursor(float passos, Vector2 mouse_px, int largura_px, int altura_px);
void mapa_mover(float dir_x, float dir_y, float dt);
void mapa_com_controle(float dt);        // o cursor fica no centro e o mapa corre por baixo
void mapa_mundi_draw(int largura_px, int altura_px);

}  // namespace ui
