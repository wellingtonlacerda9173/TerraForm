// Botao redondo da ferramenta/arma e o item em maos (baixo direita).

#include "hud_interno.h"

#include "creatures.h"
#include "inventory_crafting.h"

#include <cmath>

namespace ui {

void alternar_arma() {
    if (g_inventory[(int)Block::LaserPistol] <= 0) return;
    if (g_selected == Block::LaserPistol) {
        g_selected = g_hud.ultima_ferramenta;
    } else {
        g_hud.ultima_ferramenta = g_selected;
        g_selected = Block::LaserPistol;
    }
}

void desenhar_maos() {
    const float x = vw() - 88, y = vh() - 88, r = 38;
    const bool arma = g_selected == Block::LaserPistol;
    // Com a barra aberta o item aparece nela; a cauda dele sairia por cima.
    const Elemento* item = arma ? nullptr : elemento(g_selected);
    if (item && g_hud.t_barra.t <= 0) {
        const std::string qtd = std::to_string(std::max(0, g_inventory[(int)g_selected]));
        const float q = qtd.size() * kTxItem * 0.57f;
        const float an = g_hud.t_nome.alfa();
        const float n = an > 0 ? (medir(item->nome, kTxApoio) + 14) * an : 0;
        const float xi = x - r - 16, w = q + n + 62;
        const float a = qtd == "0" ? 0.45f : 1.0f;
        capsula(xi - w, y - 24, w + 16 + r, 48, 0.60f);
        num(qtd, xi, y + 10, {kTxItem, kOsso, 1, 0, a});
        if (an > 0) txt(item->nome, xi - q - 14, y + 7, {kTxApoio, kOsso2, 1, 0, a * an});
        icone(item->icone, xi - q - n - 30, y, 32, item->cor, a);
    }
    disco(x, y, r, kTinta, item ? 0.80f : 0.72f);
    anel(x, y, r - 1.2f, r + 1.2f, 0, 360, arma ? kLume : kOsso, arma ? 1.0f : 0.8f);
    icone(arma ? "pistola" : "minerar", x, y, 38, arma ? kLume : kOsso);
    if (!arma) return;
    for (int i = 0; i < 3; ++i) {
        const float an = (180 + (1 - i) * 15 - 90) * DEG2RAD, raio = r + 11;
        const float px = x + std::cos(an) * raio, py = y + std::sin(an) * raio;
        disco(px, py, 5.4f, kTinta, 0.72f);
        if (i < weapon_level()) disco(px, py, 3.4f, kLume);
        else anel(px, py, 1.8f, 3.4f, 0, 360, kOsso, 0.7f);
    }
}

}  // namespace ui
