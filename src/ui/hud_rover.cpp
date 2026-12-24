// Painel do rover (baixo direita): velocidade em 270 graus; bateria e casco na abertura de baixo.

#include "hud_interno.h"

#include <cmath>

namespace ui {

void campanha_rover(const PainelRover* r) { g_hud.rover = r ? std::optional<PainelRover>(*r) : std::nullopt; }

void desenhar_rover() {
    if (!g_hud.rover) return;
    const PainelRover& e = *g_hud.rover;
    const float cx = vw() - 176, cy = vh() - 176, r = 102, coroa = 128, vmax = 60;
    disco(cx, cy, coroa, kTinta, 0.60f);
    anel(cx, cy, coroa - 1.4f, coroa, 0, 360, kOsso, 0.20f);
    const float v = std::min(1.0f, e.kmh / vmax);
    aro(cx, cy, r, 41, 10, [&](int i) { return Marca{kOsso, i / 40.0f <= v ? 1.0f : 0.28f}; }, {230, 490, 2.4f, 10, 17});
    const float an = (230 + 260 * v - 90) * DEG2RAD;
    rlPushMatrix();
    rlTranslatef(cx + std::cos(an) * (r + 16), cy + std::sin(an) * (r + 16), 0);
    rlRotatef(an * RAD2DEG + 90, 0, 0, 1);
    tri(0, 8, 7, -5, -7, -5, kLume);
    rlPopMatrix();
    icone("farol", cx, cy - 56, 24, e.farol ? kLume : kOsso, e.farol ? 1.0f : 0.40f);
    num(std::to_string(e.kmh), cx, cy + 14, {56, kOsso, 0.5f, 0, 1, false});
    txt("km/h", cx, cy + 40, {kTxRotulo, kOsso2, 0.5f, 0, 1, false});

    const struct { const char* ic; int v, s; } lados[] = {{"bateria", e.bateria, -1}, {"escudo", e.casco, 1}};
    for (const auto& l : lados) {
        const Color c = nivel((float)l.v);
        aro(cx, cy, r, 11, 5, [&](int i) { return i / 10.0f <= l.v / 100.0f ? Marca{c, 1.0f} : Marca{kOsso, 0.28f}; },
            {180 - l.s * 6.0f, 180 - l.s * 42.0f, 3, 10, 14});
        const float a = (180 - l.s * 24 - 90) * DEG2RAD;
        icone(l.ic, cx + std::cos(a) * (r - 25), cy + std::sin(a) * (r - 25), 22, c);
    }

    float y = vh() - 72;
    auto fora = [&](const char* ic, const std::string& s, Color c) {
        const float w = medir(s, kTxApoio) + 58, x = cx - coroa - 2 - w;
        capsula(x, y - 17, w, 34, 0.72f);
        icone(ic, x + 24, y, 22, c);
        txt(s, x + 42, y + 7, {kTxApoio, c, 0, 0, 1, false});
        y -= 42;
    };
    fora("bateria", milhar(e.autonomia_km, 1) + " km", nivel((float)e.bateria));
    // Casco por extenso so' quando preocupa.
    if (e.casco <= 50) fora("escudo", std::to_string(e.casco), nivel((float)e.casco));
}

}  // namespace ui
