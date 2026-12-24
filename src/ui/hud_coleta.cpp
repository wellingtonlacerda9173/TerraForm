// Coleta (baixo direita): uma linha por item, a mais nova embaixo.

#include "hud_interno.h"

#include "game_state.h"

#include <algorithm>

namespace ui {

void desenhar_coleta() {
    float y = vh() - 194;
    int linhas = 0;
    for (auto it = g_collect_popups.rbegin(); it != g_collect_popups.rend() && linhas < 4; ++it, ++linhas) {
        const Elemento* e = elemento(it->item);
        if (!e) continue;
        const std::string s = "+" + std::to_string(it->amount) + " " + e->nome;
        const float w = medir(s, kTxApoio), a = std::min(1.0f, it->life / 0.26f);
        capsula(vw() - kMargemHud - w - 58, y - 16, w + 58, 32, 0.66f * a);
        txt(s, vw() - kMargemHud - 16, y + 7, {kTxApoio, kOsso, 1, 0, a, false});
        icone(e->icone, vw() - kMargemHud - w - 36, y, 24, e->cor, a);
        y -= 38;
    }
}

}  // namespace ui
