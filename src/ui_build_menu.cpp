#include "ui_build_menu.h"

#include "actions.h"
#include "blocks.h"
#include "config_types.h"
#include "game_clock.h"
#include "game_state.h"
#include "input.h"
#include "inventory_crafting.h"
#include "minimap.h"            // add_waypoint (marca onde a obra esta sendo erguida)
#include "modules_building.h"
#include "player_physics.h"
#include "raylib_platform.h"
#include "session_state.h"
#include "world.h"
#include "ui/hud.h"             // avisar
#include "ui/menu_data.h"
#include "ui/menu_state.h"      // escala_menu
#include "ui/ui_canvas.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

extern bool g_show_build_menu;
extern int  g_build_menu_selection;   // indice em kBuildables (nao no vetor da categoria)
extern bool g_mouse_left_clicked;
extern float g_temperature;
extern float g_base_energy, g_base_water, g_base_oxygen, g_base_food, g_base_integrity;
extern float g_day_time;
extern TerraPhase g_phase;
extern int g_base_x, g_base_y;

namespace {

using namespace ui;

// Posicoes de maquetes/construcao.html, em px de referencia.
constexpr float kCatY = 230, kCatPasso = 66;
constexpr float kModX = 560, kModY = 238, kModPasso = 118;
constexpr float kDetX = 1070, kBotaoY = 814;

struct Ficha {
    Block tipo;
    const char* nome;
    const char* descricao;
    const char* icone;
    bool feminino;
};

constexpr Ficha kFichas[] = {
    {Block::SolarPanel, "Painel solar", "Transforma a luz do sol em energia para a base.", "painel_solar", false},
    {Block::EnergyGenerator, "Gerador de energia", "A fonte principal de energia da base.", "gerador", false},
    {Block::OxygenGenerator, "Gerador de oxigênio", "Tira oxigênio do gelo e enche o tanque da base.", "gerador_o2", false},
    {Block::WaterExtractor, "Extrator de água", "Extrai e purifica água para a base.", "extrator_agua", false},
    {Block::Greenhouse, "Estufa", "Cultiva comida para a colônia.", "estufa", true},
    {Block::Habitat, "Habitat", "Mais moradia para a colônia.", "habitat", false},
    {Block::Workshop, "Oficina", "Conserta os módulos e fabrica componentes.", "oficina", true},
    {Block::CO2Factory, "Fábrica de CO₂", "Solta CO₂ para aquecer o planeta e engrossar o ar.", "fabrica_co2", true},
    {Block::TerraformerBeacon, "Terraformador", "Transforma o solo depois do degelo. Gasta água e energia.", "terraformador", false},
};

const Ficha& ficha(Block b) {
    for (const Ficha& f : kFichas) {
        if (f.tipo == b) return f;
    }
    return kFichas[0];
}

struct Elemento {
    Block tipo;
    const char* nome;
    const char* icone;
    Color cor;
};

Elemento elemento(Block b) {
    switch (b) {
        case Block::Stone:      return {b, "Pedra", "pedra", {204, 196, 186, 255}};
        case Block::Iron:       return {b, "Ferro", "ferro", {170, 200, 232, 255}};
        case Block::Copper:     return {b, "Cobre", "cobre", {255, 160, 100, 255}};
        case Block::Coal:       return {b, "Carvão", "carvao", {188, 184, 180, 255}};
        case Block::Wood:       return {b, "Madeira", "madeira", {222, 184, 132, 255}};
        case Block::Ice:        return {b, "Gelo", "gelo", {176, 226, 250, 255}};
        case Block::Crystal:    return {b, "Cristal", "cristal", {216, 184, 255, 255}};
        case Block::Metal:      return {b, "Metal", "metal", {224, 230, 236, 255}};
        case Block::Organic:    return {b, "Orgânico", "organico", {172, 220, 130, 255}};
        case Block::Components: return {b, "Componentes", "componentes", {150, 226, 196, 255}};
        default:                return {b, "Terra", "terra", {214, 150, 108, 255}};
    }
}

struct Repeticao {
    bool segura = false;
    float tempo = 0.0f;
    // Um passo ao apertar; segurando, repete apos 350 ms a cada 80 ms.
    bool passo(bool apertada, float dt) {
        if (!apertada) {
            segura = false;
            return false;
        }
        if (!segura) {
            segura = true;
            tempo = 0.35f;
            return true;
        }
        tempo -= dt;
        if (tempo > 0.0f) return false;
        tempo += 0.08f;
        return true;
    }
};

struct Estado {
    Repeticao cima, baixo, esquerda, direita;
    bool enter = false;
    float pisca = 0.0f;       // linha do recurso que falta
    float abertura = 0.0f;
    Vec2 rato{-1.0f, -1.0f};
} g_tela;
SESSION_STATE(g_tela);

int selecao() { return std::clamp(g_build_menu_selection, 0, kBuildableCount - 1); }
BuildCategory categoria() { return kBuildables[selecao()].category; }

// Posicao do item dentro da categoria -> indice em kBuildables (-1 se nao houver).
int item_da_categoria(BuildCategory c, int posicao) {
    for (int i = 0; i < kBuildableCount; ++i) {
        if (kBuildables[i].category == c && posicao-- == 0) return i;
    }
    return -1;
}

void andar_no_modulo(int delta) {
    const BuildCategory c = categoria();
    int total = 0, atual = 0;
    for (int i = 0; i < kBuildableCount; ++i) {
        if (kBuildables[i].category != c) continue;
        if (i == selecao()) atual = total;
        ++total;
    }
    g_build_menu_selection = item_da_categoria(c, (atual + delta + total) % total);
}

void andar_na_categoria(int delta) {
    const int c = ((int)categoria() + delta + kBuildCategoryCount) % kBuildCategoryCount;
    g_build_menu_selection = item_da_categoria((BuildCategory)c, 0);
}

const ConstructionJob* obra_de(Block tipo) {
    for (const ConstructionJob& j : g_construction_queue) {
        if (j.active && j.module_type == tipo) return &j;
    }
    return nullptr;
}

int instalados(Block tipo) {
    int n = 0;
    for (const Module& m : g_modules) n += m.type == tipo ? 1 : 0;
    return n;
}

int espaco_livre() {
    for (int i = 0; i < (int)g_build_slots.size(); ++i) {
        if (g_build_slots[i].assigned_module == Block::Air) return i;
    }
    return -1;
}

// Sem espaco marcado livre, cria um na linha logo ao norte da base.
int criar_espaco() {
    if (!g_world) return -1;
    for (int dx = -30; dx <= 30; ++dx) {
        const int x = g_base_x + dx, y = g_base_y - 1;
        if (x < 0 || x >= g_world->w) continue;
        const Block atual = g_world->get(x, y);
        if (atual != Block::Air && atual != Block::BuildSlot) continue;
        BuildSlotInfo novo;
        novo.x = x;
        novo.y = y;
        g_build_slots.push_back(novo);
        g_world->set_ground(x, y, Block::BuildSlot);
        return (int)g_build_slots.size() - 1;
    }
    return -1;
}

std::string decimal(float v) {
    char s[16];
    std::snprintf(s, sizeof(s), std::fabs(v - std::round(v)) < 0.05f ? "%.0f" : "%.1f", v);
    std::string r = s;
    std::replace(r.begin(), r.end(), '.', ',');
    return r;
}

std::string taxa(float t) {
    char s[24];
    std::snprintf(s, sizeof(s), "%.1f/min", std::fabs(t));
    std::string r = s;
    std::replace(r.begin(), r.end(), '.', ',');
    return (t > 0.05f ? "+" : t < -0.05f ? "–" : "") + r;
}

std::string minusculas(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
    }
    return s;
}

