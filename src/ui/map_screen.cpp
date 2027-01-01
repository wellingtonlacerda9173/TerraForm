#include "map_screen.h"

#include "action_text.h"
#include "map_texture.h"
#include "menu_data.h"
#include "menu_state.h"     // escala_menu
#include "ui_canvas.h"

#include "actions.h"
#include "camera.h"
#include "config_types.h"
#include "minimap.h"
#include "modules_building.h"
#include "player_physics.h"
#include "session_state.h"
#include "vehicle/rover.h"
#include "world.h"

#include <algorithm>
#include <cmath>

extern World* g_world;
extern MapConfig g_map_cfg;
extern MiniMapRuntime g_minimap;
extern int g_base_x, g_base_y;

namespace ui {
namespace {

std::vector<LocalMapa> g_locais;
SESSION_STATE(g_locais);

constexpr float kPassoPorClique = 1.25f;
constexpr float kPassoTela = 600.0f;   // px de referencia por segundo com W A S D
constexpr float kSegurarLimpar = 1.5f;

struct MapaNoControle {
    bool marcar = false, remover = false, antes = false, depois = false;    // botoes no quadro anterior
    bool indo = false;                 // desliza ate' `destino`
    Vector2 destino{};
    int parada = -1;                   // a ultima visitada ponto a ponto
    float limpando = 0.0f;
};
MapaNoControle g_pad;
SESSION_STATE(g_pad);

void icone_no_mapa(const VistaMapa& v, float x, float y, const char* ic, float t, Color cor, const std::string& nome,
                   bool anel_de_missao = false, bool distancia = false) {
    const Vector2 p = v.tela(x, y);
    if (p.x < -40 || p.y < -40 || p.x > v.vw + 40 || p.y > v.vh + 40) return;
    disco(p.x, p.y, t * 0.80f, kTinta, 0.78f);
    if (anel_de_missao) anel(p.x, p.y, t * 0.80f, t * 0.80f + 2.4f, 0, 360, cor);
    icone(ic, p.x, p.y, t, cor);
    if (!nome.empty()) txt(nome, p.x, p.y + t * 0.80f + 24, {kTxApoio, cor, 0.5f});
    if (distancia) {
        const int m = (int)std::lround(std::hypot(x - g_player.pos.x, y - g_player.pos.y));
        num(std::to_string(m) + " m", p.x, p.y + t * 0.80f + 48, {kTxRotulo, kOsso2, 0.5f});
    }
}

void terreno(const VistaMapa& v) {
    const Vector2 a = v.coluna(0, 0), b = v.coluna(v.vw, v.vh);
    mapa_textura_garantir((int)a.x, (int)a.y, (int)b.x + 1, (int)b.y + 1);
    const Texture2D t = mapa_textura();
    // Pintar a tela inteira por baixo so' quando sobra borda (custa preenchimento na GPU integrada).
    if (!t.id || a.x < 0 || a.y < 0 || b.x > t.width || b.y > t.height) ret(0, 0, v.vw, v.vh, kTinta);
    if (!t.id) return;
    if (v.k * v.s < 1.0f) mapa_textura_mipmaps();
    const float x0 = std::max(0.0f, a.x), y0 = std::max(0.0f, a.y);
    const float x1 = std::min((float)t.width, b.x), y1 = std::min((float)t.height, b.y);
    if (x1 <= x0 || y1 <= y0) return;
    const Vector2 p0 = v.tela(x0, y0), p1 = v.tela(x1, y1);
    DrawTexturePro(t, {x0, y0, x1 - x0, y1 - y0}, {p0.x, p0.y, p1.x - p0.x, p1.y - p0.y}, {0, 0}, 0, {231, 230, 230, 255});
}

// Grade de 100 em 100 colunas e a moldura graduada de cima; afastado, os passos crescem.
void moldura(const VistaMapa& v) {
    int grade = 100;
    for (int g : {100, 200, 500, 1000}) {
        grade = g;
        if (g * v.k >= 100.0f) break;
    }
    const int marca = grade / 10;
    const Vector2 a = v.coluna(0, 0), b = v.coluna(v.vw, v.vh);
    const int largura = g_world->w, altura = g_world->h;
    for (int x = grade; x < largura; x += grade) {
        const float px = v.tela((float)x, 0).x;
        linha(px, 0, px, v.vh, 1, kOsso, 0.10f);
    }
    for (int y = grade; y < altura; y += grade) {
        const float py = v.tela(0, (float)y).y;
        linha(0, py, v.vw, py, 1, kOsso, 0.10f);
    }
    deg_v(0, 0, v.vw, 230, kTinta, 0.84f, 0);
    deg_v(0, v.vh - 200, v.vw, 200, kTinta, 0, 0.86f);
    deg_h(0, 0, 620, v.vh, kTinta, 0.72f, 0);
    for (int x = std::max(0, (int)a.x / marca * marca); x <= std::min(largura, (int)b.x); x += marca) {
        const float px = v.tela((float)x, 0).x;
        const bool grande = x % grade == 0;
        linha(px, 0, px, grande ? 20.0f : 9.0f, grande ? 2.4f : 1.8f, kOsso, grande ? 0.95f : 0.5f);
        const std::string n = std::to_string(x);
        if (grande && px + 7 + medir(n, kTxRotulo) < v.vw - 6) txt(n, px + 7, 25, {kTxRotulo, kOsso2});
    }
}

struct AlvoRota {
    bool existe = false;
    float x = 0, y = 0;
    std::string nome;
};

AlvoRota alvo_atual() {
    for (const LocalMapa& l : g_locais) {
        if (l.missao) return {true, l.x + 0.5f, l.y + 0.5f, l.nome};
    }
    for (int i = (int)g_minimap.waypoints.size() - 1; i >= 0; --i) {
        const MapWaypoint& w = g_minimap.waypoints[i];
        if (w.visible) {
            return {true, w.x + 0.5f, w.y + 0.5f, w.label.empty() ? "Marcador " + std::to_string(i + 1) : w.label};
        }
    }
    return {};
}

void rota(const VistaMapa& v, const AlvoRota& alvo) {
    if (!alvo.existe) return;
    const Vector2 a = v.tela(g_player.pos.x, g_player.pos.y), b = v.tela(alvo.x, alvo.y);
    const int n = (int)(std::hypot(b.x - a.x, b.y - a.y) / 16.0f);
    for (int i = 2; i < n - 2; ++i) {
        const float t = (float)i / n, x = a.x + (b.x - a.x) * t, y = a.y + (b.y - a.y) * t;
        if (x < 0 || y < 0 || x > v.vw || y > v.vh) continue;
        disco(x, y, 3.4f, kTinta, 0.6f);
        disco(x, y, 2.2f, kLume);
    }
}

void pontos(const VistaMapa& v) {
    if (v.k >= 1.5f) {
        for (const Module& m : g_modules) {
            const Vector2 p = v.tela(m.x + 0.5f, m.y + 0.5f);
            icone_sombra("modulo", p.x, p.y, 16, kOsso);
        }
    }
    icone_no_mapa(v, g_base_x + 0.5f, g_base_y + 0.5f, "base", 30, kOsso, "Base");
    if (const rover::Saved& r = rover::state(); r.placed && !rover::driving())
        icone_no_mapa(v, r.pose.position.x, r.pose.position.z, "rover", 26, kOsso, v.k >= 1.5f ? "Rover" : "");
    // Com o mundo inteiro na tela os nomes se atropelam em volta da base: so' o da missao aparece.
    const bool nomes = g_minimap.world_zoom >= 2.0f;
    for (const LocalMapa& l : g_locais) {
        icone_no_mapa(v, l.x + 0.5f, l.y + 0.5f, l.icone.c_str(), l.missao ? 32.0f : 26.0f, l.missao ? kLume : kOsso,
                      l.missao || nomes ? l.nome : std::string(), l.missao, l.missao);
    }
    for (int i = 0; i < (int)g_minimap.waypoints.size(); ++i) {
        const MapWaypoint& w = g_minimap.waypoints[i];
        if (!w.visible) continue;
        icone_no_mapa(v, w.x + 0.5f, w.y + 0.5f, "marcador", 24, kAmbar,
                      w.label.empty() ? "Marcador " + std::to_string(i + 1) : w.label, false, true);
    }
}

void jogador(const VistaMapa& v) {
    const Vector2 c = v.tela(g_player.pos.x, g_player.pos.y);
    const float graus = -g_camera.yaw, a = graus * PI / 180.0f, co = std::cos(a), se = std::sin(a);
    cone(c.x, c.y, 110, graus, 64, kLume, 0.40f);
    auto p = [&](float x, float y) { return Vector2{c.x + x * co - y * se, c.y + x * se + y * co}; };
    const Vector2 s0 = p(0, -21), s1 = p(16, 18), s2 = p(-16, 18);
    tri(s0.x, s0.y, s1.x, s1.y, s2.x, s2.y, kTinta, 0.95f);
    const Vector2 p0 = p(0, -17), p1 = p(12, 14.5f), p2 = p(0, 8.5f), p3 = p(-12, 14.5f);
    tri(p0.x, p0.y, p1.x, p1.y, p2.x, p2.y, kLume);
    tri(p0.x, p0.y, p2.x, p2.y, p3.x, p3.y, kLume);
}

void legenda() {
    const struct { const char* ic; const char* nome; Color cor; } itens[] = {
        {"missao_principal", "Missão", kLume},   {"missao_secundaria", "Secundária", kOsso},
        {"base", "Base", kOsso},                 {"modulo", "Módulo", kOsso},
        {"registro", "Registro da Aurora", kOsso}, {"cacada", "Caçada", kOsso},
        {"prospeccao", "Prospecção", kOsso},     {"marcador", "Seu marcador", kAmbar}};
    // Agua, gelo e fendas de carvao sao desenhos do terreno: a amostra e' um disco da mesma cor.
    const struct { const char* nome; Color cor; } solos[] = {
        {"Água", {62, 92, 118, 255}}, {"Gelo", {142, 172, 190, 255}}, {"Carvão", {30, 24, 22, 255}}};
    // Com a interface ampliada a tela logica encolhe: a lista encolhe junto para nao cair sobre o rodape.
    const float k = std::min(1.0f, vh() / 1080.0f), passo = 40.0f * std::min(1.0f, k * 1.15f);
    float y = 430.0f * k;
    txt("LEGENDA", 96, y, {kTxRotulo, kOsso2, 0, 2});
    for (const auto& i : itens) {
        y += passo;
        icone_sombra(i.ic, 110, y - 7, 24, i.cor);
        txt(i.nome, 136, y, {});
    }
    for (const auto& i : solos) {
        y += passo;
        anel(110, y - 7, 9, 11, 0, 360, kOsso, 0.7f);
        disco(110, y - 7, 9, i.cor);
        txt(i.nome, 136, y, {});
    }
}

void regua_de_zoom(const VistaMapa& v) {
    const float w = 240, x = v.vw - 96 - w;
    const float y = v.vh - (v.vw < 1500.0f ? 108.0f : 52.0f);   // tela estreita: acima das dicas do rodape
    const float zoom = std::max(1.0f, g_minimap.world_zoom), t = std::clamp(std::log2(zoom) / 4.0f, 0.0f, 1.0f);
    regua(x, y, w, 16, 4, [](int i) { return Marca{kOsso, i % 4 ? 0.5f : 0.9f}; }, 8, 15);
    tri(x + w * t - 7, y - 27, x + w * t + 7, y - 27, x + w * t, y - 17, kLume);
    num(std::to_string((int)std::lround(zoom)) + "×", x - 14, y, {kTxApoio, kOsso, 1});
    tecla("{zoom}", x - (dicas_de_controle() ? 87.0f : 66.0f), y - 8, kOsso, 28);
}

// Do mais importante ao menos. `todos`: tambem os lugares por onde nao se salta de ponto em ponto.
std::vector<Vector2> pontos_do_mapa(bool todos) {
    std::vector<Vector2> p;
    for (const LocalMapa& l : g_locais)
        if (l.missao) p.push_back({l.x + 0.5f, l.y + 0.5f});
    p.push_back({g_base_x + 0.5f, g_base_y + 0.5f});
    if (const rover::Saved& r = rover::state(); r.placed && !rover::driving()) p.push_back({r.pose.position.x, r.pose.position.z});
    for (const MapWaypoint& w : g_minimap.waypoints)
        if (w.visible) p.push_back({w.x + 0.5f, w.y + 0.5f});
    for (const LocalMapa& l : g_locais)
        if (todos && !l.missao) p.push_back({l.x + 0.5f, l.y + 0.5f});
    return p;
}

bool no_centro(const VistaMapa& v, Vector2 ponto, float px) { return std::hypot(ponto.x - v.cx, ponto.y - v.cy) * v.k <= px; }

void saltar(const VistaMapa& v, int sentido) {
    const std::vector<Vector2> pontos = pontos_do_mapa(false);
    const int n = (int)pontos.size();
    const bool parado_nele = g_pad.parada >= 0 && g_pad.parada < n && (g_pad.indo || no_centro(v, pontos[g_pad.parada], 1.0f));
    if (!parado_nele) g_pad.parada = sentido > 0 ? -1 : 0;
    g_pad.parada = (g_pad.parada + sentido + n) % n;
    g_pad.indo = true;
    g_pad.destino = pontos[g_pad.parada];
}

// Com o analogico solto perto de um icone, o cursor encaixa nele.
void encaixar(const VistaMapa& v) {
    constexpr float kIma = 28.0f;
    float perto = kIma;
    for (const Vector2& p : pontos_do_mapa(true)) {
        if (!no_centro(v, p, perto)) continue;
        perto = std::hypot(p.x - v.cx, p.y - v.cy) * v.k;
        g_pad.destino = p;
        g_pad.indo = true;
    }
}

void deslizar(const VistaMapa& v, float dt) {
    const float parte = 1.0f - std::exp(-dt / 0.07f);
    const bool chegou = no_centro(v, g_pad.destino, 0.5f);
    g_minimap.world_pan_x = chegou ? g_pad.destino.x : v.cx + (g_pad.destino.x - v.cx) * parte;
    g_minimap.world_pan_y = chegou ? g_pad.destino.y : v.cy + (g_pad.destino.y - v.cy) * parte;
    g_pad.indo = !chegou;
}

void cursor_no_centro(const VistaMapa& v) {
    const float cx = v.vw / 2, cy = v.vh / 2;
    const std::vector<Vector2> pontos = pontos_do_mapa(true);
    const bool num_icone = std::any_of(pontos.begin(), pontos.end(), [&](Vector2 p) { return no_centro(v, p, 1.0f); });
    anel(cx, cy, 17, 31, 0, 360, kTinta, 0.45f);
    aro(cx, cy, 24, 24, 6, [&](int) { return Marca{num_icone ? kLume : kOsso, 1.0f}; }, {0, 360, 2.6f, 7, 11});
    disco(cx, cy, 5, kTinta, 0.8f);
    disco(cx, cy, 3, kOsso);
    const int m = (int)std::lround(std::hypot(v.cx - g_player.pos.x, v.cy - g_player.pos.y));
    const std::string s = m > 0 ? std::to_string(m) + " m de você" : "Você está aqui";
    const float w = medir(s, kTxApoio);
    capsula(cx - w / 2 - 14, cy + 42, w + 28, 32, 0.78f);
    txt(s, cx, cy + 65, {kTxApoio, kOsso, 0.5f, 0, 1, false});
}

}  // namespace

std::vector<LocalMapa>& locais_do_mapa() { return g_locais; }

VistaMapa vista_do_mapa(int largura_px, int altura_px, float escala_ui) {
    VistaMapa v;
    v.s = std::max(0.1f, altura_px / 1080.0f * escala_ui);
    v.vw = largura_px / v.s;
    v.vh = altura_px / v.s;
    if (!g_world) return v;
    const float zoom = std::max(1.0f, g_minimap.world_zoom);
    v.k = std::min(v.vw / g_world->w, v.vh / g_world->h) * zoom;   // 1x = o mundo inteiro
    v.cx = g_minimap.world_pan_x;
    v.cy = g_minimap.world_pan_y;
    if (std::fabs(v.cx) < 0.1f && std::fabs(v.cy) < 0.1f) {
        v.cx = g_player.pos.x;
        v.cy = g_player.pos.y;
    }
    if (uses_pad()) return v;           // o cursor e' o centro: ate' a borda do mundo tem de caber embaixo dele
    // No eixo em que o mundo cabe inteiro, fica centrado.
    if (g_world->w * v.k <= v.vw + 0.5f) v.cx = g_world->w * 0.5f;
    if (g_world->h * v.k <= v.vh + 0.5f) v.cy = g_world->h * 0.5f;
    return v;
}

void mapa_zoom_no_cursor(float passos, Vector2 mouse_px, int largura_px, int altura_px) {
    if (!g_world) return;
    const VistaMapa antes = vista_do_mapa(largura_px, altura_px, escala_menu());
    const float rx = mouse_px.x / antes.s, ry = mouse_px.y / antes.s;
    const Vector2 alvo = antes.coluna(rx, ry);
    g_minimap.world_zoom = std::clamp(g_minimap.world_zoom * std::pow(kPassoPorClique, passos),
                                      g_map_cfg.world_map_zoom_min, g_map_cfg.world_map_zoom_max);
    const VistaMapa depois = vista_do_mapa(largura_px, altura_px, escala_menu());
    // A coluna sob o cursor continua sob o cursor.
    g_minimap.world_pan_x = std::clamp(alvo.x - (rx - depois.vw * 0.5f) / depois.k, 0.0f, (float)g_world->w);
    g_minimap.world_pan_y = std::clamp(alvo.y - (ry - depois.vh * 0.5f) / depois.k, 0.0f, (float)g_world->h);
}

void mapa_mover(float dir_x, float dir_y, float dt) {
    if (!g_world || (dir_x == 0.0f && dir_y == 0.0f)) return;
    const VistaMapa v = vista_do_mapa(1920, 1080, 1.0f);
    constexpr float kCanto = 0.5f;      // (0, 0) quer dizer "centrado no jogador"
    g_minimap.world_pan_x = std::clamp(v.cx + dir_x * kPassoTela * dt / v.k, kCanto, (float)g_world->w);
    g_minimap.world_pan_y = std::clamp(v.cy + dir_y * kPassoTela * dt / v.k, kCanto, (float)g_world->h);
}

void mapa_abrir() {
    g_minimap.world_map_open = true;
    g_minimap.world_pan_x = g_player.pos.x;
    g_minimap.world_pan_y = g_player.pos.y;
    g_minimap.world_zoom = g_map_cfg.world_map_zoom;
    g_pad = {};
}

void mapa_com_controle(float dt) {
    if (!g_world) return;
    constexpr float kPassosPorSegundo = 5.0f;
    const int largura = GetScreenWidth(), altura = GetScreenHeight();
    const float passos = (float)act_down(Act::MapIn) - (float)act_down(Act::MapOut);
    if (passos != 0.0f) mapa_zoom_no_cursor(passos * kPassosPorSegundo * dt, {largura * 0.5f, altura * 0.5f}, largura, altura);

    const Vec2 anda = act_move();
    const bool parado = anda.x == 0.0f && anda.y == 0.0f;
    mapa_mover(anda.x, -anda.y, dt);
    const VistaMapa v = vista_do_mapa(largura, altura, escala_menu());
    const int salto = (int)act_pressed(Act::MapNext, g_pad.depois) - (int)act_pressed(Act::MapPrev, g_pad.antes);
    if (!parado) g_pad.indo = false;
    if (salto != 0) saltar(v, salto);
    else if (parado && !g_pad.indo) encaixar(v);
    if (g_pad.indo) deslizar(v, dt);

    const int x = (int)std::floor(v.cx), y = (int)std::floor(v.cy);
    if (act_pressed(Act::MapMark, g_pad.marcar)) add_waypoint(x, y);
    if (act_pressed(Act::MapUnmark, g_pad.remover)) remove_nearest_waypoint(x, y);

    const float antes = g_pad.limpando;
    g_pad.limpando = act_down(Act::MapClear) ? antes + dt : 0.0f;
    if (antes < kSegurarLimpar && g_pad.limpando >= kSegurarLimpar) clear_all_waypoints();
}

void mapa_mundi_draw(int largura_px, int altura_px) {
    if (!g_world || !g_minimap.world_map_open) return;
    const VistaMapa v = vista_do_mapa(largura_px, altura_px, escala_menu());
    const AlvoRota alvo = alvo_atual();

    comecar(largura_px, altura_px, escala_menu());
    terreno(v);
    moldura(v);
    rota(v, alvo);
    pontos(v);
    jogador(v);

    txt("Mapa", 96, 130, {kTxTela});
    const std::string titulo = alvo.existe ? alvo.nome : dado_etapa_atual();
    icone_sombra("missao_principal", v.vw - 110, 96, 28, kLume);
    txt(titulo, v.vw - 136, 104, {kTxCorpo, kOsso, 1});
    txt(dado_missao_atual(), v.vw - 96, 136, {kTxApoio, kOsso2, 1});

    legenda();
    regua_de_zoom(v);
    if (dicas_de_controle()) {
        cursor_no_centro(v);
        rodape({{"{marcar}", "marcar"}, {"{desmarcar}", "remover"}, {"{mover}", "mover"}, {"{pontos}", "ponto a ponto"},
                {"{limpar}", "segure para limpar", std::min(1.0f, g_pad.limpando / kSegurarLimpar)}, {"{voltar}", "fechar"}});
    } else {
        rodape({{"{marcar}", "marcar"}, {"{desmarcar}", "remover"}, {"{mover}", "mover"}, {"{limpar}", "limpar marcadores"},
                {"{mapa}", "fechar"}});
    }
    terminar();
}

}  // namespace ui

bool world_map_screen_to_tile(float screen_x, float screen_y, int& out_tile_x, int& out_tile_y) {
    if (!g_world) return false;
    const ui::VistaMapa v = ui::vista_do_mapa(GetScreenWidth(), GetScreenHeight(), ui::escala_menu());
    const Vector2 c = v.coluna(screen_x / v.s, screen_y / v.s);
    out_tile_x = (int)std::floor(c.x);
    out_tile_y = (int)std::floor(c.y);
    return g_world->in_bounds(out_tile_x, out_tile_y);
}
