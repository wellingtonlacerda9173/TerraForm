#pragma once

// Partilhado entre os hud_*.cpp: estado de visibilidade, contexto do quadro e pecas comuns.

#include "hud_estado.h"
#include "math_core.h"
#include "ui_canvas.h"

#include <optional>

namespace ui {

enum Vital { Vida, Traje, Agua, Comida, Jato, kVitais };

struct Golpe { float dir_x = 0, dir_z = 0, resta = 0; };

struct HudEstado {
    Pulso pulso;
    Sinal sinal[kVitais];
    Transicao t_sinal[kVitais];
    int hp_antes = -1;

    FilaAvisos avisos;
    Aviso aviso_visto;
    Transicao t_aviso;

    std::deque<Radio> radios;
    Radio radio_visto;
    float radio_tempo = 0;
    Transicao t_radio;

    std::deque<Anuncio> anuncios;
    Anuncio anuncio_visto;
    float anuncio_tempo = 0;
    Transicao t_anuncio;

    std::optional<Escolha> escolha;
    std::optional<Cinema> cinema;
    std::optional<TelaFinal> final;
    std::optional<Ondas> ondas;
    std::optional<Medidor> medidor;
    std::optional<Chefe> chefe;
    std::optional<PainelRover> rover;

    float planeta_resta = 0, base_resta = 0, nome_resta = 0, barra_resta = 0;
    RelogioObjetivo objetivo;
    Transicao t_objetivo_inteiro;
    int fase = -1, item = -1;
    float base_antes[5] = {-1, -1, -1, -1, -1};
    float sem_combate = 100;
    Transicao t_rastreador, t_planeta, t_base, t_nome, t_barra, t_rover;
    Block ultima_ferramenta = Block::Dirt;

    Golpe golpes[3];
    float golpe_timer_antes = 0;

    Lugares lugares{};
};
extern HudEstado g_hud;

struct Quadro {
    float dt = 0;
    float margem = 0;          // faixa lateral vazia acima de 2,4:1
    float mx = -1000, my = -1000;           // o cursor sobre a HUD; com controle nao ha' cursor
    float mira_x = -1000, mira_y = -1000;   // para onde se mira: o cursor ou, com controle, o centro
    bool clique = false;
    int largura = 0, altura = 0;
};
extern Quadro g_q;

// Desenha o que vier dentro do escopo com opacidade e deslocamento da transicao.
struct Camada {
    Camada(float alfa, float dx = 0, float dy = 0);
    ~Camada();
};
float entrada(const Transicao& t);   // 12 px que faltam enquanto entra

bool projetar(const Vec3& mundo, float& x, float& y);   // false atras da camera
bool mouse_em(float x, float y, float w, float h);
bool mouse_no_circulo(float cx, float cy, float r);

struct Instr {
    float larg = 0;       // cauda
    int lado = 1;         // 1 cauda a' direita, -1 a' esquerda
    Color cor = kOsso;
    float a = 1;
    float nivel = 0;
    int partes = 0, acesas = 0;
    float t = 0;          // tamanho do icone (0 = padrao)
    float alfa_icone = 1;
    bool fundo = true;    // false: quem chama ja' desenhou o fundo
};
void instrumento(float x, float y, float r, const char* ic, const Instr& o);

struct Placa {
    std::string rotulo, texto, extra;
    Instr instr;
    bool centro = false;
};
float largura_placa(const Placa& p);   // largura da cauda
void placa(float x, float y, const char* ic, const Placa& p);

struct Elemento { Block bloco; const char* nome; const char* icone; Color cor; };
const Elemento* elemento(Block b);
const char* icone_do_modulo(Block b);
struct Parcela { Block bloco; int quanto; };
std::vector<Parcela> parcelas(const CraftCost& custo);     // so' o que custa alguma coisa

struct Tecla { std::string tecla, texto; };         // tecla: um marcador de acao (action_text.h), ou nada
// Capsula com uma ou mais teclas lado a lado; x,y e' o centro da primeira tecla.
void capsula_de_teclas(float x, float y, const std::vector<Tecla>& itens, Color cor, bool centrar);

void desenhar_satelites();
void desenhar_rastreador(const Objetivo& o);
void desenhar_planeta();
void desenhar_base();
void desenhar_marcadores(const Objetivo& o);
void desenhar_obras();
void desenhar_interacao();
void desenhar_dica();
void desenhar_maos();
void desenhar_barra();
void desenhar_coleta();
void desenhar_aviso();
void desenhar_vida_inimigos();
void desenhar_numeros_de_dano();
void desenhar_dano();
void desenhar_mira();
void desenhar_radio();
void desenhar_anuncio();
void desenhar_escolha();
void desenhar_cinema();
void desenhar_final();
void desenhar_pular(float x, float y, float segurado);      // "Segure para pular", com o anel a' direita
void desenhar_ondas();
void desenhar_medidor();
void desenhar_chefe();
void desenhar_rover();

}  // namespace ui
