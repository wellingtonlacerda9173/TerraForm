#pragma once

#include "gfx/gfx.h"

// ============= Modelos 3D dos modulos da colonia =============
// Todo modulo era desenhado como UM CUBO TEXTURIZADO pelo laco de objetos de main.cpp: is_module()
// so' ligava emissivo e contorno, nunca mudava a FORMA. A textura e' um 16x16 com listras pintadas,
// entao um Painel Solar aparecia no mundo como uma caixa azul listrada. Reclamacao direta do
// jogador: "o painel solar nao parece um painel solar! As construcoes tem que parecer com o que
// elas dizem ser."
//
// Mesma solucao que o exterior da base ja usa (base_exterior.h): o BLOCO no mundo continua sendo
// colisao/ancora, e a APARENCIA vem de um modelo proprio (tools/props/modulos.py), animado aqui. O laco de objetos passa a
// pular os cubos de modulo (como ja pula mobilia e casca da base).
//
// Fonte dos dados: g_modules (posicao, tipo, upgraded, status) e g_construction_queue (obra em
// andamento). Este arquivo nao declara nenhum dado de gameplay - so' desenha.

// Procura os modulos construidos e as obras em andamento. Uma vez por quadro, antes dos passes.
void modules_collect();
void modules_draw(gfx::Pass pass);
