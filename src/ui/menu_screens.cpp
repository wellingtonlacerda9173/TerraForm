#include "menu_state.h"
#include "ui_canvas.h"

#include "../ui_menu.h"

#include "game_clock.h"
#include "game_state.h"
#include "math_core.h"
#include "objectives.h"
#include "player_physics.h"
#include "user_paths.h"
#include "version.h"

#include <algorithm>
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
        descricao = "Mundo " + std::to_string(recente + 1) + "  ·  " + dado_missao(m.objetivo) + "  ·  Sol " +
                    std::to_string(m.sol);
    }
    lista_de_itens(alt(520), itens, g_menu.foco_titulo, alt(72), descricao);

    txt(kGameVersion, vw() - kMargemHud, vh() - 54, {kTxRotulo, kOsso2, 1});
    rodape({{"W S", "escolher"}, {"Enter", "confirmar"}});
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
        txt(armado ? aviso_de_perda("Enter de novo para carregar.") : dado_missao(m.objetivo), cx + 62, y + 28,
            {kTxApoio, armado ? kAmbar : kOsso2});
        if (!armado) {
            txt("Sol " + std::to_string(m.sol), cx + 500, y + 7, {kTxApoio, kOsso2});
            txt(m.data, cx + 620, y + 7, {kTxApoio, kOsso2});
        }
        if (foco && g_menu.segurando_apagar > 0.0f) {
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
        rodape({{"W S", "escolher"}, {"A D", "dificuldade"}, {"Enter", "começar"}, {"Esc", "voltar"}});
    } else {
        rodape({{"W S", "escolher"}, {"Enter", "carregar"}, {"Del", "segure para apagar"}, {"Esc", "voltar"}});
    }
}

void tela_pausa() {
    ret(0, 0, vw(), vh(), kTinta, 0.34f);
    deg_h(0, 0, 1100, vh(), kTinta, 0.90f, 0);
    deg_h(vw() - 900, 0, 900, vh(), kTinta, 0, 0.84f);

    const int objetivo = objectives_current_index();
    txt("Pausa", 96, alt(130), {kTxTela});
    txt(dado_etapa(objetivo), 96, alt(170), {kTxApoio, kOsso2});
    txt(dado_missao(objetivo), 96, alt(200), {kTxApoio, kOsso2});
    lista_de_itens(alt(300), itens_da_tela(Tela::Pausa), g_menu.foco_pausa, alt(66),
                   g_menu.confirmar == (int)Acao::MenuPrincipal ? aviso_de_perda("Enter de novo para sair.") : "");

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
    rodape({{"W S", "escolher"}, {"Enter", "confirmar"}, {"Esc", "voltar ao jogo"}});
}

struct Comando {
    const char* tecla;
    const char* texto;
};

void quadro_de_controles() {
    static const Comando kTeclas[] = {
        {"W A S D", "Andar"}, {"Shift", "Correr"}, {"Espaço", "Pular; segure para o jato"}, {"Ctrl", "Descer"},
        {"#mouse_roda", "Botão do meio gira a câmera; roda aproxima"}, {"#mouse_esq", "Minerar ou atirar"},
        {"#mouse_dir", "Colocar o elemento em mãos"}, {"1 a 6", "Escolher elemento"},
        {"P", "Ferramenta ou pistola"}, {"E", "Interagir e minerar"}, {"V", "Entrar e sair"}, {"Q", "Olhar o pulso"},
        {"T", "Scanner"}, {"B", "Construção"}, {"M", "Mapa"}, {"H", "Voltar à base"},
        {"F", "Reparar o traje"}, {"G", "Refinar"}, {"N", "Fabricar componentes"}, {"F5  F9", "Salvar e carregar"},
        {"R", "Aprimorar módulo"}, {"U", "Aprimorar a pistola"}, {"+  -", "Zoom do mapa local"}};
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

void tela_configuracoes(bool em_jogo) {
    static const struct { const char* ic; const char* nome; } kNomesAbas[kAbas] = {
        {"jogo", "Jogo"}, {"video", "Vídeo"}, {"audio", "Áudio"}, {"controles", "Controles"}};
    const bool controles = g_menu.aba == 3;
    if (!em_jogo) fundo_titulo();
    ret(0, 0, vw(), vh(), kTinta, 0.34f);
    deg_h(0, 0, controles ? 2800.0f : 1720.0f, vh(), kTinta, 0.93f, 0);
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
        x += w + 52;
    }

    if (controles) {
        quadro_de_controles();
        rodape({{"Q E", "trocar de aba"}, {"Esc", "voltar"}});
    } else {
        const std::vector<Ajuste> linhas = ajustes(g_menu.aba);
        const float passo = alt(std::min(88.0f, std::floor(616.0f / linhas.size())));
        const float topo = alt(310);
        const int foco = g_menu.foco_config[g_menu.aba];
        for (int i = 0; i < (int)linhas.size(); ++i) linha_de_ajuste(linhas[i], i, topo + i * passo, passo, i == foco);
        if (foco < (int)linhas.size()) txt(linhas[foco].ajuda, 96, topo + linhas.size() * passo + alt(18), {kTxApoio, kOsso2});
        rodape({{"Q E", "trocar de aba"}, {"W S", "escolher"}, {"A D", "ajustar"}, {"Esc", "voltar"}});
    }
    txt("Tudo é salvo na hora", vw() - 96, vh() - 55, {kTxApoio, kOsso2, 1});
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
    rodape({{"W S", "escolher"}, {"Enter", "confirmar"}});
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
        "Segure Q para ver o pulso: corpo, base e planeta.",
        "Aperte H para voltar à base.",
        "Gelo vira água, e água vira oxigênio.",
        "O scanner (T) aponta a jazida mais próxima.",
        "Segure o botão do meio para girar a câmera.",
        "No mapa, clique para marcar um lugar.",
        "Uma Oficina conserta os módulos avariados.",
        "Meteoro que cai deixa ferro na cratera.",
        "O frio não mata. A falta de ar, sim.",
        "Aperte F para remendar o traje em qualquer lugar.",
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
    txt(kDicas[(int)(game_time() / 6.0) % 14], 138, y + 68, {kTxCorpo, kOsso2});
    terminar();
}

void descarregar_fundo() {
    if (g_fundo.id) UnloadTexture(g_fundo);
    g_fundo = {};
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
        case Tela::Carregamento: break;
    }
    aviso_do_menu();
    terminar();
}
