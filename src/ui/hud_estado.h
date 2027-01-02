#pragma once

// Quando cada elemento da HUD aparece. So' regras, sem desenho nem globais do jogo: testavel.

#include "hud.h"

#include <deque>
#include <map>
#include <string>

namespace ui {

// Entrada e saida: alfa = 1-(1-t)^3 nos dois sentidos.
struct Transicao {
    float t = 0.0f;
    bool entrando = false;
    float passo(bool ligado, float dt, float entra = 0.14f, float sai = 0.26f);
    float alfa() const;
};

// Tecla Q: toque mostra tudo por 4 s; segurando, enquanto segurar e mais 2 s.
struct Pulso {
    float resta = 0.0f;
    float segurado = 0.0f;
    bool antes = false;
    void passo(bool tecla, float dt);
    bool ativo() const { return antes || resta > 0.0f; }
};

enum class Reserva { Normal, Atencao, Critico };
Reserva reserva(float percentual);   // atencao <= 25, critico <= 10

// Um sinal vital: fica 3 s depois de mudar 5 pontos, enquanto <= 25 e 6 s depois de um dano.
struct Sinal {
    float ref = -1.0f;     // < 0: ainda nao visto
    float resta = 0.0f;
    float pisca = 0.0f;    // troca de atencao/critico pisca 3x em 600 ms
    Reserva nivel = Reserva::Normal;
    void passo(float valor, float dt);
    void dano() { resta = 6.0f; }
    bool visivel(float valor) const { return resta > 0.0f || valor <= 25.0f; }
};

struct Aviso {
    std::string texto;
    TipoAviso tipo = TipoAviso::Info;
    float resta = 0.0f;
};

struct FilaAvisos {
    static constexpr int kFila = 3;
    static constexpr float kSemRepetir = 20.0f;
    std::deque<Aviso> fila;                  // o da frente e' o que aparece
    std::map<std::string, float> recentes;   // texto -> segundos ate' poder repetir
    bool empurrar(const std::string& texto, TipoAviso tipo);
    void passo(float dt, bool na_tela);      // escondido por algo maior: espera sem gastar o tempo
    const Aviso* atual() const { return fila.empty() ? nullptr : &fila.front(); }
};

float tempo_de_leitura(const std::string& fala);     // segundos de uma fala do radio na tela

// Radio: uma fala por vez, sem cortar nenhuma, pelo maior entre o tempo de ler e a gravacao. Uma escolha na tela para tudo, e
// a fala continua de onde estava. A de uma cena usa a mesma voz: enquanto ela soa, as daqui esperam.
struct FilaRadio {
    std::deque<Radio> espera;
    Radio atual;             // continua aqui depois de acabar: a legenda some com o texto
    float tempo = 0.0f;      // segundos da atual
    bool no_ar = false;
    bool passo(float dt, bool escolha, bool gravacao);   // true = comecou outra; `gravacao`: ha' uma voz soando
};

// Vida de inimigo: so' em combate, some 4 s depois do ultimo dano e alem de 40 blocos.
constexpr float kVidaInimigoSegundos = 4.0f;
float alfa_vida_inimigo(float desde_o_dano, float distancia);

// Objetivo: abre inteiro quando muda e depois fica na forma compacta.
struct RelogioObjetivo {
    float resta = 0.0f;
    std::string chave;
    bool passo(const Objetivo& o, bool pulso, float dt);   // true = forma inteira
};

// Largura maxima da caixa do objetivo. Ao lado do chefe, so' o que sobra ate' a barra dele (800 no centro).
float largura_do_rastreador(float vw, bool chefe);
bool rastreador_cabe_com_chefe(float vw);

// Disputa de lugar (secao 3): o maior vence, o outro espera ou some.
struct Pedidos {
    bool chefe = false, ondas = false, anuncio = false, aviso = false, planeta = false;
    bool escolha = false, radio = false;
    bool rastreador = false, base = false, combate = false;
    bool rover = false, barra = false;
    bool rastreador_inteiro = false, cabe_com_chefe = false;
};
struct Lugares {
    bool chefe, ondas, anuncio, aviso, planeta;
    float aviso_y;
    bool escolha, radio;
    bool rastreador, base;
    bool rover, barra, maos;
    bool rastreador_inteiro;
};
Lugares disputar(const Pedidos& p);

}  // namespace ui
