// Elementos da campanha no centro: radio, anuncio, escolha e cena.

#include "hud_interno.h"

#include "audio.h"
#include "config_io.h"
#include "game_state.h"

#include <algorithm>
#include <cmath>

extern GameSettings g_settings;

namespace ui {

void campanha_radio(const Radio& fala) { g_hud.radio.espera.push_back(fala); }
std::string campanha_radio_no_ar() { return g_hud.radio.no_ar ? g_hud.radio.atual.fala : std::string{}; }
void campanha_calar() {
    g_hud.radio.espera.clear();
    g_hud.radio.no_ar = false;
    stop_voice_line();
}
void campanha_anuncio(const Anuncio& a) { g_hud.anuncios.push_back(a); }
void campanha_escolha(const Escolha* e) { g_hud.escolha = e ? std::optional<Escolha>(*e) : std::nullopt; }
void campanha_cinema(const Cinema* c) { g_hud.cinema = c ? std::optional<Cinema>(*c) : std::nullopt; }
void campanha_final(const TelaFinal* f) { g_hud.final = f ? std::optional<TelaFinal>(*f) : std::nullopt; }
bool campanha_escolhendo() { return g_hud.escolha.has_value(); }

namespace {

// Letras (UTF-8) ja' digitadas a 40 por segundo.
std::string digitado(const std::string& s, int letras) {
    size_t i = 0;
    for (; i < s.size(); ++i) {
        if ((s[i] & 0xC0) != 0x80 && letras-- <= 0) break;
    }
    return s.substr(0, i);
}

std::string maiusculas(std::string s) {
    for (size_t i = 0; i < s.size(); ++i) {
        unsigned char c = s[i];
        if (c >= 'a' && c <= 'z') s[i] = (char)(c - 32);
        else if (c == 0xC3 && i + 1 < s.size() && (unsigned char)s[i + 1] >= 0xA0) s[++i] -= 0x20;
    }
    return s;
}

}  // namespace

void desenhar_radio() {
    if (g_hud.t_radio.t <= 0) return;
    const Radio& r = g_hud.radio.atual;
    const int legendas = g_settings.subtitles;
    const float tam = legendas == 2 ? kTxCorpo + 8 : kTxCorpo + 2, passo = tam + 8;
    const float largura = vw() < 1600 ? std::max(480.0f, std::min(800.0f, vw() - 900)) : 800.0f;
    const std::vector<std::string> linhas = legendas ? quebra(r.fala, tam, largura) : std::vector<std::string>{};
    const float x = vw() / 2, y = vh() - 92 - (linhas.empty() ? 0 : (linhas.size() - 1) * passo);

    Camada camada(g_hud.t_radio.alfa());
    faixa(y - 30, vh(), 130, 0.62f);
    const std::string nome = maiusculas(r.nome);
    const float w = medir(nome, kTxRotulo, 2.5f), x0 = x - w / 2;
    static const float kOnda[] = {0.35f, 0.8f, 1.0f, 0.55f, 0.3f};
    for (int s = -1; s <= 1; s += 2) {
        for (int i = 0; i < 5; ++i) {
            const float h = 20 * kOnda[i], px = x + s * (w / 2 + 20 + i * 7);
            linha(px, y - 38 - h / 2, px, y - 38 + h / 2, 2.6f, r.cor, 1 - i * 0.14f);
        }
    }
    txt(nome, x0, y - 32, {kTxRotulo, r.cor, 0, 2.5f});
    // A linha e' centrada pelo texto inteiro, para nao andar enquanto e' digitada.
    int letras = (int)(g_hud.radio.tempo * 40);
    for (size_t i = 0; i < linhas.size(); ++i) {
        const std::string parte = digitado(linhas[i], letras);
        for (char c : linhas[i]) letras -= (c & 0xC0) != 0x80;
        txt(parte, x - medir(linhas[i], tam) / 2, y + 6 + i * passo, {tam});
    }
}

void desenhar_anuncio() {
    if (g_hud.t_anuncio.t <= 0) return;
    const Anuncio& a = g_hud.anuncio_visto;
    const float x = vw() / 2, y = 300;
    // A faixa entra primeiro; o texto 80 ms depois.
    opacidade(g_hud.t_anuncio.alfa());
    faixa(y - 92, y + (a.premio.empty() ? 108.0f : 156.0f), 130, 0.60f);
    const float depois = g_hud.t_anuncio.entrando ? std::clamp((g_hud.t_anuncio.t * 0.42f - 0.08f) / 0.34f, 0.0f, 1.0f)
                                                  : g_hud.t_anuncio.t;
    opacidade(1 - (1 - depois) * (1 - depois) * (1 - depois));
    txt(maiusculas(a.sobre), x, y - 62, {kTxRotulo, a.fim ? kLume : kOsso2, 0.5f, 6});
    txt(a.titulo, x, y + 8, {kTxTitulo, kOsso, 0.5f});
    regua(x - 240, y + 48, 480, 60, 10,
          [](int i) { return Marca{kOsso, 0.85f - std::abs(i - 30) / 30.0f * 0.7f}; }, 7, 13);
    txt(a.objetivo, x, y + 92, {kTxCorpo, kOsso2, 0.5f});
    float w = 0;
    for (const Premio& p : a.premio) w += 32 + medir(p.texto, kTxApoio) + 34;
    float c = x - (w - 34) / 2;
    for (const Premio& p : a.premio) {
        icone_sombra(p.icone.c_str(), c + 12, y + 132, 26, kOsso);
        c += 32;
        c += txt(p.texto, c, y + 139, {kTxApoio}) + 34;
    }
    opacidade(1.0f);
}

void desenhar_escolha() {
    if (!g_hud.escolha) return;
    const Escolha& e = *g_hud.escolha;
    const float x = vw() / 2, y = vh() - 244;
    faixa(y - 60, vh(), 170, 0.72f);
    txt(e.pergunta, x, y - 44, {kTxCorpo, kOsso, 0.5f});
    for (int i = 0; i < 2; ++i) {
        const float px = x + (i ? 270.0f : -270.0f);
        const bool s = e.sel == i;
        tecla(i ? "{opcao2}" : "{opcao1}", px, y + 20, s ? kLume : kOsso, 38);
        anel(px, y + 20, 29, 33, 0, 360, kOsso, 0.26f);
        if (s) anel(px, y + 20, 29, 33, 0, 360 * e.v, kLume, 1);
        txt(e.opcao[i], px, y + 86, {kTxItem, s ? kLume : kOsso, 0.5f});
        txt(e.detalhe[i], px, y + 118, {kTxApoio, kOsso2, 0.5f});
    }
    linha(x, y - 4, x, y + 110, 2, kOsso, 0.4f);
    txt("Segure para escolher", x, y + 170, {kTxApoio, kOsso2, 0.5f});
}

void desenhar_cinema() {
    const Cinema& c = *g_hud.cinema;
    const float h = std::max(60.0f, std::round((vh() - vw() / 2.39f) / 2));
    ret(-g_q.margem, 0, vw() + 2 * g_q.margem, h, BLACK);
    ret(-g_q.margem, vh() - h, vw() + 2 * g_q.margem, h, BLACK);
    if (!c.fala.empty() && g_settings.subtitles) {
        const auto linhas = quebra(c.fala, kTxCorpo + 4, 1000);
        for (size_t i = 0; i < linhas.size(); ++i) {
            txt(linhas[i], vw() / 2, vh() - h / 2 + 10 + (i - (linhas.size() - 1) / 2.0f) * 34, {kTxCorpo + 4, kOsso, 0.5f});
        }
    }
    if (c.pular >= 0) desenhar_pular(vw() - kMargemHud - 24, vh() - h / 2, c.pular);
}

void desenhar_pular(float x, float y, float segurado) {
    const std::string s = "Segure para pular", acao = "{cena}";
    tecla(acao, x - medir(s, kTxApoio) - 28 - largura_tecla(acao) / 2, y);
    txt(s, x - 16, y + 7, {kTxApoio, kOsso2, 1});
    anel(x + 8, y, 10, 13, 0, 360, kOsso, 0.3f);
    anel(x + 8, y, 10, 13, 0, 360 * segurado, kLume);
}

}  // namespace ui
