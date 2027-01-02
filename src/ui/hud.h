#pragma once

// HUD nova: o que o jogo (e a campanha) chama. Regras em docs/design/interface.md, secoes 3 e 4.

#include "blocks.h"
#include "raylib_platform.h"

#include <string>
#include <vector>

struct CraftCost;

namespace ui {

// ---- Avisos (um por vez, fila de 3, mesmo texto nao repete em 20 s) ----
enum class TipoAviso { Info, Aviso, Critico, Controle };     // Controle: ligou ou desligou; este pode repetir
void avisar(const std::string& texto, TipoAviso tipo = TipoAviso::Info);

// ---- Nomes com acento ----
const char* nome_do_modulo(Block b);
const char* nome_do_elemento(Block b);             // "" = nao e' um dos 13
Color cor_do_elemento(Block b);                    // a tinta dele; osso para o resto
std::string texto_custo(const CraftCost& custo);   // "15 Metal, 5 Componentes"
std::string texto_falta(const CraftCost& custo);   // idem, so' o que falta para pagar
std::string milhar(float v, int casas);            // virgula decimal

// ---- Campanha ----
struct Radio { std::string nome; Color cor; std::string fala; std::string voz; };     // voz: ver play_voice_line; vazia = so' legenda
struct Premio { std::string icone; std::string texto; };
struct Anuncio {
    std::string sobre, titulo, objetivo;
    std::vector<Premio> premio;
    bool fim = false;   // missao concluida
};
struct Escolha {
    std::string pergunta;
    std::string opcao[2], detalhe[2];
    int sel = -1;       // opcao com a tecla segurada
    float v = 0.0f;     // 0..1 dos 0,8 s
};
struct Cinema { std::string fala; float pular = -1.0f; };
struct TelaFinal { float t = 0.0f, pular = 0.0f; };  // segundos desde que abriu; ui/final_screen.cpp
constexpr float kSegundosDoFinal = 52.0f;
struct Ondas { int n = 1, de = 1, restantes = 0; float v = 1.0f; };
struct Medidor { std::string icone, rotulo, texto; float v = 1.0f; bool alarme = false; };    // vida de um objeto, calor no traje
struct Chefe { std::string nome; float vida = 1.0f; int fase = 1; };
struct PainelRover { int kmh = 0, bateria = 100, casco = 100; float autonomia_km = 0.0f; bool farol = false; };

void campanha_radio(const Radio& fala);             // entra na fila
std::string campanha_radio_no_ar();                 // o texto da fala em curso; vazio = nenhuma
void campanha_calar();                              // para a voz e esvazia o radio
void campanha_anuncio(const Anuncio& anuncio);      // entra na fila; espera o combate acabar
void campanha_escolha(const Escolha* escolha);      // nullptr apaga; idem abaixo
void campanha_cinema(const Cinema* cena);
void campanha_final(const TelaFinal* final);
void campanha_ondas(const Ondas* ondas);
void campanha_medidor(const Medidor* medidor);
void campanha_chefe(const Chefe* chefe);
void campanha_rover(const PainelRover* rover);
bool campanha_escolhendo();                         // as teclas 1-6 ficam com a escolha

// Objetivo que o rastreador e o marcador mostram. A campanha troca so' esta funcao.
struct Objetivo {
    bool ativo = false;
    bool secundario = false;
    std::string titulo, texto, contador;
    int passos = 0, feitos = 0;
    float v = 0.0f;                 // tempo restante, 0..1
    bool com_tempo = false;
    bool com_alvo = false;
    float alvo_x = 0.0f, alvo_z = 0.0f;
    float alvo_topo = 0.0f;         // altura do objeto que esta' ali: o marcador paira acima dele. 0 = so' o chao
};
Objetivo objetivo_atual();

// ---- Jogo ----
void hud_desenhar(int largura, int altura);
void hud_dica_sobre_menu(int largura, int altura);  // dica de primeiro contato por cima da construcao
void hud_reiniciar();                               // ao entrar num mundo
void hud_usou_barra();                              // tecla 1-6 ou roda
void trocar_elemento(int sentido);                  // o anterior ou o proximo: da' a volta nos 13
void alternar_arma();                               // botao redondo e tecla P

}  // namespace ui