void cabecalho() {
    char temperatura[24];
    const int graus = (int)std::lround(g_temperature);
    std::snprintf(temperatura, sizeof(temperatura), "%s%d °C", graus < 0 ? "–" : "", std::abs(graus));
    const struct { const char* ic; std::string s; } itens[] = {
        {"atmosfera", dado_fase((int)g_phase)},
        {"temperatura", temperatura},
        {"relogio", "Sol " + std::to_string(dado_sol(g_day_time)) + ", " + dado_relogio(g_day_time)}};
    float x = vw() - 96;
    for (const auto& i : itens) {
        x -= txt(i.s, x, 124, {kTxApoio, kOsso, 1});
        icone(i.ic, x - 20, 117, 24, kOsso2);
        x -= 66;
    }
}

void reservas(float x, float y) {
    txt("RESERVAS DA BASE", x, y, {kTxRotulo, kOsso2, 0, 2});
    y += 34;
    const struct { const char* ic; float v, max, t; bool tem_taxa; } linhas[] = {
        {"energia", g_base_energy, 500, g_rate_energy, true},
        {"agua", g_base_water, 200, g_rate_water, true},
        {"oxigenio", g_base_oxygen, 200, g_rate_oxygen, true},
        {"comida", g_base_food, 200, g_rate_food, true},
        {"escudo", g_base_integrity, 100, 0, false}};
    for (const auto& l : linhas) {
        const Color c = nivel(100.0f * l.v / l.max);
        icone(l.ic, x + 12, y - 7, 24, c);
        num(std::to_string((int)l.v), x + 92, y, {kTxApoio, c, 1});
        txt("/ " + std::to_string((int)l.max), x + 98, y, {kTxRotulo, kOsso2});
        if (l.tem_taxa) {
            const Color tc = l.t < -0.05f ? kAmbar : kOsso;
            if (std::fabs(l.t) > 0.05f) icone(l.t > 0 ? "subir" : "descer", x + 172, y - 7, 14, tc);
            num(taxa(l.t), x + 274, y, {kTxApoio, tc, 1});
        }
        y += 34;
    }
}

