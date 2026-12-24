// Planeta (alto centro): sol, hora, temperatura, fase e terraformacao.

#include "hud_interno.h"

#include "config_types.h"
#include "game_state.h"
#include "world.h"

#include <cmath>
#include <cstdio>

extern float g_day_time, g_temperature, g_terraform;
extern TerraPhase g_phase;

namespace ui {

void desenhar_planeta() {
    if (g_hud.t_planeta.t <= 0) return;
    const int sol = (int)(g_day_time / kDayLength) + 1;
    const int minutos = (int)(std::fmod(g_day_time, kDayLength) / kDayLength * 24 * 60) / 10 * 10;
    const int graus = (int)std::lround(g_temperature);
    char rotulo[64];
    std::snprintf(rotulo, sizeof(rotulo), "SOL %d   %02d:%02d   %s%d °C", sol, minutos / 60, minutos % 60,
                  graus < 0 ? "–" : "", std::abs(graus));
    Camada camada(g_hud.t_planeta.alfa(), 0, -entrada(g_hud.t_planeta));
    Placa p;
    p.rotulo = rotulo;
    p.texto = std::string(phase_name(g_phase)) + ", " + std::to_string((int)g_terraform) + "% terraformado";
    p.centro = true;
    p.instr.cor = kLume;
    p.instr.nivel = g_terraform / 100;
    // Tela estreita (escala alta): desce para nao encostar no rastreador e na base.
    placa(vw() / 2, kMargemHud + 30 + (vw() < 1600 ? 76 : 0), "terraformacao", p);
}

}  // namespace ui
