#pragma once

// Textos que falam de um botão. Quem escreve cita a ação, e a tela mostra a tecla ou o botão de quem está jogando:
//
//   "Aperte {construir}."                                      teclado: "Aperte B."; controle: o desenho do botão
//   "<Aperte F para reparar.|Segure {roda} e escolha ...>"     a frase inteira muda; antes da barra, a do teclado
//
// Vale em tudo o que passa por txt(), medir(), quebra(), tecla() e dica(): quem escreve só põe o marcador, e a troca de
// aparelho aparece no quadro seguinte. Os nomes estão na tabela de action_text.cpp.

#include "ui_theme.h"

#include <string>

namespace ui {

void dicas_para(int jogador);       // de quem é a tela desenhada a partir daqui
bool dicas_de_controle();

std::string traduzir(const std::string& texto);     // sem marcadores; botão vira uma letra de uso privado
std::string tecla_da_dica(const std::string& marcador);     // idem, com "#mouse_esq" no lugar de "botão esquerdo"

// Botões que uma dica junta num desenho só, depois dos GAMEPAD_BUTTON_* e das direções de actions.h.
enum BotaoComposto { kAnalogicoE = 32, kAnalogicoEH, kAnalogicoD, kCruz, kCruzH, kCruzV };
constexpr size_t kLetraBotao = 3;                   // bytes da letra de um botão
int botao_da_letra(const std::string& s, size_t i); // o botão que começa em s[i]; 0 = letra comum
void botao(int codigo, float cx, float cy, float t, Color cor = kOsso, float a = 1.0f);

}  // namespace ui
