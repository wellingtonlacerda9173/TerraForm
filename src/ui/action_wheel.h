#pragma once

// Roda de ações (docs/design/controle-e-cooperativo.md, 1.6): no controle, as ações raras moram em LB. Segurar abre,
// o analógico direito aponta, soltar faz. O jogo não para. Cada ação fica sempre no mesmo setor, e a que não dá agora
// diz por quê.

namespace ui {

void roda_atualizar(float dt);      // uma vez por quadro, antes de o jogo ler o que foi apertado
void roda_fechar();                 // sem fazer nada
bool roda_aberta();
bool roda_prende_a_vista();         // o analógico direito está apontando (ou ainda não voltou ao centro): a câmera espera
int roda_setor();                   // 0 a 7, do alto no sentido horário; -1 = nada apontado
void roda_desenhar();               // entre comecar() e terminar()

}  // namespace ui
