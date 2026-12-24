#include "map_texture.h"

#include "blocks.h"
#include "config_types.h"
#include "minimap.h"       // g_geo_debug_mode
#include "world.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

extern World* g_world;
extern MiniMapRuntime g_minimap;

namespace ui {
namespace {

struct Ret {
    int x0 = 1 << 30, y0 = 1 << 30, x1 = -1, y1 = -1;
    bool vazio() const { return x1 < x0 || y1 < y0; }
    void juntar(int a, int b, int c, int d) {
        x0 = std::min(x0, a);
        y0 = std::min(y0, b);
        x1 = std::max(x1, c);
        y1 = std::max(y1, d);
    }
};

// Cache: nao e' estado de jogo, se refaz a partir do mundo.
struct Cache {
    const World* dono = nullptr;
    int w = 0, h = 0, blocos_x = 0, blocos_y = 0, proximo = 0, debug = 0;
    float altura_min = 0.0f, altura_max = 1.0f;
    std::vector<Color> pixels;
    std::vector<Ret> sujo, subir;
    Texture2D textura{};
    bool mipmaps_velhos = true;
    bool nevoa = false;    // desligada: o mapa mostra o mundo inteiro (pedido do jogador)
} g_c;

constexpr Color kFora{12, 8, 6, 255};

struct Rgb {
    float r, g, b;
};

Rgb mistura(Rgb a, Rgb b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }

void invalidar_tudo() {
    for (int i = 0; i < (int)g_c.sujo.size(); ++i) {
        const int x = (i % g_c.blocos_x) * kBlocoMapa, y = (i / g_c.blocos_x) * kBlocoMapa;
        g_c.sujo[i].juntar(x, y, std::min(x + kBlocoMapa, g_c.w) - 1, std::min(y + kBlocoMapa, g_c.h) - 1);
    }
    g_c.proximo = 0;
}

bool sincronizar() {
    if (!g_world || g_world->w <= 0 || g_world->h <= 0) return false;
    const bool outro = g_c.dono != g_world || g_c.w != g_world->w || g_c.h != g_world->h;
    if (!outro && !g_minimap.dirty_full && g_c.debug == g_geo_debug_mode) return true;

    if (outro && (g_c.w != g_world->w || g_c.h != g_world->h)) {
        if (g_c.textura.id) UnloadTexture(g_c.textura);
        g_c.textura = {};
        g_c.w = g_world->w;
        g_c.h = g_world->h;
        g_c.blocos_x = (g_c.w + kBlocoMapa - 1) / kBlocoMapa;
        g_c.blocos_y = (g_c.h + kBlocoMapa - 1) / kBlocoMapa;
        g_c.pixels.assign((size_t)g_c.w * g_c.h, kFora);
        g_c.sujo.assign((size_t)g_c.blocos_x * g_c.blocos_y, Ret{});
        g_c.subir.assign(g_c.sujo.size(), Ret{});
    }
    g_c.dono = g_world;
    g_c.debug = g_geo_debug_mode;
    g_minimap.dirty_full = false;

    float menor = 1e9f, maior = -1e9f;
    for (int y = 0; y < g_c.h; y += 8) {
        for (int x = 0; x < g_c.w; x += 8) {
            const float a = (float)g_world->height_at(x, y);
            menor = std::min(menor, a);
            maior = std::max(maior, a);
        }
    }
    g_c.altura_min = menor;
    g_c.altura_max = std::max(maior, menor + 1.0f);
    invalidar_tudo();
    return true;
}

Rgb cor_do_solo(Block solo) {
    switch (solo) {
        case Block::Water:  return {62, 92, 118};
        case Block::Ice:    return {118, 146, 164};
        case Block::Snow:   return {170, 166, 160};
        case Block::Lava:   return {232, 106, 28};
        case Block::Sand:   return {146, 101, 66};
        case Block::Stone:  return {108, 81, 66};
        case Block::Basalt: return {74, 58, 53};
        case Block::Grass:  return {92, 108, 62};
        case Block::Dirt:   return {120, 74, 50};
        default:            return {112, 76, 55};
    }
}

// Minerios: ferro, cobre e metal tem que se distinguir no mapa (pedido do jogador); o carvao desenha as
// fendas.
bool cor_do_objeto(Block b, Rgb& cor) {
    switch (b) {
        case Block::Coal:    cor = {30, 24, 22}; return true;
        case Block::Iron:    cor = {146, 116, 108}; return true;
        case Block::Copper:  cor = {224, 138, 62}; return true;
        case Block::Metal:   cor = {186, 196, 210}; return true;
        case Block::Organic: cor = {40, 150, 150}; return true;
        case Block::Crystal: cor = {160, 122, 180}; return true;
        default:             return false;
    }
}

// Depuracao da geologia (F4, so' desenvolvimento).
Color cor_de_debug(int x, int y) {
    if (g_geo_debug_mode == 2) {
        const float t = std::clamp((float)g_world->height_at(x, y) / 160.0f, 0.0f, 1.0f);
        return {(unsigned char)(255 * std::clamp(t * 2.0f - 0.4f, 0.1f, 0.95f)),
                (unsigned char)(255 * std::clamp(0.2f + t * 1.1f, 0.0f, 0.95f)),
                (unsigned char)(255 * std::fabs(0.75f - t)), 255};
    }
    Rgb c;
    const Block o = g_world->get(x, y);
    if (o == Block::Components) return {76, 255, 102, 255};
    if (cor_do_objeto(o, c)) return {(unsigned char)c.r, (unsigned char)c.g, (unsigned char)c.b, 255};
    c = cor_do_solo(g_world->get_ground(x, y));
    const unsigned char l = (unsigned char)((c.r + c.g + c.b) / 9.0f);
    return {l, l, l, 255};
}

float altura(int x, int y) {
    x = std::clamp(x, 0, g_c.w - 1);
    y = std::clamp(y, 0, g_c.h - 1);
    return (float)g_world->heightmap[(size_t)y * g_c.w + x];
}

float visto(int x, int y) {
    if (g_minimap.explored.size() != (size_t)g_c.w * g_c.h) return 1.0f;
    int soma = 0;
    for (int dy = -4; dy <= 4; dy += 4) {
        for (int dx = -4; dx <= 4; dx += 4) {
            const int a = std::clamp(x + dx, 0, g_c.w - 1), b = std::clamp(y + dy, 0, g_c.h - 1);
            soma += g_minimap.explored[(size_t)b * g_c.w + a] ? 1 : 0;
        }
    }
    return soma / 9.0f;
}

Color cor_da_coluna(int x, int y) {
    // Borda escura: e' o que a amostragem repete fora do mundo.
    if (x == 0 || y == 0 || x == g_c.w - 1 || y == g_c.h - 1) return kFora;
    if (g_geo_debug_mode != 0) return cor_de_debug(x, y);

    const size_t i = (size_t)y * g_c.w + x;
    const Block objeto = g_world->tiles[i], solo = g_world->ground[i];
    const bool liquido = solo == Block::Water || solo == Block::Ice || solo == Block::Lava;
    Rgb c = cor_do_solo(objeto == Block::Water || objeto == Block::Ice ? objeto : solo);
    Rgb o;
    if (objeto != Block::Air) {   // a maioria das colunas
        if (is_base_structure(objeto)) c = {150, 140, 132};
        else if (is_module(objeto)) c = {196, 178, 148};
        else if (cor_do_objeto(objeto, o)) c = mistura(c, o, objeto == Block::Coal ? 0.85f : 0.62f);
    }

    const float faixa = g_c.altura_max - g_c.altura_min;
    const float t = std::clamp((altura(x, y) - g_c.altura_min) / faixa, 0.0f, 1.0f);
    if (faixa > 40.0f && !liquido) {
        const float pico = std::clamp((t - 0.62f) / 0.3f, 0.0f, 1.0f);
        c = mistura(c, {172, 164, 156}, pico * 0.8f);
    }

    // Luz de noroeste pela inclinacao (nunca pela altura absoluta).
    const float gx = (altura(x + 2, y) - altura(x - 2, y)) * 0.25f;
    const float gy = (altura(x, y + 2) - altura(x, y - 2)) * 0.25f;
    const float d = (gx + gy) * 0.8f;
    float luz = (1.0f + 0.85f * d / (1.0f + std::fabs(d))) / (1.0f + 0.05f * std::sqrt(gx * gx + gy * gy));
    if (liquido) luz = 0.5f + luz * 0.5f;
    const uint32_t ruido = ((uint32_t)x * 73856093u) ^ ((uint32_t)y * 19349663u);
    luz *= (0.90f + 0.2f * t) * (0.975f + (float)((ruido >> 7) & 15) / 300.0f);

    c = {c.r * luz, c.g * luz, c.b * luz};
    if (g_c.nevoa) c = mistura({kFora.r + 8.0f, kFora.g + 6.0f, kFora.b + 5.0f}, c, visto(x, y));
    return {(unsigned char)std::min(255.0f, c.r), (unsigned char)std::min(255.0f, c.g),
            (unsigned char)std::min(255.0f, c.b), 255};
}

int recalcular(int bloco) {
    Ret& r = g_c.sujo[bloco];
    if (r.vazio()) return 0;
    for (int y = r.y0; y <= r.y1; ++y) {
        for (int x = r.x0; x <= r.x1; ++x) g_c.pixels[(size_t)y * g_c.w + x] = cor_da_coluna(x, y);
    }
    const int n = (r.x1 - r.x0 + 1) * (r.y1 - r.y0 + 1);
    g_c.subir[bloco].juntar(r.x0, r.y0, r.x1, r.y1);
    r = Ret{};
    return n;
}

}  // namespace

void mapa_textura_marcar(int x, int y) {
    if (g_c.dono != g_world || !g_world || x < 0 || y < 0 || x >= g_c.w || y >= g_c.h) return;
    const int raio = g_c.nevoa ? 4 : 2;   // o sombreamento le os vizinhos
    const int x0 = std::max(0, x - raio), x1 = std::min(g_c.w - 1, x + raio);
    const int y0 = std::max(0, y - raio), y1 = std::min(g_c.h - 1, y + raio);
    for (int by = y0 / kBlocoMapa; by <= y1 / kBlocoMapa; ++by) {
        for (int bx = x0 / kBlocoMapa; bx <= x1 / kBlocoMapa; ++bx) {
            g_c.sujo[(size_t)by * g_c.blocos_x + bx].juntar(
                std::max(x0, bx * kBlocoMapa), std::max(y0, by * kBlocoMapa),
                std::min(x1, bx * kBlocoMapa + kBlocoMapa - 1), std::min(y1, by * kBlocoMapa + kBlocoMapa - 1));
        }
    }
}

int mapa_textura_atualizar(int max_pixels) {
    if (!sincronizar()) return 0;
    const int total = (int)g_c.sujo.size();
    int feitos = 0;
    for (int i = 0; i < total && feitos < max_pixels; ++i) {
        feitos += recalcular(g_c.proximo);
        g_c.proximo = (g_c.proximo + 1) % total;
    }
    return feitos;
}

int mapa_textura_garantir(int x0, int y0, int x1, int y1) {
    if (!sincronizar()) return 0;
    x0 = std::clamp(x0, 0, g_c.w - 1) / kBlocoMapa;
    x1 = std::clamp(x1, 0, g_c.w - 1) / kBlocoMapa;
    y0 = std::clamp(y0, 0, g_c.h - 1) / kBlocoMapa;
    y1 = std::clamp(y1, 0, g_c.h - 1) / kBlocoMapa;
    int feitos = 0;
    for (int by = y0; by <= y1; ++by) {
        for (int bx = x0; bx <= x1; ++bx) feitos += recalcular(by * g_c.blocos_x + bx);
    }
    return feitos;
}

Color mapa_textura_pixel(int x, int y) {
    if (g_c.dono != g_world || x < 0 || y < 0 || x >= g_c.w || y >= g_c.h) return kFora;
    return g_c.pixels[(size_t)y * g_c.w + x];
}

void mapa_textura_nevoa(bool ligada) {
    if (g_c.nevoa == ligada) return;
    g_c.nevoa = ligada;
    if (g_c.dono) invalidar_tudo();
}

Texture2D mapa_textura() {
    if (!sincronizar()) return {};
    if (!g_c.textura.id) {
        const Image imagem{g_c.pixels.data(), g_c.w, g_c.h, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
        g_c.textura = LoadTextureFromImage(imagem);
        SetTextureWrap(g_c.textura, TEXTURE_WRAP_CLAMP);
        SetTextureFilter(g_c.textura, TEXTURE_FILTER_BILINEAR);
        g_c.subir.assign(g_c.subir.size(), Ret{});
        g_c.mipmaps_velhos = true;
        return g_c.textura;
    }
    std::vector<Color> parte;
    for (Ret& r : g_c.subir) {
        if (r.vazio()) continue;
        const int w = r.x1 - r.x0 + 1, h = r.y1 - r.y0 + 1;
        parte.clear();
        for (int y = r.y0; y <= r.y1; ++y) {
            const Color* de = g_c.pixels.data() + (size_t)y * g_c.w + r.x0;
            parte.insert(parte.end(), de, de + w);
        }
        UpdateTextureRec(g_c.textura, {(float)r.x0, (float)r.y0, (float)w, (float)h}, parte.data());
        g_c.mipmaps_velhos = true;
        r = Ret{};
    }
    return g_c.textura;
}

void mapa_textura_mipmaps() {
    if (!g_c.textura.id || !g_c.mipmaps_velhos) return;
    GenTextureMipmaps(&g_c.textura);
    SetTextureFilter(g_c.textura, TEXTURE_FILTER_TRILINEAR);
    g_c.mipmaps_velhos = false;
}

void mapa_textura_descarregar() {
    if (g_c.textura.id) UnloadTexture(g_c.textura);
    g_c = Cache{};
}

}  // namespace ui
