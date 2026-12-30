// Ondas e chefe (alto centro).

#include "hud_interno.h"

namespace ui {

void campanha_ondas(const Ondas* o) { g_hud.ondas = o ? std::optional<Ondas>(*o) : std::nullopt; }
void campanha_medidor(const Medidor* m) { g_hud.medidor = m ? std::optional<Medidor>(*m) : std::nullopt; }
void campanha_chefe(const Chefe* c) { g_hud.chefe = c ? std::optional<Chefe>(*c) : std::nullopt; }

void desenhar_ondas() {
    if (!g_hud.ondas) return;
    const Ondas& o = *g_hud.ondas;
    Placa p;
    p.rotulo = "ONDA " + std::to_string(o.n) + " DE " + std::to_string(o.de);
    p.texto = std::to_string(o.restantes) + (o.restantes == 1 ? " restante" : " restantes");
    p.centro = true;
    p.instr.cor = kSinal;
    p.instr.nivel = o.v;
    placa(vw() / 2, kMargemHud + 30, "inimigo", p);
}

void desenhar_medidor() {
    if (!g_hud.medidor || g_hud.ondas || g_hud.chefe) return;
    const Medidor& m = *g_hud.medidor;
    Placa p;
    p.rotulo = m.rotulo;
    p.texto = m.texto;
    p.centro = true;
    p.instr.cor = m.alarme ? kSinal : kOsso;
    p.instr.nivel = m.v;
    placa(vw() / 2, kMargemHud + 30, m.icone.c_str(), p);
}

void desenhar_chefe() {
    if (!g_hud.chefe) return;
    const Chefe& c = *g_hud.chefe;
    const float largura = 800, x = vw() / 2 - largura / 2 + 30, y = kMargemHud + 30;
    const float w = largura - 60 - 14 - 26, tx = x + 44;
    constexpr int n = 90;
    Instr i;
    i.cor = kSinal;
    i.nivel = 1;
    i.larg = largura - 60;
    instrumento(x, y, 30, "chefe", i);
    std::string nome = c.nome;
    for (size_t k = 0; k < nome.size(); ++k) {
        unsigned char l = nome[k];
        if (l >= 'a' && l <= 'z') nome[k] = (char)(l - 32);
        else if (l == 0xC3 && k + 1 < nome.size() && (unsigned char)nome[k + 1] >= 0xA0) nome[++k] -= 0x20;
    }
    txt(nome, tx, y - 8, {kTxRotulo, kOsso, 0, 2, 1, false});
    txt("Fase " + std::to_string(c.fase) + " de 3", tx + w, y - 8, {kTxRotulo, kOsso2, 1, 0, 1, false});
    regua(tx, y + 20, w, n, 30, [&](int k) { return (float)k / n < c.vida ? Marca{kSinal, 1.0f} : Marca{kOsso, 0.28f}; },
          10, 17, 3);
}

}  // namespace ui
