#pragma once

// Estado dos menus, partilhado entre a entrada (ui_menu.cpp) e o desenho (menu_screens.cpp).

#include "menu_data.h"
#include "raylib_platform.h"

#include <string>
#include <vector>

namespace ui {

enum class Tela { Titulo, Mundos, Pausa, Configuracoes, Morte, Carregamento, SemControle };
enum class Acao { Continuar, Novo, Carregar, Configuracoes, Sair, Salvar, MenuPrincipal, Retornar };

struct ItemMenu {
    Acao acao;
    const char* texto;
};

enum Aba { kAbaJogo, kAbaVideo, kAbaAudio, kAbaControle, kAbaBotoes, kAbaTeclado, kAbas };
constexpr int kVistasDeBotoes = 3;      // a pe', no rover, nos menus
constexpr float kSegurarApagar = 1.5f;
constexpr float kEntradaMorte = 0.8f;
constexpr float kEsperaMorte = 1.0f;

struct EstadoMenu {
    Tela tela_anterior = Tela::Titulo;
    float idade = 0.0f;                 // segundos na tela atual
    bool mundos_aberto = false;
    bool mundos_novo = false;
    bool config_no_titulo = false;
    float carregamento = -1.0f;         // >= 0: previa do modo de verificacao

    int foco_titulo = 0, foco_pausa = 0, foco_morte = 0, foco_mundo = 0;
    int foco_unico = 0;                 // a tela de um item so'
    int aba = 0;
    int foco_config[kAbas] = {};
    int vista_botoes = 0;
    bool sem_controle = false;          // a pausa veio do controle que se desligou
    bool controle_voltou = false;
    float marca = 0.0f;                 // posicao desenhada do foco da lista (desliza)

    int confirmar = -1;                 // item que espera o segundo Enter
    float segurando_apagar = 0.0f;
    bool apagar_travado = false;        // o foco mudou com o botao de apagar embaixo do dedo
    std::string aviso;
    float aviso_tempo = 0.0f;

    std::vector<Mundo> mundos;
    int mundo_atual = 1;                // slot onde "Salvar jogo" grava
    float salvo_em = -1.0f;             // hora do jogo no ultimo salvar/carregar
};

extern EstadoMenu g_menu;

// Areas clicaveis do ultimo quadro desenhado, em px de referencia.
enum class Alvo { Item, Aba, Opcao, Regua };
struct Area {
    Rectangle r;
    Alvo alvo;
    int indice;
    int valor = 0;
};
extern std::vector<Area> g_areas;

struct Ajuste {
    const char* rotulo;
    const char* ajuda;
    std::vector<const char*> opcoes;    // vazio = regua
    bool* b = nullptr;
    int* i = nullptr;
    float* f = nullptr;
    float min = 0.0f, max = 1.0f, passo = 0.1f;
};

std::vector<Ajuste> ajustes(int aba);
std::vector<ItemMenu> itens_da_tela(Tela tela);
Tela tela_atual();
float escala_menu();
bool progresso_nao_salvo();

void desenhar_carregamento(int largura, int altura, float progresso);
void descarregar_fundo();

}  // namespace ui
