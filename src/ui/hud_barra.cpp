// Barra de elementos: a cauda do botao da ferramenta se estica e mostra 6 de 13.

#include "hud_interno.h"

#include "action_text.h"
#include "inventory_crafting.h"
#include "ui_hud.h"

#include <algorithm>

namespace ui {
namespace {

constexpr float kPasso = 72.0f;

}  // namespace

void hud_usou_barra() { g_hud.barra_resta = 2.5f; }

void trocar_elemento(int sentido) {
    const Block atual = g_selected == Block::LaserPistol ? g_hud.ultima_ferramenta : g_selected;
    int i = 0;
    while (i < kElementSlotCount && kElementSlots[i] != atual) ++i;
    i = i == kElementSlotCount ? 0 : (i + sentido + kElementSlotCount) % kElementSlotCount;
    g_selected = kElementSlots[i];
    const int rol = hud_elements_scroll();
    hud_elements_scroll_by(std::clamp(rol, i - kElementVisibleSlots + 1, i) - rol);
}

void desenhar_barra() {
    g_hud_pointer_over_button = false;
    g_hud_pointer_over_elements = false;
    if (!g_hud.lugares.maos) return;

    const float xb = vw() - 88, y = vh() - 88, x1 = xb - 74, x0 = x1 - kElementVisibleSlots * kPasso;
    const float esquerda = x0 - 46;
    const float k = g_hud.t_barra.alfa();
    const bool aberta = g_hud.t_barra.t > 0;
    const bool no_botao = mouse_no_circulo(xb, y, 46);
    const bool na_barra = aberta && mouse_em(esquerda, y - 46, xb + 46 - esquerda, 92);
    // Sobre o botao ou a barra: a roda rola a barra e o clique nao chega ao mundo.
    g_hud_pointer_over_button = no_botao || na_barra;
    g_hud_pointer_over_elements = no_botao || na_barra;
    if (no_botao || na_barra) hud_usou_barra();

    if (g_q.clique && no_botao) {
        alternar_arma();
        g_q.clique = false;
    }
    if (!aberta) return;

    const int rol = hud_elements_scroll(), max_rol = kElementSlotCount - kElementVisibleSlots;
    const float inicio = xb - 46 + (esquerda - (xb - 46)) * k;
    capsula(inicio, y - 46, xb + 46 - inicio, 92, 0.74f);
    opacidade(k);
    if (dicas_de_controle()) {
        tecla("{elemento_antes}", x0 - 20, y, kOsso, 26.0f);
        tecla("{elemento_depois}", x1 + 16, y, kOsso, 26.0f);
    } else {
        icone("seta_esq", x0 - 14, y, 22, kOsso, rol > 0 ? 1.0f : 0.3f);
        icone("seta_dir", x1 + 14, y, 22, kOsso, rol < max_rol ? 1.0f : 0.3f);
    }
    if (g_q.clique && mouse_em(x0 - 30, y - 30, 32, 60)) hud_elements_scroll_by(-1);
    if (g_q.clique && mouse_em(x1 - 2, y - 30, 32, 60)) hud_elements_scroll_by(1);

    for (int i = 0; i < kElementVisibleSlots; ++i) {
        const Block b = kElementSlots[rol + i];
        const Elemento* e = elemento(b);
        const bool sel = g_selected == b;
        const float x = x0 + kPasso * (i + 0.5f);
        const int q = std::max(0, g_inventory[(int)b]);
        const float a = q ? 1.0f : 0.45f;
        if (g_q.clique && mouse_em(x - kPasso / 2, y - 46, kPasso, 92)) g_selected = b;
        if (!dicas_de_controle()) txt(std::to_string(i + 1), x - 28, y - 18, {kTxRotulo, sel ? kLume : kOsso2, 0, 0, 1, false});
        icone(e->icone, x + 2, y - 11, sel ? 34.0f : 28.0f, e->cor, a);
        num(std::to_string(q), x + 2, y + 25, {kTxApoio, sel ? kLume : q ? kOsso : kOsso2, 0.5f, 0, 1, false});
        if (sel) {
            tri(x - 5, y - 46, x + 9, y - 46, x + 2, y - 34, kLume);
            const float w = medir(e->nome, kTxApoio) + 28;
            capsula(x + 2 - w / 2, y - 84, w, 32, 0.74f);
            txt(e->nome, x + 2, y - 61, {kTxApoio, kOsso, 0.5f, 0, 1, false});
        }
    }
    for (int i = 0; i < kElementSlotCount; ++i) {
        const bool v = i >= rol && i < rol + kElementVisibleSlots;
        const float x = (x0 + x1) / 2 + (i - 6) * 9;
        linha(x, y + 32, x, y + 39, 2.2f, kOsso, v ? 0.95f : 0.32f);
    }
    opacidade(1.0f);
    if (g_q.clique && na_barra) g_q.clique = false;
}

}  // namespace ui
