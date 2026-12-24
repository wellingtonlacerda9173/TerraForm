// Base (alto direita): integridade no instrumento grande, reservas em satelites embaixo.

#include "hud_interno.h"

#include "modules_building.h"

#include <cmath>

extern float g_base_energy, g_base_water, g_base_oxygen, g_base_food, g_base_integrity;

namespace ui {

void desenhar_base() {
    if (g_hud.t_base.t <= 0) return;
    Camada camada(g_hud.t_base.alfa(), entrada(g_hud.t_base), 0);
    const float x = vw() - kMargemHud - 30;

    Placa p;
    p.rotulo = "BASE";
    p.texto = "Integridade " + std::to_string((int)g_base_integrity) + "%";
    p.instr.lado = -1;
    p.instr.cor = nivel(g_base_integrity);
    p.instr.nivel = g_base_integrity / 100;
    placa(x, kMargemHud + 30, "base", p);

    const struct { const char* ic; float v, max, taxa; } reservas[] = {
        {"energia", g_base_energy, 500, g_rate_energy},
        {"agua", g_base_water, 200, g_rate_water},
        {"oxigenio", g_base_oxygen, 200, g_rate_oxygen},
        {"comida", g_base_food, 200, g_rate_food}};
    float y = kMargemHud + 60 + 12 + 21.5f;
    for (const auto& r : reservas) {
        const Color c = nivel(100 * r.v / r.max);
        const float taxa = std::fabs(r.taxa) < 0.05f ? 0.0f : r.taxa;
        const Color tc = taxa < 0 ? kAmbar : kOsso;
        const std::string v = std::to_string((int)r.v);
        const std::string s = std::string(taxa > 0 ? "+" : taxa < 0 ? "–" : "") + milhar(std::fabs(taxa), 1) + "/min";
        const float w = v.size() * 11.4f, wt = medir(s, kTxApoio);
        Instr i;
        i.lado = -1;
        i.cor = c;
        i.nivel = r.v / r.max;
        i.larg = w + wt + 58;
        instrumento(x, y, 21.5f, r.ic, i);
        num(v, x - 32, y + 7, {kTxApoio, c, 1, 0, 1, false});
        num(s, x - 32 - w - 14, y + 7, {kTxApoio, tc, 1, 0, 1, false});
        if (taxa != 0) icone(taxa > 0 ? "subir" : "descer", x - 32 - w - 14 - wt - 12, y, 13, tc);
        y += 50;
    }
}

}  // namespace ui
