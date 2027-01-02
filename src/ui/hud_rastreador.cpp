// Rastreador de objetivo (alto esquerda): inteiro quando muda, depois uma linha discreta.

#include "hud_interno.h"

#include <algorithm>
#include <cmath>

namespace ui {

namespace {

// Do canto esquerdo da caixa ate' o texto, e a folga depois dele.
constexpr float kRecuoInteiro = 74.0f, kFolgaInteiro = 22.0f;
constexpr float kRecuoCompacto = 50.0f, kFolgaCompacto = 18.0f;
constexpr float kPassoInteiro = 26.0f, kPassoCompacto = 24.0f;

// Maiusculas com acento (o texto e' UTF-8: C3 A0..BE -> C3 80..9E).
std::string maiusculas(std::string s) {
    for (size_t i = 0; i < s.size(); ++i) {
        unsigned char c = s[i];
        if (c >= 'a' && c <= 'z') s[i] = (char)(c - 32);
        else if (c == 0xC3 && i + 1 < s.size() && (unsigned char)s[i + 1] >= 0xA0) s[++i] -= 0x20;
    }
    return s;
}

// No maximo duas linhas; texto comprido alarga a caixa em vez de ser cortado.
std::vector<std::string> em_linhas(const std::string& s, float tam, float largura, float teto) {
    std::vector<std::string> linhas = quebra(s, tam, largura);
    while (linhas.size() > 2 && largura < teto) linhas = quebra(s, tam, largura = std::min(teto, largura + 40));
    return linhas;
}

float mais_larga(const std::vector<std::string>& linhas, float tam) {
    float w = 0;
    for (const std::string& l : linhas) w = std::max(w, medir(l, tam));
    return w;
}

}  // namespace

void desenhar_rastreador(const Objetivo& o) {
    if (!o.ativo || g_hud.t_rastreador.t <= 0) return;
    const bool chefe = g_hud.chefe.has_value();
    const float maximo = largura_do_rastreador(vw(), chefe);
    const float teto = chefe ? maximo : vw() * 0.42f;
    const float u = g_hud.t_objetivo_inteiro.alfa();
    const auto entre = [u](float compacto, float inteiro) { return compacto + (inteiro - compacto) * u; };

    const std::string rotulo = maiusculas(o.titulo);
    const auto texto = em_linhas(o.texto, kTxCorpo, maximo - kRecuoInteiro - kFolgaInteiro, teto - kRecuoInteiro - kFolgaInteiro);
    const auto curto = em_linhas(o.contador.empty() ? o.texto : o.texto + "  ·  " + o.contador, kTxApoio,
                                 maximo - kRecuoCompacto - kFolgaCompacto, teto - kRecuoCompacto - kFolgaCompacto);

    // O contador fica ao lado do nome da missao; se os dois nao couberem, desce para o fim.
    const float lr = medir(rotulo, kTxRotulo, 2), le = o.contador.empty() ? 0.0f : medir(o.contador, kTxRotulo);
    const bool extra_embaixo = le > 0 && lr + 20 + le > maximo - kRecuoInteiro - kFolgaInteiro;
    const float primeira = lr + (le > 0 && !extra_embaixo ? 20 + le : 0);
    const float largo_inteiro = kRecuoInteiro + kFolgaInteiro +
                                std::max({primeira, mais_larga(texto, kTxCorpo), extra_embaixo ? le : 0.0f});
    const float alto_inteiro = 60 + (texto.size() - 1) * kPassoInteiro + (extra_embaixo ? kPassoCompacto : 0);
    const float largo_curto = kRecuoCompacto + kFolgaCompacto + mais_larga(curto, kTxApoio);
    const float alto_curto = 40 + (curto.size() - 1) * kPassoCompacto;

    Camada camada(g_hud.t_rastreador.alfa() * entre(0.85f, 1.0f), -entrada(g_hud.t_rastreador), 0);
    const float x0 = kMargemHud, y0 = kMargemHud, r = entre(20, 30);
    caixa(x0, y0, entre(largo_curto, largo_inteiro), entre(alto_curto, alto_inteiro), r, kTinta, entre(0.66f, 0.72f));

    Instr i;
    i.cor = kLume;
    i.nivel = o.v;
    i.fundo = false;
    // Arcos demais viram pontilhado: acima de 8 passos o anel enche.
    if (o.passos > 1 && o.passos <= 8) {
        i.partes = o.passos;
        i.acesas = o.feitos;
    } else if (o.passos > 8) {
        i.nivel = (float)o.feitos / o.passos;
    }
    instrumento(x0 + r, y0 + entre(alto_curto / 2, r), r,o.secundario ? "missao_secundaria" : "missao_principal", i);

    // Os dois textos nao se sobrepoem: um some antes de o outro aparecer.
    const float a_inteiro = std::clamp(2 * u - 1, 0.0f, 1.0f), a_curto = std::clamp(1 - 2 * u, 0.0f, 1.0f);
    if (a_inteiro > 0) {
        const float tx = x0 + kRecuoInteiro, y = y0 + 30;
        txt(rotulo, tx, y - 8, {kTxRotulo, kOsso2, 0, 2, a_inteiro, false});
        for (size_t k = 0; k < texto.size(); ++k) txt(texto[k], tx, y + 18 + k * kPassoInteiro, {kTxCorpo, kOsso, 0, 0, a_inteiro, false});
        if (le > 0) {
            num(o.contador, extra_embaixo ? tx : tx + lr + 20,
                extra_embaixo ? y + 16 + texto.size() * kPassoInteiro : y - 8, {kTxRotulo, kOsso, 0, 0, a_inteiro, false});
        }
    }
    if (a_curto > 0) {
        for (size_t k = 0; k < curto.size(); ++k) {
            txt(curto[k], x0 + kRecuoCompacto, y0 + 27 + k * kPassoCompacto, {kTxApoio, kOsso, 0, 0, a_curto});
        }
    }
}

}  // namespace ui
