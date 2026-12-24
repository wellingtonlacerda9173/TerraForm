#pragma once

// Mostrador do pulso (maquetes/ui.js, mostrador()): mapa local, aro de oxigenio e marcadores, embaixo a
// esquerda.

namespace ui {

constexpr float kDialX = 160.0f;
constexpr float kDialBaixo = 160.0f;   // centro, medido de baixo para cima
constexpr float kDialRaio = 86.0f;
constexpr float kDialCoroa = 111.0f;

void mostrador_draw();            // entre ui::comecar() e ui::terminar()
int mostrador_lado();             // colunas do mundo de lado a lado: 64, 128 ou 256
void mostrador_zoom(int passo);   // -1 aproxima, +1 afasta
void mostrador_teclas();          // + e -

}  // namespace ui
