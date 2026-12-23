// Aviso (alto centro): um por vez, com prioridade.

#include "hud_interno.h"

#include <cstring>

namespace ui {

void avisar(const std::string& texto, TipoAviso tipo) { g_hud.avisos.empurrar(texto, tipo); }

// minimap.cpp e o menu de construcao ainda mandam os textos antigos: aqui viram os da tabela 6.1.
// Texto fora da tabela passa como veio; destino vazio = nao avisa.
void avisar_legado(const std::string& texto) {
    static const struct { const char* de; const char* para; TipoAviso tipo; } kTabela[] = {
        {"Destroco encontrado", "Destroço encontrado. Registro anotado.", TipoAviso::Info},
        {"Scanner recarregando", "Scanner recarregando.", TipoAviso::Aviso},
        {"Scanner: atividade vulcanica", "Scanner: vulcão ativo por perto.", TipoAviso::Info},
        {"Scanner: sinal de estrutura", "Scanner: estrutura por perto.", TipoAviso::Info},
        {"Scanner: veio de metal", "Scanner: metal por perto.", TipoAviso::Info},
        {"Scanner: veio de cobre", "Scanner: cobre por perto.", TipoAviso::Info},
        {"Nada de interessante", "Nada por perto.", TipoAviso::Info},
        {"Limite de waypoints", "Limite de marcadores. Remova um.", TipoAviso::Aviso},
        {"Waypoint ja existe", "Já há um marcador aí.", TipoAviso::Aviso},
        {"Waypoint adicionado", "Marcador colocado.", TipoAviso::Info},
        {"Nenhum marcador", "Não há marcadores.", TipoAviso::Info},
        {"Marcador removido", "Marcador removido.", TipoAviso::Info},
        {"Aponte mais perto", "Aponte mais perto do marcador.", TipoAviso::Aviso},
        {"Todos os waypoints", "Marcadores apagados.", TipoAviso::Info},
        {"Ja em construcao", "Esse módulo já está em obra.", TipoAviso::Aviso},
        {"Modulo bloqueado", "Módulo bloqueado. Colete mais recursos.", TipoAviso::Aviso},
        {"Sem espaco", "Sem espaço na base para construir.", TipoAviso::Aviso},
        {"Recursos insuficientes", "Faltam recursos.", TipoAviso::Aviso},
        {"Obra iniciada: ", "", TipoAviso::Info},   // modules_building ja avisa, com acento
    };
    const size_t chegou = texto.find(" alcancado - marcador removido");
    if (chegou != std::string::npos) {
        avisar("Você chegou: " + texto.substr(0, chegou) + ".");
        return;
    }
    for (const auto& t : kTabela) {
        if (texto.compare(0, std::strlen(t.de), t.de) == 0) {
            avisar(t.para, t.tipo);
            return;
        }
    }
    avisar(texto);
}

void desenhar_aviso() {
    if (g_hud.t_aviso.t <= 0) return;
    const Aviso& a = g_hud.aviso_visto;
    const char* ic = a.tipo == TipoAviso::Info ? "info" : a.tipo == TipoAviso::Aviso ? "alerta" : "critico";
    const Color cor = a.tipo == TipoAviso::Info ? kLume : a.tipo == TipoAviso::Aviso ? kAmbar : kSinal;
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
