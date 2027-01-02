#include "action_text.h"
#include "hud.h"
#include "menu_state.h"
#include "ui_canvas.h"

#include "../ui_menu.h"

#include "actions.h"
#include "game_clock.h"
#include "game_state.h"
#include "input.h"
#include "math_core.h"
#include "player_physics.h"
#include "user_paths.h"
#include "version.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

extern float g_day_time;
extern float g_temperature;
extern float g_atmosphere;
extern float g_co2_level;
extern float g_terraform;
extern TerraPhase g_phase;
extern float g_player_oxygen;
extern int g_base_x;
extern int g_base_y;
extern GameSettings g_settings;

namespace ui {
namespace {

Texture2D g_fundo{};
std::array<Texture2D, 2> g_desenho{};       // o controle em linhas brancas: Xbox e PlayStation

// Arte dos menus fora do jogo.
void fundo_titulo() {
    if (!g_fundo.id) {
        g_fundo = LoadTexture((exe_dir() + "assets/ui/titulo.jpg").c_str());
        SetTextureFilter(g_fundo, TEXTURE_FILTER_BILINEAR);
    }
    imagem_cobrindo(g_fundo);
}

void area(float x, float y, float w, float h, Alvo alvo, int indice, int valor = 0) {
    g_areas.push_back({{x, y, w, h}, alvo, indice, valor});
}

// Os menus foram desenhados para 1080 de altura. Com a escala acima de 100% a tela logica encolhe: as
// posicoes verticais encolhem junto, e so' o que e' desenhado (texto, icones) cresce.
float alt(float y) { return y * std::min(1.0f, vh() / 1080.0f); }

// Lista com escala lateral dos menus; `descricao` e' a do item focado ou armado.
void lista_de_itens(float y, const std::vector<ItemMenu>& itens, int foco, float passo, const std::string& descricao) {
    std::vector<ItemLista> l;
    for (const ItemMenu& it : itens) l.push_back({it.texto});
    if (foco < (int)l.size()) l[foco].d = descricao;
    lista(kMargemMenu, y, l, foco, g_menu.marca, passo);
    for (int i = 0; i < (int)itens.size(); ++i) {
        area(kMargemMenu, y + i * passo - std::max(48.0f, passo) * 0.5f, 520, std::max(48.0f, passo), Alvo::Item, i);
    }
}

std::string aviso_de_perda(const char* fim) { return std::string("O que não foi salvo se perde. ") + fim; }

void tela_titulo() {
    fundo_titulo();
    deg_h(0, 0, 1540, vh(), kTinta, 0.91f, 0);
    deg_v(0, vh() - 260, vw(), 260, kTinta, 0, 0.55f);

    const int recente = mundo_mais_recente(g_menu.mundos);
    marca(96, alt(296), kTxMarca, recente >= 0 ? (float)g_menu.mundos[recente].terraformacao : 0.0f);
    regua(96, alt(344), 800, 80, 10, [](int i) { return Marca{kOsso, 0.8f * (1 - i / 84.0f)}; }, 7, 13);
    txt("312 pessoas em hibernação. Um planeta para acordar.", 96, alt(396), {kTxCorpo, kOsso2});

    const std::vector<ItemMenu> itens = itens_da_tela(Tela::Titulo);
    std::string descricao;
    if (recente >= 0 && g_menu.foco_titulo == 0) {
        const Mundo& m = g_menu.mundos[recente];
        descricao = "Mundo " + std::to_string(recente + 1) + "  ·  " + dado_missao(m) + "  ·  Sol " +
                    std::to_string(m.sol);
    }
    lista_de_itens(alt(520), itens, g_menu.foco_titulo, alt(72), descricao);

    txt(kGameVersion, vw() - kMargemHud, vh() - 54, {kTxRotulo, kOsso2, 1});
    rodape({{"{escolher}", "escolher"}, {"{confirmar}", "confirmar"}});
}

void linha_de_mundo(int i, float y, bool foco) {
    const float x = kMargemMenu, cx = x + 118;
    const Mundo& m = g_menu.mundos[i];
    const Color nome = foco ? kOsso : kOsso2;
    if (foco) marca_foco(x, y);
    else linha(x, y, x + 20, y, 2, kOsso, 0.75f);
    if (i < (int)g_menu.mundos.size() - 1) {
        for (int k = 1; k < 5; ++k) linha(x, y + k * 24.4f, x + 10, y + k * 24.4f, 2, kOsso, 0.35f);
    }
    area(x, y - 61, 1100, 122, Alvo::Item, i);

    const Aro pequeno{0, 360, 2.2f, 7, 10, false};
    if (m.existe) {
        aro(cx, y, 34, 30, 5, aceso(m.terraformacao / 100.0f, 30, kLume), pequeno);
        txt(std::to_string(m.terraformacao) + "%", cx, y + 6, {kTxRotulo, kOsso, 0.5f});
        txt("Mundo " + std::to_string(i + 1), cx + 62, y - 2, {kTxItem, nome});
        const bool armado = g_menu.confirmar == i;
        txt(armado ? aviso_de_perda("Confirme de novo para carregar.") : dado_missao(m), cx + 62, y + 28,
            {kTxApoio, armado ? kAmbar : kOsso2});
        if (!armado) {
            txt("Sol " + std::to_string(m.sol), cx + 500, y + 7, {kTxApoio, kOsso2});
            txt(m.data, cx + 620, y + 7, {kTxApoio, kOsso2});
        }
        if (foco && g_menu.segurando_apagar > 0.0f && !dicas_de_controle()) {   // no controle o anel enche no botao
            anel(cx, y, 44, 48, 0, 360 * g_menu.segurando_apagar / kSegurarApagar, kSinal);
        }
        return;
    }
    aro(cx, y, 34, 30, 5, [](int) { return Marca{kOsso, 0.3f}; }, pequeno);
    icone("novo_mundo", cx, y, 26, foco ? kLume : kOsso2);
    txt("Vazio", cx + 62, y + 8, {kTxItem, nome});
    if (!foco || !g_menu.mundos_novo) return;
    static const char* kDificuldades[] = {"Fácil", "Normal", "Difícil"};
    float c = cx + 240;
    for (int k = 0; k < 3; ++k) {
        const bool e = k == g_settings.difficulty;
        anel(c + 9, y, 7.4f, 9.4f, 0, 360, e ? kLume : kOsso, e ? 1.0f : 0.6f);
        if (e) disco(c + 9, y, 5, kLume);
        const float w = txt(kDificuldades[k], c + 28, y + 8, {kTxCorpo, e ? kOsso : kOsso2});
        // Antes da linha inteira: a primeira area que contem o ponteiro ganha.
        g_areas.insert(g_areas.begin(), {{c, y - 24, 28 + w, 48}, Alvo::Opcao, i, k});
        c += 28 + w + 36;
    }
}

void tela_mundos(bool em_jogo) {
    if (!em_jogo) fundo_titulo();
    ret(0, 0, vw(), vh(), kTinta, 0.30f);
    deg_h(0, 0, 1760, vh(), kTinta, 0.93f, 0);
    txt(g_menu.mundos_novo ? "Novo mundo" : "Carregar mundo", 96, alt(130), {kTxTela});
    for (int i = 0; i < (int)g_menu.mundos.size(); ++i) linha_de_mundo(i, alt(250.0f + i * 122), i == g_menu.foco_mundo);
    if (g_menu.mundos_novo) {
        rodape({{"{escolher}", "escolher"}, {"{ajustar}", "dificuldade"}, {"{confirmar}", "começar"}, {"{voltar}", "voltar"}});
    } else {
        const float apagando = dicas_de_controle() ? g_menu.segurando_apagar / kSegurarApagar : 0.0f;
        const std::string apagar = apagando > 0.0f ? "apagando Mundo " + std::to_string(g_menu.foco_mundo + 1) : "segure para apagar";
        rodape({{"{escolher}", "escolher"}, {"{confirmar}", "carregar"}, {"{apagar}", apagar.c_str(), apagando}, {"{voltar}", "voltar"}});
    }
}

std::string descricao_ao_sair() {
    return g_menu.confirmar == (int)Acao::MenuPrincipal ? aviso_de_perda("Confirme de novo para sair.") : "";
}

void tela_pausa() {
    ret(0, 0, vw(), vh(), kTinta, 0.34f);
    deg_h(0, 0, 1100, vh(), kTinta, 0.90f, 0);
    deg_h(vw() - 900, 0, 900, vh(), kTinta, 0, 0.84f);

    txt("Pausa", 96, alt(130), {kTxTela});
    txt(dado_etapa_atual(), 96, alt(170), {kTxApoio, kOsso2});
    txt(dado_missao_atual(), 96, alt(200), {kTxApoio, kOsso2});
    if (const Objetivo o = objetivo_atual(); o.ativo) {
        icone_sombra(o.secundario ? "missao_secundaria" : "missao_principal", 108, alt(232), 24, kLume);
        float y = alt(239);
        for (const std::string& linha : quebra(o.contador.empty() ? o.texto : o.texto + "  ·  " + o.contador, kTxApoio, 640)) {
            txt(linha, 132, y, {kTxApoio});
            y += 26;
        }
    }
    lista_de_itens(alt(300), itens_da_tela(Tela::Pausa), g_menu.foco_pausa, alt(66),
                   descricao_ao_sair());

    const float cx = vw() - 330;
    medidor(cx, alt(310), alt(160), (int)g_terraform, "terraformado", false);
    txt(dado_fase((int)g_phase), cx, alt(552), {kTxCorpo, kOsso, 0.5f});
    txt("Sol " + std::to_string(dado_sol(g_day_time)) + "  ·  " + dado_relogio(g_day_time), cx, alt(584),
        {kTxApoio, kOsso2, 0.5f});

    char temperatura[24];
    const int graus = (int)std::lround(g_temperature);
    std::snprintf(temperatura, sizeof(temperatura), "%s%d °C", graus < 0 ? "–" : "", std::abs(graus));
    const struct { const char* ic; std::string valor; const char* nome; } quadro[] = {
        {"temperatura", temperatura, "Temperatura"},
        {"atmosfera", std::to_string((int)g_atmosphere) + "%", "Atmosfera"},
        {"co2", std::to_string((int)g_co2_level) + "%", "CO₂"},
    };
    for (int i = 0; i < 3; ++i) {
        const float x = cx + (i - 1) * 168;
        icone_sombra(quadro[i].ic, x, alt(652), 30, kOsso);
        num(quadro[i].valor, x, alt(700), {kTxCorpo, kOsso, 0.5f});
        txt(quadro[i].nome, x, alt(728), {kTxRotulo, kOsso2, 0.5f});
    }
    rodape({{"{escolher}", "escolher"}, {"{confirmar}", "confirmar"}, {"{voltar}", "voltar ao jogo"}});
}

// A partida parou porque o controle em uso se desligou.
void tela_sem_controle() {
    const bool voltou = g_menu.controle_voltou;
    ret(0, 0, vw(), vh(), kTinta, 0.44f);
    deg_h(0, 0, 1300, vh(), kTinta, 0.90f, 0);
    const float cx = 190, cy = alt(250);
    aro(cx, cy, 80, 60, 5, [voltou](int) { return voltou ? Marca{kLume, 1.0f} : Marca{kOsso, 0.34f}; }, {0, 360, 2.2f, 8, 13, false});
    icone(voltou ? "jogo" : "controle_fora", cx, cy, 72, voltou ? kLume : kOsso);
    txt(voltou ? "Controle de volta" : "Controle desconectado", 96, alt(432), {kTxTitulo});
    txt(voltou ? "O jogo espera por você." : "O jogo está parado. Ligue o controle de novo para continuar.", 96, alt(478),
        {kTxCorpo, kOsso2});
    lista_de_itens(alt(580), itens_da_tela(Tela::SemControle), g_menu.foco_unico, alt(72), descricao_ao_sair());
    rodape({{"{escolher}", "escolher"}, {"{confirmar}", "confirmar"}});
}

struct Comando {
    const char* tecla;
    const char* texto;
};

void quadro_de_teclas() {
    static const Comando kTeclas[] = {
        {"W A S D", "Andar"}, {"Shift", "Correr"}, {"Espaço", "Pular; segure para o jato"}, {"Ctrl", "Descer"},
        {"#mouse_roda", "Botão do meio gira a câmera; roda aproxima"}, {"#mouse_esq", "Minerar ou atirar; segure para carregar"},
        {"#mouse_dir", "Colocar o elemento em mãos"}, {"1 a 6", "Escolher elemento"},
        {"P", "Ferramenta ou pistola"}, {"E", "Interagir e minerar"}, {"V", "Entrar e sair, também do rover"}, {"Q", "Olhar o pulso"},
        {"T", "Scanner"}, {"B", "Construção"}, {"M", "Mapa"}, {"H", "Voltar à base"},
        {"F", "Reparar o traje; no rover, o casco"}, {"G", "Refinar"}, {"N", "Fabricar componentes"}, {"F5  F9", "Salvar e carregar"},
        {"R", "Aprimorar módulo; no rover, desvirar"}, {"U", "Aprimorar a pistola"}, {"+  -", "Zoom do mapa local"},
        {"L", "Farol do rover"}};
    const bool estreita = vw() < 1850.0f;
    const int linhas = estreita ? 12 : 8;
    const float coluna = estreita ? 600.0f : 620.0f, passo = estreita ? alt(52.0f) : alt(60.0f);
    int i = 0;
    for (const Comando& c : kTeclas) {
        dica(96.0f + (i / linhas) * coluna, alt(310.0f) + (i % linhas) * passo, c.tecla, c.texto, kOsso);
        ++i;
    }
}

std::string valor_da_regua(const Ajuste& a) {
    char s[16];
    if (a.f == &g_settings.camera_sensitivity) {
        std::snprintf(s, sizeof(s), "%d,%02d", (int)std::lround(*a.f * 100) / 100, (int)std::lround(*a.f * 100) % 100);
    } else {
        std::snprintf(s, sizeof(s), "%d%%", (int)std::lround(*a.f * 100));
    }
    return s;
}

void linha_de_ajuste(const Ajuste& a, int i, float y, float passo, bool foco) {
    constexpr float kX = 600, kW = 520;
    const Color cor = foco ? kOsso : kOsso2;
    if (foco) {
        linha(96, y, 132, y, 3.4f, kLume);
        tri(132, y - 6, 142, y, 132, y + 6, kLume);
    }
    txt(a.rotulo, foco ? 156.0f : 96.0f, y + 9, {kTxCorpo + 2, cor});
    const float alto = std::max(alt(48.0f), passo);
    if (a.opcoes.empty()) {
        const int n = (int)std::lround((a.max - a.min) / a.passo);
        controle(kX, y + 6, kW, n, n == 22 ? 11 : n == 12 ? 4 : 5, (*a.f - a.min) / (a.max - a.min), foco);
        num(valor_da_regua(a), kX + kW + 36, y + 9, {kTxCorpo, cor});
        if (foco) {
            icone("seta_esq", kX - 30, y, 22, kLume);
            icone("seta_dir", kX + kW + 118, y, 22, kLume);
            area(kX - 48, y - 24, 36, 48, Alvo::Regua, i, -1);
            area(kX + kW + 100, y - 24, 36, 48, Alvo::Regua, i, 1);
        }
        area(kX, y - alto * 0.5f, kW, alto, Alvo::Regua, i);
    } else {
        float x = kX;
        const int escolhida = a.b ? (*a.b ? 1 : 0) : *a.i;
        for (int k = 0; k < (int)a.opcoes.size(); ++k) {
            const bool s = k == escolhida;
            anel(x + 9, y, 7.4f, 9.4f, 0, 360, s ? kLume : kOsso, s ? 1.0f : 0.6f);
            if (s) disco(x + 9, y, 5, kLume);
            const float w = txt(a.opcoes[k], x + 28, y + 9, {kTxCorpo, s ? kOsso : kOsso2});
            area(x, y - alto * 0.5f, 28 + w + 20, alto, Alvo::Opcao, i, k);
            x += 28 + w + 40;
        }
    }
    area(96, y - alto * 0.5f, 480, alto, Alvo::Item, i);
}

// ---- Aba Controle: o teste ao vivo ----
// O controle de quem joga ou, com o teclado em uso, o primeiro que estiver ligado. -1 = nenhum.
int controle_ligado() {
    if (pad_of() >= 0) return pad_of();
    for (int pad = 0; pad < kPadCount; ++pad)
        if (pad_connected(pad)) return pad;
    return -1;
}

void teste_do_analogico(float cx, float cy, Vec2 curso, const char* nome) {
    constexpr float r = 98.0f, kAlcance = 0.9f;
    const float zona = g_settings.pad_dead_zone, apontado = std::atan2(curso.x, -curso.y) * RAD2DEG;
    const bool vivo = vec2_length(curso) > zona;
    const Color cor = vivo ? kLume : kOsso;
    disco(cx, cy, r * 1.14f, kTinta, 0.60f);
    anel(cx, cy, r * 1.14f - 1.4f, r * 1.14f, 0, 360, kOsso, 0.20f);
    aro(cx, cy, r, 40, 10, [=](int i) {
        const bool perto = vivo && std::fabs(std::remainder(i * 9.0f - apontado, 360.0f)) < 14.0f;
        return perto ? Marca{kLume, 1.0f} : Marca{kOsso, 0.5f};
    }, {0, 360, 2.2f, 8, 14, false});
    disco(cx, cy, r * zona, kOsso, 0.16f);
    anel(cx, cy, r * zona - 1, r * zona + 1, 0, 360, kOsso, 0.75f);
    const float x = cx + curso.x * r * kAlcance, y = cy + curso.y * r * kAlcance;
    linha(cx, cy, x, y, 2, cor, 0.7f);
    disco(x, y, 9, kTinta, 0.8f);
    disco(x, y, 6.5f, cor);
    txt(nome, cx, cy + r * 1.14f + 32, {kTxApoio, kOsso2, 0.5f});
}

void teste_do_controle() {
    if (vw() <= 1700.0f) return;
    const float x = vw() - 96 - 516;
    const int pad = controle_ligado();
    if (pad < 0) {
        icone("controle_fora", x + 250, 470, 96, kOsso2);
        txt("Nenhum controle ligado", x + 250, 566, {kTxCorpo, kOsso, 0.5f});
        txt("Ligue um a qualquer momento.", x + 250, 598, {kTxApoio, kOsso2, 0.5f});
        return;
    }
    txt("TESTE AQUI", x, 326, {kTxRotulo, kOsso2, 0, 2});
    teste_do_analogico(x + 112, 466, {pad_axis(pad, GAMEPAD_AXIS_LEFT_X), pad_axis(pad, GAMEPAD_AXIS_LEFT_Y)}, "Esquerdo");
    teste_do_analogico(x + 388, 466, {pad_axis(pad, GAMEPAD_AXIS_RIGHT_X), pad_axis(pad, GAMEPAD_AXIS_RIGHT_Y)}, "Direito");
    txt("Dentro do círculo do meio o jogo não sente nada.", x, 648, {kTxApoio, kOsso2});
    constexpr int kGatilhos[2][2] = {{GAMEPAD_BUTTON_LEFT_TRIGGER_2, GAMEPAD_AXIS_LEFT_TRIGGER},
                                     {GAMEPAD_BUTTON_RIGHT_TRIGGER_2, GAMEPAD_AXIS_RIGHT_TRIGGER}};
    for (int i = 0; i < 2; ++i) {
        const float y = 722.0f + i * 66, v = pad_axis(pad, kGatilhos[i][1]);
        botao(kGatilhos[i][0], x + 18, y - 6, 34);
        regua(x + 52, y + 4, 320, 20, 5, aceso(v, 20, kLume), 10, 18, 2.4f);
        num(std::to_string((int)std::lround(v * 100)) + "%", x + 400, y + 4, {kTxApoio});
    }
}

// ---- Aba Botões: o controle desenhado e, em volta, o que cada botão faz ----
constexpr int kSul = GAMEPAD_BUTTON_RIGHT_FACE_DOWN, kLeste = GAMEPAD_BUTTON_RIGHT_FACE_RIGHT, kOeste = GAMEPAD_BUTTON_RIGHT_FACE_LEFT,
              kNorte = GAMEPAD_BUTTON_RIGHT_FACE_UP, kL1 = GAMEPAD_BUTTON_LEFT_TRIGGER_1, kR1 = GAMEPAD_BUTTON_RIGHT_TRIGGER_1,
              kL2 = GAMEPAD_BUTTON_LEFT_TRIGGER_2, kR2 = GAMEPAD_BUTTON_RIGHT_TRIGGER_2, kL3 = GAMEPAD_BUTTON_LEFT_THUMB,
              kR3 = GAMEPAD_BUTTON_RIGHT_THUMB, kView = GAMEPAD_BUTTON_MIDDLE_LEFT, kMenu = GAMEPAD_BUTTON_MIDDLE_RIGHT,
              kCima = GAMEPAD_BUTTON_LEFT_FACE_UP, kBaixo = GAMEPAD_BUTTON_LEFT_FACE_DOWN;

// Onde cada peça fica no desenho de 640 x 420, no Xbox e no PlayStation. Tamanho 0: já está nas linhas do desenho.
struct Peca { int botao; Vector2 em[2]; float tamanho; };
constexpr Peca kPecas[] = {
    {kSul, {{464, 184}, {484, 186}}, 38}, {kLeste, {{500, 148}, {520, 150}}, 38}, {kOeste, {{428, 148}, {448, 150}}, 38},
    {kNorte, {{464, 112}, {484, 114}}, 38}, {kAnalogicoE, {{176, 148}, {232, 238}}, 66}, {kAnalogicoD, {{392, 236}, {408, 238}}, 66},
    {kCruz, {{248, 236}, {156, 150}}, 84}, {kView, {{286, 148}, {227, 94}}, 26}, {kMenu, {{354, 148}, {413, 94}}, 26},
    {kL1, {{150, 74}, {150, 60}}, 0}, {kR1, {{490, 74}, {490, 60}}, 0}, {kL2, {{158, 26}, {146, 22}}, 0}, {kR2, {{482, 26}, {494, 22}}, 0},
};
Vector2 lugar_da_peca(int botao, int tipo) {
    return std::find_if(std::begin(kPecas), std::end(kPecas), [botao](const Peca& p) { return p.botao == botao; })->em[tipo];
}

struct Funcao { int botao; const char* texto; };
struct Grupo {
    int peca;
    float folga;                        // do centro da peça até onde a linha encosta
    std::vector<Funcao> funcoes;
};
struct Vista {
    const char* nome;
    std::vector<Grupo> esquerda, direita;
    const char* view;
    const char* menu;
};
const Vista& vista_de_botoes(int i) {
    static const Vista kVistas[kVistasDeBotoes] = {
        {"A pé",
         {{kL2, 20, {{kL2, "Mirar; posicionar o bloco"}}}, {kL1, 40, {{kL1, "Roda de ações (segurar)"}}},
          {kAnalogicoE, 42, {{kAnalogicoE, "Andar"}, {kL3, "Correr"}}},
          {kCruz, 46, {{kCima, "Olhar o pulso"}, {kCruzH, "Trocar de elemento"}, {kBaixo, "Scanner"}}}},
         {{kR2, 20, {{kR2, "Minerar, atirar, colocar"}, {kR2, "Carregar o tiro (segurar)"}}}, {kR1, 40, {{kR1, "Ferramenta ou pistola"}}},
          {kLeste, 24, {{kNorte, "Entrar e sair"}, {kLeste, "Construção; mergulhar"}, {kOeste, "Interagir (segurar)"}, {kSul, "Pular; jato (segurar)"}}},
          {kAnalogicoD, 42, {{kAnalogicoD, "Olhar em volta"}, {kR3, "Distância da câmera"}}}},
         "Mapa", "Pausa"},
        {"No rover",
         {{kL2, 20, {{kL2, "Frear; parado, dar ré"}}}, {kL1, 40, {{kL1, "Roda de ações (segurar)"}}},
          {kAnalogicoE, 42, {{kAnalogicoEH, "Virar"}}}, {kCruz, 46, {{kCima, "Olhar o pulso"}, {kBaixo, "Scanner"}}}},
         {{kR2, 20, {{kR2, "Acelerar"}}}, {kR1, 40, {{kR1, "Farol"}}},
          {kLeste, 24, {{kNorte, "Sair do rover"}, {kLeste, "Construção"}, {kSul, "Freio de mão"}}},
          {kAnalogicoD, 42, {{kAnalogicoD, "Olhar em volta"}, {kR3, "Distância da câmera"}}}},
         "Mapa", "Pausa"},
        {"Nos menus",
         {{kL2, 20, {{kL2, "Afastar o mapa"}}}, {kL1, 40, {{kL1, "Aba anterior"}}},
          {kAnalogicoE, 42, {{kAnalogicoE, "Escolher; mover o mapa"}}}, {kCruz, 46, {{kCruz, "Escolher e ajustar"}}}},
         {{kR2, 20, {{kR2, "Aproximar o mapa"}}}, {kR1, 40, {{kR1, "Próxima aba"}}},
          {kLeste, 24, {{kNorte, "Apagar (segurar)"}, {kLeste, "Voltar"}, {kOeste, "Remover marcador"}, {kSul, "Confirmar"}}}},
         "Fechar o mapa", "Voltar ao jogo"},
    };
    return kVistas[i];
}

// Lugar e tamanho do desenho na tela: `k` leva das medidas dele para as da tela, `f` é quanto a tela o encolheu.
struct Moldura { float x, y, k, f; int tipo; };

void legenda_do_lado(const Moldura& m, std::vector<Grupo> grupos, float lado) {
    const float passo = 48 * m.f, vao = 22 * m.f, texto = (kTxCorpo - 2) * m.f;
    // De cima para baixo como no controle: assim as linhas nunca se cruzam.
    std::sort(grupos.begin(), grupos.end(), [&](const Grupo& a, const Grupo& b) { return lugar_da_peca(a.peca, m.tipo).y < lugar_da_peca(b.peca, m.tipo).y; });
    float alto = vao * (grupos.size() - 1);
    for (const Grupo& g : grupos) alto += g.funcoes.size() * passo;
    const float gx = lado < 0 ? m.x - 44 * m.f : m.x + 640 * m.k + 44 * m.f, kx = gx - lado * 30 * m.f;
    float y = m.y + 210 * m.k - alto / 2 + passo / 2;
    for (const Grupo& g : grupos) {
        const float y0 = y, y1 = y + (g.funcoes.size() - 1) * passo, meio = (y0 + y1) / 2;
        for (const Funcao& f : g.funcoes) {
            botao(f.botao, gx, y, 34 * m.f);
            txt(f.texto, gx + lado * 32 * m.f, y + 8 * m.f, {texto, kOsso, lado < 0 ? 1.0f : 0.0f});
            y += passo;
        }
        if (g.funcoes.size() > 1) linha(kx, y0 - 14 * m.f, kx, y1 + 14 * m.f, 2, kOsso, 0.45f);
        const Vector2 peca = lugar_da_peca(g.peca, m.tipo);
        const float px = m.x + (peca.x + lado * g.folga) * m.k, py = m.y + peca.y * m.k, dobra = kx - lado * 16 * m.f;
        linha(kx, meio, dobra, meio, 1.8f, kOsso, 0.45f);
        linha(dobra, meio, px, py, 1.8f, kOsso, 0.45f);
        disco(px, py, 3.4f, kOsso);
        y += vao;
    }
}

void legenda_de_cima(const Moldura& m, int codigo, const char* texto, float lado) {
    const Vector2 peca = lugar_da_peca(codigo, m.tipo);
    const float x = m.x + (320 + lado * 62) * m.k, y = m.y - 26 * m.f;
    botao(codigo, x, y, 34 * m.f);
    txt(texto, x + lado * 28 * m.f, y + 8 * m.f, {(kTxCorpo - 2) * m.f, kOsso, lado < 0 ? 1.0f : 0.0f});
    linha(x, y + 21 * m.f, x, y + 34 * m.f, 1.8f, kOsso, 0.45f);
    linha(x, y + 34 * m.f, m.x + peca.x * m.k, m.y + (peca.y - 14) * m.k, 1.8f, kOsso, 0.45f);
}

void quadro_de_botoes() {
    float x = 96;
    const float y = alt(300);
    botao(kCruzH, x + 15, y, 30);
    x += 52;
    for (int i = 0; i < kVistasDeBotoes; ++i) {
        const bool e = i == g_menu.vista_botoes;
        anel(x + 9, y, 7.4f, 9.4f, 0, 360, e ? kLume : kOsso, e ? 1.0f : 0.6f);
        if (e) disco(x + 9, y, 5, kLume);
        const float w = txt(vista_de_botoes(i).nome, x + 28, y + 9, {kTxCorpo, e ? kOsso : kOsso2});
        area(x, y - 24, 28 + w + 20, 48, Alvo::Opcao, 0, i);
        x += 28 + w + 40;
    }

    const int tipo = pad_style() == PadStyle::PlayStation ? 1 : 0;
    Texture2D& desenho = g_desenho[(size_t)tipo];
    if (!desenho.id) {
        desenho = LoadTexture((exe_dir() + "assets/ui/" + (tipo ? "controle_play.png" : "controle_xbox.png")).c_str());
        GenTextureMipmaps(&desenho);
        SetTextureFilter(desenho, TEXTURE_FILTER_TRILINEAR);
    }
    const float f = std::min({1.0f, vw() / 1560.0f, vh() / 1080.0f}), k = 1.12f * f;
    const Moldura m{vw() / 2 - 320 * k, alt(424), k, f, tipo};
    imagem(desenho, m.x, m.y, 640 * k, 420 * k);
    for (const Peca& p : kPecas)
        if (p.tamanho > 0) botao(p.botao, m.x + p.em[tipo].x * k, m.y + p.em[tipo].y * k, p.tamanho * k);
    const Vista& v = vista_de_botoes(g_menu.vista_botoes);
    legenda_do_lado(m, v.esquerda, -1);
    legenda_do_lado(m, v.direita, 1);
    legenda_de_cima(m, kView, v.view, -1);
    legenda_de_cima(m, kMenu, v.menu, 1);
}

void lista_de_ajustes(const std::vector<Ajuste>& linhas) {
    const float passo = alt(std::min(88.0f, std::floor(616.0f / linhas.size()))), topo = alt(310);
    const int foco = g_menu.foco_config[g_menu.aba];
    for (int i = 0; i < (int)linhas.size(); ++i) linha_de_ajuste(linhas[i], i, topo + i * passo, passo, i == foco);
    if (foco < (int)linhas.size()) txt(linhas[foco].ajuda, 96, topo + linhas.size() * passo + alt(18), {kTxApoio, kOsso2});
}

void tela_configuracoes(bool em_jogo) {
    static const struct { const char* ic; const char* nome; } kNomesAbas[kAbas] = {
        {"engrenagem", "Jogo"}, {"video", "Vídeo"}, {"audio", "Áudio"}, {"jogo", "Controle"}, {"botoes", "Botões"}, {"controles", "Teclado"}};
    const bool botoes = g_menu.aba == kAbaBotoes, larga = botoes || g_menu.aba == kAbaTeclado || g_menu.aba == kAbaControle;
    if (!em_jogo) fundo_titulo();
    ret(0, 0, vw(), vh(), kTinta, botoes ? 0.70f : 0.34f);
    deg_h(0, 0, larga ? 2800.0f : 1720.0f, vh(), kTinta, 0.93f, 0);
    txt("Configurações", 96, alt(130), {kTxTela});

    float x = 96;
    for (int i = 0; i < kAbas; ++i) {
        const bool e = i == g_menu.aba;
        const float w = 40 + medir(kNomesAbas[i].nome, kTxCorpo);
        const float y = alt(198);
        icone(kNomesAbas[i].ic, x + 14, y, 28, e ? kLume : kOsso2);
        txt(kNomesAbas[i].nome, x + 40, y + 9, {kTxCorpo, e ? kOsso : kOsso2});
        if (e) regua(x, y + 38, w, 12, 12, [](int) { return Marca{kLume, 1}; }, 6, 6, 2.4f);
        else linha(x, y + 37, x + w, y + 37, 2, kOsso, 0.25f);
        area(x, y - 22, w, 60, Alvo::Aba, i);
        x += w + 44;
    }

    const char* canto = "Tudo é salvo na hora";
    if (botoes) {
        quadro_de_botoes();
        rodape({{"{abas}", "trocar de aba"}, {"{ajustar}", "a pé, no rover, nos menus"}, {"{voltar}", "voltar"}});
        canto = controle_ligado() < 0 ? "Nenhum controle ligado"
                : pad_style() == PadStyle::PlayStation ? "Controle PlayStation conectado" : "Controle Xbox conectado";
    } else if (g_menu.aba == kAbaTeclado) {
        quadro_de_teclas();
        rodape({{"{abas}", "trocar de aba"}, {"{voltar}", "voltar"}});
    } else {
        lista_de_ajustes(ajustes(g_menu.aba));
        if (g_menu.aba == kAbaControle) teste_do_controle();
        rodape({{"{abas}", "trocar de aba"}, {"{escolher}", "escolher"}, {"{ajustar}", "ajustar"}, {"{voltar}", "voltar"}});
    }
    txt(canto, vw() - 96, vh() - 55, {kTxApoio, kOsso2, 1});
}

void tela_morte() {
    ret(0, 0, vw(), vh(), kTinta, 0.30f);
    deg_h(0, 0, 1240, vh(), kTinta, 0.90f, 0);
    const float cx = 190, cy = alt(250);
    const int ar = (int)std::max(0.0f, g_player_oxygen);
    aro(cx, cy, 80, 60, 5, aceso(ar / 100.0f, 60, kOsso, 0.95f, 0.34f), {0, 360, 2.2f, 8, 13, true});
    tri(cx - 7, cy - 90, cx + 7, cy - 90, cx, cy - 74, kSinal);
    icone("oxigenio", cx, cy - 14, 40, kOsso2);
    num(std::to_string(ar), cx, cy + 36, {kTxItem, kOsso, 0.5f});

    const float dx = g_player.pos.x - g_base_x, dy = g_player.pos.y - g_base_y;
    txt("Você não voltou", 96, alt(432), {kTxTitulo});
    txt(dado_causa_da_morte((int)std::sqrt(dx * dx + dy * dy)), 96, alt(478), {kTxCorpo, kOsso2});

    std::string ponto;
    const int slot = g_menu.mundo_atual - 1;
    if (g_menu.foco_morte == 0 && slot < (int)g_menu.mundos.size()) ponto = dado_ponto_de_retorno(g_menu.mundos[slot]);
    lista_de_itens(alt(580), itens_da_tela(Tela::Morte), g_menu.foco_morte, alt(78), ponto);
    rodape({{"{escolher}", "escolher"}, {"{confirmar}", "confirmar"}});
}

void aviso_do_menu() {
    if (g_menu.aviso_tempo <= 0.0f) return;
    const float w = medir(g_menu.aviso, kTxCorpo) + 56, x = (vw() - w) * 0.5f;
    capsula(x, 40, w, 50, 0.85f);
    txt(g_menu.aviso, vw() * 0.5f, 73, {kTxCorpo, kOsso, 0.5f, 0, 1, false});
}

}  // namespace

void desenhar_carregamento(int largura, int altura, float progresso) {
    static const char* kDicas[] = {
        "O aro do seu pulso é o seu ar. Quando as marcas ficam âmbar, comece a voltar.",
        "Segure {pulso} para ver corpo, base e planeta.",
        "<Aperte {base} para voltar à base.|Segure {roda} e escolha Voltar à base.>",
        "Gelo vira água, e água vira oxigênio.",
        "O scanner {scanner} aponta a jazida mais próxima.",
        "<Segure o botão do meio para girar a câmera.|Clique o analógico direito para mudar a distância da câmera.>",
        "<No mapa, clique para marcar um lugar.|No mapa, {marcar} marca um lugar.>",
        "Uma Oficina conserta os módulos avariados.",
        "Meteoro que cai deixa ferro na cratera.",
        "O frio não mata. A falta de ar, sim.",
        "<Aperte {traje} para remendar o traje em qualquer lugar.|Segure {roda} para remendar o traje em qualquer lugar.>",
        "O jato gasta combustível. Guarde um pouco para descer.",
        "Bruto é lento. Ande em círculo e atire.",
        "Os registros da Aurora contam o que aconteceu."};
    const float v = std::clamp(progresso, 0.0f, 1.0f);
    const char* etapa = v < 0.10f ? "Preparando o mundo"
                      : v < 0.38f ? "Esculpindo o relevo"
                      : v < 0.65f ? "Abrindo crateras"
                      : v < 0.80f ? "Espalhando minérios"
                      : v < 0.95f ? "Montando a base"
                                  : "Quase lá";

    comecar(largura, altura, escala_menu());
    fundo_titulo();
    ret(0, 0, vw(), vh(), kTinta, 0.55f);
    deg_v(0, vh() - 520, vw(), 520, kTinta, 0, 0.92f);
    const float y = vh() - 190, w = vw() - 192;
    regua(96, y, w, 100, 10, aceso(v, 100, kLume), 9, 17, 2.4f);
    tri(96 + w * v - 8, y - 32, 96 + w * v + 8, y - 32, 96 + w * v, y - 21, kLume);
    txt(etapa, 96, y - 52, {kTxItem});
    num(std::to_string((int)std::lround(v * 100)) + "%", vw() - 96, y - 52, {kTxItem, kOsso, 1});
    icone("pulso", 110, y + 60, 28, kOsso2);
    txt(kDicas[(size_t)(game_time() / 6.0) % std::size(kDicas)], 138, y + 68, {kTxCorpo, kOsso2});
    terminar();
}

void descarregar_fundo() {
    for (Texture2D* t : {&g_fundo, &g_desenho[0], &g_desenho[1]}) {
        if (t->id) UnloadTexture(*t);
        *t = {};
    }
}

}  // namespace ui

void render_menus(int win_w, int win_h) {
    using namespace ui;
    if (g_state == GameState::Playing) return;
    const Tela tela = tela_atual();
    g_areas.clear();
    if (tela == Tela::Carregamento) {
        desenhar_carregamento(win_w, win_h, g_menu.carregamento);
        return;
    }
    const bool em_jogo = g_state != GameState::Menu;
    comecar(win_w, win_h, escala_menu());
    opacidade(std::min(1.0f, g_menu.idade / (tela == Tela::Morte ? kEntradaMorte : 0.12f)));
    switch (tela) {
        case Tela::Titulo: tela_titulo(); break;
        case Tela::Mundos: tela_mundos(em_jogo); break;
        case Tela::Pausa: tela_pausa(); break;
        case Tela::Configuracoes: tela_configuracoes(em_jogo); break;
        case Tela::Morte: tela_morte(); break;
        case Tela::SemControle: tela_sem_controle(); break;
        case Tela::Carregamento: break;
    }
    aviso_do_menu();
    terminar();
}
