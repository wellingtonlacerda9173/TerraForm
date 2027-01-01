// Aviso (alto centro): um por vez, com prioridade.

#include "hud_interno.h"

#include "audio.h"

namespace ui {

void avisar(const std::string& texto, TipoAviso tipo) {
    if (tipo == TipoAviso::Critico) play_ui_sound(UiSound::Warning);
    g_hud.avisos.empurrar(texto, tipo);
}

void desenhar_aviso() {
    if (g_hud.t_aviso.t <= 0) return;
    const Aviso& a = g_hud.aviso_visto;
    const char* ic = a.tipo == TipoAviso::Info ? "info" : a.tipo == TipoAviso::Aviso ? "alerta"
                     : a.tipo == TipoAviso::Critico ? "critico" : a.texto == "Controle conectado" ? "jogo" : "controle_fora";
    const Color cor = a.tipo == TipoAviso::Aviso ? kAmbar : a.tipo == TipoAviso::Critico ? kSinal : kLume;
    const float total = medir(a.texto, kTxCorpo) + 78, x = vw() / 2 - total / 2 + 25;
    const float y = 160 + g_hud.lugares.aviso_y + (vw() < 1600 ? 76 : 0);
    Camada camada(g_hud.t_aviso.alfa(), 0, -entrada(g_hud.t_aviso));
    Instr i;
    i.cor = cor;
    i.nivel = 1;
    i.larg = total - 50;
    i.t = 28;
    instrumento(x, y, 25, ic, i);
    txt(a.texto, x + 35, y + 9, {kTxCorpo, kOsso, 0, 0, 1, false});
}

}  // namespace ui