void modulos() {
    int linha_n = 0;
    for (int i = 0; i < kBuildableCount; ++i) {
        if (kBuildables[i].category != categoria()) continue;
        const Block tipo = kBuildables[i].type;
        const Ficha& f = ficha(tipo);
        const bool foco = i == selecao();
        const float y = kModY + linha_n++ * kModPasso;
        const ConstructionJob* obra = obra_de(tipo);

        std::string estado = f.feminino ? "Pronta para construir" : "Pronto para construir";
        const char* ic = "certo";
        Color cor = kOsso;
        if (obra) {
            estado = "Em obra, " + std::to_string((int)std::ceil(obra->time_remaining)) + " s";
            ic = "relogio";
        } else if (!is_unlocked(tipo)) {
            estado = f.feminino ? "Bloqueada" : "Bloqueado";
            ic = "cadeado";
            cor = kOsso2;
        } else if (!can_afford(get_module_cost(tipo))) {
            ResourceReq r[10];
            const int n = module_cost_breakdown(tipo, r, 10);
            int faltas = 0;
            std::string qual;
            for (int k = 0; k < n; ++k) {
                if (r[k].have >= r[k].need) continue;
                if (faltas++ == 0) qual = minusculas(elemento(r[k].block).nome);
            }
            estado = faltas == 1 ? "Falta " + qual : "Faltam recursos";
            ic = "alerta";
            cor = kAmbar;
        }
        const int n = instalados(tipo);
        if (n > 0) estado += "  ·  " + std::to_string(n) + " na base";

        disco(kModX, y, 34, kTinta, 0.8f);
        anel(kModX, y, foco ? 32.0f : 33.0f, 35, 0, 360, foco ? kLume : kOsso, foco ? 1.0f : 0.5f);
        if (obra) anel(kModX, y, 38, 42, 0, 360 * (1.0f - obra->time_remaining / std::max(0.01f, obra->total_time)), kOsso);
        icone(f.icone, kModX, y, 38, foco ? kLume : is_unlocked(tipo) ? kOsso : kOsso2);
        const float w = txt(f.nome, kModX + 56, y - 2, {kTxItem - 2, foco ? kOsso : kOsso2});
        icone(ic, kModX + 66, y + 24, 20, cor);
        txt(estado, kModX + 84, y + 31, {kTxApoio, cor});
        if (foco) linha(kModX + 56 + w + 22, y, 1010, y, 3, kLume);
    }
    linha(1010, 178, 1010, 890, 2, kOsso, 0.30f);
}

