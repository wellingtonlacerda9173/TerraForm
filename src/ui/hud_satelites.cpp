// Sinais vitais em volta do mostrador, em posicao fixa.

#include "hud_interno.h"

#include "game_clock.h"
#include "player_physics.h"

#include <cmath>

extern float g_player_water, g_player_food, g_suit_integrity;

namespace ui {

void desenhar_satelites() {
    static const char* kIcone[kVitais] = {"vida", "traje", "agua", "comida", "jato"};
    static const float kAngulo[kVitais] = {58, 32, 6, -20, -46};
    const float valor[kVitais] = {(float)g_player.hp, g_suit_integrity, g_player_water, g_player_food,
                                  g_player.jetpack_fuel};
    const float cx = 160, cy = vh() - 160;
    for (int k = 0; k < kVitais; ++k) {
        const Sinal& s = g_hud.sinal[k];
        const Transicao& t = g_hud.t_sinal[k];
        if (t.t <= 0) continue;
        const float an = kAngulo[k] * DEG2RAD, x = cx + std::cos(an) * 146, y = cy - std::sin(an) * 146;
        const float v = valor[k];
        const Color c = nivel(v);
        const bool numero = g_hud.pulso.ativo() || v <= 25;
        const std::string n = std::to_string((int)v);
        // Pisca 3x na troca de atencao/critico; critico fixo pulsa so' o icone a 1 Hz.
        const bool apagado = s.pisca > 0 && std::fmod(s.pisca, 0.2f) > 0.1f;
        const float pulso = v <= 10 ? 0.875f + 0.125f * std::sin((float)game_time() * 2 * PI) : 1.0f;
        const float volta = entrada(t);
        Camada camada(t.alfa(), -volta, volta);
        Instr i;
        i.cor = c;
        i.nivel = v / 100;
        i.larg = numero ? 22 + n.size() * 11.4f : 0;
        i.alfa_icone = apagado ? 0.3f : pulso;
        instrumento(x, y, 21.5f, kIcone[k], i);
        if (v <= 25) tri(x + 13, y - 25, x + 27, y - 25, x + 20, y - 12, c, apagado ? 0.3f : 1.0f);
        if (numero) num(n, x + 30, y + 7, {kTxApoio, c, 0, 0, 1, false});
    }
}

}  // namespace ui
