#include "dial.h"

#include "map_screen.h"
#include "map_texture.h"
#include "menu_state.h"     // escala_menu
#include "ui_canvas.h"

#include "camera.h"
#include "config_types.h"
#include "game_state.h"
#include "creatures.h"
#include "input.h"
#include "minimap.h"
#include "modules_building.h"
#include "player_physics.h"
#include "session_state.h"
#include "world.h"

#include <algorithm>
#include <cmath>
#include <string>

extern World* g_world;
extern MapConfig g_map_cfg;
extern MiniMapRuntime g_minimap;
extern GameSettings g_settings;
extern float g_player_oxygen;
extern int g_base_x, g_base_y;

namespace ui {
namespace {

constexpr float kAro = 99.0f;
constexpr int kLadoBase = 128;
// Colunas recalculadas por quadro enquanto a textura do mundo nao fica pronta (cerca de 1 ms).
constexpr int kFatia = 3 * kBlocoMapa * kBlocoMapa;

bool g_prev_mais = false, g_prev_menos = false;
SESSION_STATE(g_prev_mais);
SESSION_STATE(g_prev_menos);

void vertice(float x, float y, float u, float v, Color c) {
    rlColor4ub(c.r, c.g, c.b, c.a);
    rlTexCoord2f(u, v);
    rlVertex2f(x, y);
}

// Disco recortado da textura do mundo, centrado no jogador.
void disco_do_mapa(float cx, float cy, float lado) {
    const Texture2D t = mapa_textura();
    if (!t.id) return;
    constexpr int n = 64;
    const float u = g_player.pos.x / t.width, v = g_player.pos.y / t.height;
    const float ru = lado * 0.5f / t.width, rv = lado * 0.5f / t.height;
    const Color c{255, 255, 255, 235};
    rlSetTexture(t.id);
    rlBegin(RL_QUADS);
    for (int i = 0; i < n; ++i) {
        const float a = 2.0f * PI * i / n, b = 2.0f * PI * (i + 1) / n;
        rlCheckRenderBatchLimit(4);
        vertice(cx, cy, u, v, c);
        vertice(cx + std::cos(b) * kDialRaio, cy + std::sin(b) * kDialRaio, u + std::cos(b) * ru,
                v + std::sin(b) * rv, c);
        vertice(cx + std::cos(a) * kDialRaio, cy + std::sin(a) * kDialRaio, u + std::cos(a) * ru,
                v + std::sin(a) * rv, c);
        vertice(cx, cy, u, v, c);
    }
    rlEnd();
    rlSetTexture(0);
}

void marcador_no_disco(float cx, float cy, float k, float x, float y, const char* ic, Color cor, bool na_borda) {
    const float dx = (x - g_player.pos.x) * k, dy = (y - g_player.pos.y) * k;
    const float r = std::sqrt(dx * dx + dy * dy);
    if (r <= kDialRaio - 9) {
        disco(cx + dx, cy + dy, 9.5f, kTinta, 0.72f);
        icone(ic, cx + dx, cy + dy, 15, cor);
        return;
    }
    if (!na_borda) return;
    const float nx = dx / r, ny = dy / r, R = kDialRaio - 8;
    const float px = cx + nx * R, py = cy + ny * R;
    auto seta = [&](float ponta, float base, float meia, Color c, float a) {
        tri(px + nx * ponta, py + ny * ponta, px - nx * base - ny * meia, py - ny * base + nx * meia,
            px - nx * base + ny * meia, py - ny * base - nx * meia, c, a);
    };
    seta(9, 6, 8.5f, kTinta, 0.85f);
    seta(6.5f, 4.4f, 6, cor, 1.0f);
}

void criaturas(float cx, float cy, float k) {
    for (const Creature& c : g_creatures) {
        const float dx = (c.x - g_player.pos.x) * k, dy = (c.z - g_player.pos.y) * k;
        if (dx * dx + dy * dy > (kDialRaio - 9) * (kDialRaio - 9)) continue;
        const bool elite = enemy_archetype(c.type).elite;
        disco(cx + dx, cy + dy, elite ? 5.0f : 3.6f, kTinta, 0.9f);
        disco(cx + dx, cy + dy, elite ? 3.8f : 2.6f, kSinal);
        if (elite) anel(cx + dx, cy + dy, 5.6f, 7.2f, 0, 360, kSinal);
    }
}

// Seta do jogador: segue a camera (o corpo so' gira andando, e parado e' quando se olha o mapa).
void jogador(float cx, float cy) {
    const float a = -g_camera.yaw * PI / 180.0f, co = std::cos(a), se = std::sin(a);
    auto p = [&](float x, float y) { return Vector2{cx + x * co - y * se, cy + x * se + y * co}; };
    const Vector2 s0 = p(0, -13), s1 = p(9.5f, 11), s2 = p(-9.5f, 11);
    tri(s0.x, s0.y, s1.x, s1.y, s2.x, s2.y, kTinta, 0.95f);
    const Vector2 p0 = p(0, -10), p1 = p(7, 8.6f), p2 = p(0, 5), p3 = p(-7, 8.6f);
    tri(p0.x, p0.y, p1.x, p1.y, p2.x, p2.y, kLume);
    tri(p0.x, p0.y, p2.x, p2.y, p3.x, p3.y, kLume);
}

}  // namespace

int mostrador_lado() {
    const float z = g_map_cfg.minimap_zoom;
    return z < 0.75f ? kLadoBase / 2 : z > 1.5f ? kLadoBase * 2 : kLadoBase;
}

void mostrador_zoom(int passo) {
    const int lado = passo < 0 ? std::max(kLadoBase / 2, mostrador_lado() / 2)
                               : std::min(kLadoBase * 2, mostrador_lado() * 2);
    g_map_cfg.minimap_zoom = (float)lado / kLadoBase;
}

void mostrador_teclas() {
    const bool mais = key_down(KEY_EQUAL) || key_down(KEY_KP_ADD);
    const bool menos = key_down(KEY_MINUS) || key_down(KEY_KP_SUBTRACT);
    if (mais && !g_prev_mais) mostrador_zoom(-1);
    if (menos && !g_prev_menos) mostrador_zoom(+1);
    g_prev_mais = mais;
    g_prev_menos = menos;
}

void mostrador_draw() {
    if (!g_world) return;
    const float cx = kDialX, cy = vh() - kDialBaixo, lado = (float)mostrador_lado(), k = 2.0f * kDialRaio / lado;

    mapa_textura_atualizar(kFatia);
    const int px = (int)g_player.pos.x, py = (int)g_player.pos.y, meio = (int)lado / 2 + 2;
    mapa_textura_garantir(px - meio, py - meio, px + meio, py + meio);

    disco(cx, cy, kDialCoroa, kTinta, 0.54f);
    anel(cx, cy, kDialCoroa - 1.4f, kDialCoroa, 0, 360, kOsso, 0.20f);
    disco(cx, cy, kDialRaio, kTinta);
    disco_do_mapa(cx, cy, lado);
    anel_suave(cx, cy, kDialRaio * 0.62f, kDialRaio, 0, 360, kTinta, 0.0f, 0.62f);
    cone(cx, cy, 62, -g_camera.yaw, 64, kLume, 0.42f);
    anel(cx, cy, kDialRaio, kDialRaio + 1.5f, 0, 360, kOsso, 0.34f);

    const float o2 = std::clamp(g_player_oxygen, 0.0f, 100.0f);
    const Color cor = nivel(o2);
    aro(cx, cy, kAro, 60, 5, aceso(o2 / 100.0f, 60, cor), {0, 360, o2 <= 25 ? 2.8f : 2.0f, 8, 13, true});
    tri(cx - 6.5f, cy - 107, cx + 6.5f, cy - 107, cx, cy - 92, kLume);

    for (const Module& m : g_modules) {
        const float dx = (m.x + 0.5f - g_player.pos.x) * k, dy = (m.y + 0.5f - g_player.pos.y) * k;
        if (dx * dx + dy * dy <= (kDialRaio - 9) * (kDialRaio - 9)) icone_sombra("modulo", cx + dx, cy + dy, 13, kOsso);
    }
    marcador_no_disco(cx, cy, k, g_base_x + 0.5f, g_base_y + 0.5f, "base", kOsso, true);
    for (const MapWaypoint& wp : g_minimap.waypoints) {
        if (wp.visible) marcador_no_disco(cx, cy, k, wp.x + 0.5f, wp.y + 0.5f, "marcador", kAmbar, true);
    }
    for (const LocalMapa& l : locais_do_mapa()) {
        marcador_no_disco(cx, cy, k, l.x + 0.5f, l.y + 0.5f, l.icone.c_str(), l.missao ? kLume : kOsso, l.missao);
    }
    criaturas(cx, cy, k);
    jogador(cx, cy);

    if (o2 <= 25) {
        const int v = (int)std::ceil(o2);
        capsula(cx - 29, cy + 55, 58, 24, 0.80f);
        icone(v <= 10 ? "critico" : "alerta", cx - 14, cy + 67, 16, cor);
        num(std::to_string(v), cx, cy + 73.5f, {kTxRotulo, cor, 0, 0, 1, false});
    }
}

}  // namespace ui

void render_minimap(int win_w, int win_h) {
    ui::comecar(win_w, win_h, g_settings.ui_scale);
    ui::mostrador_draw();
    ui::terminar();
}

float minimap_right_edge_x(int, int win_h) {
    return (ui::kDialX + ui::kDialCoroa) * win_h / 1080.0f * g_settings.ui_scale;
}