void por_minuto(const ModuleStats& st) {
    txt("POR MINUTO", kDetX, 356, {kTxRotulo, kOsso2, 0, 2});
    const struct { const char* ic; float v; const char* nome; bool gasto; } taxas[] = {
        {"energia", st.energy_production, "de energia", false},
        {"oxigenio", st.oxygen_production, "de oxigênio", false},
        {"agua", st.water_production, "de água", false},
        {"comida", st.food_production, "de comida", false},
        {"reparar", st.integrity_bonus, "de reparo", false},
        {"co2", st.co2_production, "de CO₂", false},
        {"energia", st.energy_consumption, "de energia", true}};
    float x = kDetX;
    for (const auto& t : taxas) {
        if (t.v <= 0.0f) continue;
        const Color c = t.gasto ? kAmbar : kOsso;
        icone(t.ic, x + 14, 392, 28, c);
        icone(t.gasto ? "descer" : "subir", x + 42, 392, 14, c);
        txt(decimal(t.v) + " " + t.nome, x + 58, 400, {kTxCorpo, c});
        x += 280;
    }
}

// Custo de construcao ou, bloqueado, o que ainda precisa ser coletado.
void custo(Block tipo) {
    const bool bloqueado = !is_unlocked(tipo);
    ResourceReq r[10];
    const int n = bloqueado ? module_unlock_breakdown(tipo, r, 10) : module_cost_breakdown(tipo, r, 10);
    txt(bloqueado ? "PARA LIBERAR" : "CUSTO", kDetX, 470, {kTxRotulo, kOsso2, 0, 2});
    const float passo = std::min(60.0f, 180.0f / std::max(1, n - 1));
    for (int i = 0; i < n; ++i) {
        const float y = 520 + i * passo;
        const Elemento e = elemento(r[i].block);
        const bool ok = r[i].have >= r[i].need;
        const Color c = ok ? kOsso : kAmbar;
        const float a = !ok && g_tela.pisca > 0.0f && (int)(g_tela.pisca * 10.0f) % 2 ? 0.2f : 1.0f;
        opacidade(a * g_tela.abertura);
        icone(e.icone, kDetX + 16, y - 8, 32, e.cor);
        txt(e.nome, kDetX + 48, y, {kTxCorpo});
        regua(kDetX + 170, y, 260, 25, 5, aceso(std::min(1.0f, (float)r[i].have / r[i].need), 25.0001f, c), 10, 16);
        num(std::to_string(r[i].need), kDetX + 490, y, {kTxCorpo, c, 1});
        icone(ok ? "certo" : "alerta", kDetX + 520, y - 8, 24, c);
        const std::string tem = std::to_string(std::min(r[i].have, 99999));
        txt(!ok ? "faltam " + std::to_string(r[i].need - r[i].have) : (bloqueado ? "coletado " : "você tem ") + tem,
            kDetX + 544, y, {kTxApoio, ok ? kOsso2 : c});
    }
    opacidade(g_tela.abertura);
}

std::string dica_do_que_falta(Block tipo) {
    if (obra_de(tipo)) return "";
    if (!is_unlocked(tipo)) return "Colete os recursos acima para liberar este projeto.";
    ResourceReq r[10];
    const int n = module_cost_breakdown(tipo, r, 10);
    for (int i = 0; i < n; ++i) {
        if (r[i].have >= r[i].need) continue;
        std::string s = "Consiga mais " + std::to_string(r[i].need - r[i].have) + " de " +
                        minusculas(elemento(r[i].block).nome) + ".";
        // O scanner so' aponta metal e cobre.
        if (r[i].block == Block::Metal || r[i].block == Block::Copper) {
            s += " O scanner <({scanner})|{scanner}> mostra a jazida mais próxima.";
        }
        return s;
    }
    return "";
}

