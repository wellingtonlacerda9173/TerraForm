// Rastreador de objetivo (alto esquerda).

#include "hud_interno.h"

#include "objectives.h"

namespace ui {

// Ate' a campanha existir, os objetivos antigos aparecem como secundarios e, depois deles, jogo livre.
Objetivo objetivo_atual() {
    Objetivo o;
    const int i = objectives_current_index();
    if (i >= kObjectiveCount) return o;
    const ObjectiveDef& def = objective_def(i);
    o.ativo = true;
    o.secundario = true;
    o.titulo = def.title;
    o.texto = def.hint;
    const std::string progresso = objective_progress_string(i);
    o.contador = progresso;
    const size_t barra = progresso.find('/');
    if (barra != std::string::npos) {
        o.feitos = std::stoi(progresso);
        o.passos = std::stoi(progresso.substr(barra + 1));
        o.contador = std::to_string(o.feitos) + " de " + std::to_string(o.passos);
    }
    return o;
}

void desenhar_rastreador(const Objetivo& o) {
    if (!o.ativo || g_hud.t_rastreador.t <= 0) return;
    // Maiusculas com acento (o texto e' UTF-8: C3 A0..BE -> C3 80..9E).
    std::string titulo = o.titulo;
    for (size_t i = 0; i < titulo.size(); ++i) {
        unsigned char c = titulo[i];
        if (c >= 'a' && c <= 'z') titulo[i] = (char)(c - 32);
        else if (c == 0xC3 && i + 1 < titulo.size() && (unsigned char)titulo[i + 1] >= 0xA0) titulo[++i] -= 0x20;
    }
    Camada camada(g_hud.t_rastreador.alfa(), -entrada(g_hud.t_rastreador), 0);
    Placa p;
    p.rotulo = titulo;
    p.texto = o.texto;
    p.extra = o.contador;
    p.instr.cor = kLume;
    p.instr.nivel = o.v;
    // Arcos demais viram pontilhado: acima de 8 passos o anel enche.
    if (o.passos > 1 && o.passos <= 8) {
        p.instr.partes = o.passos;
        p.instr.acesas = o.feitos;
    } else if (o.passos > 8) {
        p.instr.nivel = (float)o.feitos / o.passos;
    }
    placa(kMargemHud + 30, kMargemHud + 30, o.secundario ? "missao_secundaria" : "missao_principal", p);
}

}  // namespace ui