void detalhe() {
    const Block tipo = kBuildables[selecao()].type;
    const Ficha& f = ficha(tipo);
    const ModuleStats st = get_module_stats(tipo);

    disco(kDetX + 52, 238, 52, kTinta, 0.8f);
    anel(kDetX + 52, 238, 50, 52, 0, 360, kOsso, 0.8f);
    icone(f.icone, kDetX + 52, 238, 60, kOsso);
    txt(f.nome, kDetX + 130, 236, {kTxTela - 4});
    float y = 274;
    for (const std::string& l : quebra(f.descricao, kTxApoio, vw() - 96 - (kDetX + 130))) {
        txt(l, kDetX + 130, y, {kTxApoio, kOsso2});
        y += 28;
    }
    por_minuto(st);
    custo(tipo);

    icone("relogio", kDetX + 14, 722, 26, kOsso2);
    const float w = txt(std::to_string((int)st.construction_time) + " s de obra", kDetX + 40, 730, {});
    const int espaco = espaco_livre();
    if (espaco >= 0 && !obra_de(tipo)) {
        const float x = kDetX + 40 + w + 66;
        const int m = (int)std::lround(std::hypot((float)(g_build_slots[espaco].x - g_base_x),
                                                  (float)(g_build_slots[espaco].y - g_base_y)));
        icone("ir_ate", x - 26, 722, 26, kOsso2);
        txt("a " + std::to_string(m) + " m do centro da base, marcado no mapa", x, 730, {});
    }

    const bool pode = !obra_de(tipo) && is_unlocked(tipo) && can_afford(get_module_cost(tipo));
    tecla("{confirmar}", kDetX + 40, kBotaoY, pode ? kLume : kOsso3);
    txt("Construir", kDetX + 96, kBotaoY + 10, {kTxItem, pode ? kOsso : kOsso3});
    const std::string dica_txt = dica_do_que_falta(tipo);
    if (!dica_txt.empty()) {
        icone("alerta", kDetX + 14, 872, 26, kAmbar);
        float ly = 880;
        for (const std::string& l : quebra(dica_txt, kTxApoio, vw() - 48 - (kDetX + 40))) {
            txt(l, kDetX + 40, ly, {kTxApoio, kAmbar});
            ly += 28;
        }
    }
}

// As tres colunas ocupam a largura toda: acima de 100% o detalhe sairia da tela.
float escala_construcao() { return std::min(escala_menu(), 1.0f); }

// Mouse: passar por cima move o foco; clique confirma. Devolve true no clique do botao (ou do modulo).
bool rato_na_tela() {
    const float alto = IsWindowReady() ? (float)GetScreenHeight() : 1080.0f;
    const float s = alto / 1080.0f * escala_construcao();
    const Vec2 p = mouse_position();
    const float x = p.x / s, y = p.y / s;
    const bool moveu = std::fabs(p.x - g_tela.rato.x) + std::fabs(p.y - g_tela.rato.y) > 0.5f;
    const bool clique = g_mouse_left_clicked;
    g_tela.rato = p;
    g_mouse_left_clicked = false;
    if (!moveu && !clique) return false;

    for (int c = 0; c < kBuildCategoryCount; ++c) {
        if (x >= 96 && x <= 470 && std::fabs(y - (kCatY + c * kCatPasso)) <= kCatPasso * 0.5f) {
            if ((int)categoria() != c) g_build_menu_selection = item_da_categoria((BuildCategory)c, 0);
        }
    }
    const BuildCategory c = categoria();
    for (int n = 0; item_da_categoria(c, n) >= 0; ++n) {
        if (x >= kModX - 40 && x <= 1000 && std::fabs(y - (kModY + n * kModPasso)) <= kModPasso * 0.5f) {
            g_build_menu_selection = item_da_categoria(c, n);
        }
    }
    return clique && x >= kDetX && x <= kDetX + 260 && std::fabs(y - kBotaoY) <= 26;
}

} // namespace

ResultadoObra construir_modulo(Block tipo) {
    if (obra_de(tipo)) return ResultadoObra::JaEmObra;
    if (!is_unlocked(tipo)) return ResultadoObra::Bloqueada;
    if (!can_afford(get_module_cost(tipo))) return ResultadoObra::SemRecursos;
    int espaco = espaco_livre();
    if (espaco < 0) espaco = criar_espaco();
    if (espaco < 0) return ResultadoObra::SemEspaco;

    start_construction(tipo, espaco);
    g_build_slots[espaco].assigned_module = tipo;
    // Onde a obra vai nascer: quase sempre fora da tela quando o menu fecha.
    const int sx = g_build_slots[espaco].x, sy = g_build_slots[espaco].y;
    add_waypoint(sx, sy, ficha(tipo).nome);
    return ResultadoObra::Iniciada;
}

void render_build_menu(int win_w, int win_h) {
    if (!g_show_build_menu || g_state != GameState::Playing) {
        g_tela.abertura = 0.0f;
        return;
    }
    const float dt = std::min(0.1f, game_frame_time());
    g_tela.abertura = std::min(1.0f, g_tela.abertura + dt / 0.12f);
    g_tela.pisca = std::max(0.0f, g_tela.pisca - dt);

    comecar(win_w, win_h, escala_construcao());
    opacidade(g_tela.abertura);
    ret(0, 0, vw(), vh(), kTinta, 0.70f);
    deg_h(0, 0, vw(), vh(), kTinta, 0.62f, 0.10f);
    txt("Construção", 96, 130, {kTxTela});
    cabecalho();
    lista(96, kCatY, {{"Energia", "", "energia"}, {"Suporte vital", "", "oxigenio"},
                      {"Infraestrutura", "", "habitat"}, {"Terraformação", "", "terraformacao"}},
          (int)categoria(), (float)(int)categoria(), kCatPasso);
    reservas(96, 612);
    modulos();
    detalhe();
    rodape({{"{escolher}", "módulo"}, {"{categoria}", "categoria"}, {"{confirmar}", "construir"}, {"{construir}", "fechar"}});
    terminar();
}

bool update_build_menu_input() {
    if (!g_show_build_menu) return false;
    const float dt = std::min(0.1f, game_frame_time());
    g_build_menu_selection = selecao();

    // No teclado Q e E continuam livres; no controle LB e RB trocam de categoria como trocam de aba.
    const bool ombros = uses_pad();
    if (g_tela.cima.passo(act_down(Act::Up), dt)) andar_no_modulo(-1);
    if (g_tela.baixo.passo(act_down(Act::Down), dt)) andar_no_modulo(+1);
    if (g_tela.esquerda.passo(act_down(Act::Left) || (ombros && act_down(Act::TabLeft)), dt)) andar_na_categoria(-1);
    if (g_tela.direita.passo(act_down(Act::Right) || (ombros && act_down(Act::TabRight)), dt)) andar_na_categoria(+1);

    const bool enter = act_down(Act::Confirm);
    const bool confirmar = rato_na_tela() || (enter && !g_tela.enter);
    g_tela.enter = enter;
    if (!confirmar) return true;

    switch (construir_modulo(kBuildables[selecao()].type)) {
        case ResultadoObra::Iniciada:    g_show_build_menu = false; break;
        case ResultadoObra::JaEmObra:    ui::avisar("Esse módulo já está em obra.", ui::TipoAviso::Aviso); break;
        case ResultadoObra::Bloqueada:   ui::avisar("Módulo bloqueado. Colete mais recursos.", ui::TipoAviso::Aviso); g_tela.pisca = 0.6f; break;
        case ResultadoObra::SemRecursos: ui::avisar("Faltam recursos.", ui::TipoAviso::Aviso); g_tela.pisca = 0.6f; break;
        case ResultadoObra::SemEspaco:   ui::avisar("Sem espaço na base para construir.", ui::TipoAviso::Aviso); break;
    }
    return true;
}
