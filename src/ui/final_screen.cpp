// A tela final e os creditos: paginas curtas na coluna dos menus, com as capsulas descendo ao fundo.
// Bibliotecas, autores e licencas conforme assets/CREDITS.md e as licencas de raylib e Jolt.

#include "hud_interno.h"

#include <algorithm>

namespace ui {
namespace {

constexpr float kAbre = 1.5f, kSome = 0.9f, kColuna = 790.0f;

struct Linha { const char* texto; const char* apoio; };
struct Pagina { float de, ate; const char* rotulo; std::vector<Linha> linhas; };

const std::vector<Pagina>& paginas() {
    static const std::vector<Pagina> lista{
        {9.5f, 15.0f, "Um jogo de", {{"Wellington Lacerda", ""}}},
        {15.5f, 22.5f, "Feito com", {{"raylib 5.5", "Ramon Santamaria e colaboradores  ·  licença zlib/libpng"},
                                     {"Jolt Physics 5.7.0", "Jorrit Rouwe  ·  licença MIT"}}},
        {23.0f, 31.5f, "Texturas e modelos em domínio público (CC0)",
         {{"Poly Haven", "Amal Kumar, Dario Barresi, Dimitrios Savva, Greg Zaal, Jenelle van Heerden, Rico Cilliers, Rob Tuytel"},
          {"ambientCG", "Lennart Demes"}}},
        {32.0f, 44.0f, "Música e sons em domínio público (CC0)",
         {{"Musopen", "Borodin, Schubert, Grieg, Beethoven, Mozart, Mendelssohn, Brahms e outros"},
          {"Kimiko Ishizaka", "Variações Goldberg, de Bach"},
          {"OpenGameArt",
           "AntumDeluge, bart, Bashar3A, BMacZero, bonebrah, Cough-E, Darsycho, IgnasD, Joth, jwiese, Kenney, Kresiek The Furry, "
           "pauliuw, qubodup, RandomMind, rubberduck, StarNinjas, theMinesAreShakin, themightyglider, TinyWorlds, Tsorthan Grove, "
           "WuxiaScrub, Ylmir, yorgen"}}},
    };
    return lista;
}

float presenca(float t, float de, float ate) { return smoothstep01(de, de + kSome, t) * (1.0f - smoothstep01(ate - kSome, ate, t)); }

// A marca abre e fecha os creditos; no fim, com o aro inteiro aceso.
void pagina_da_marca(float t, float de, float ate, const char* titulo, const char* apoio) {
    const float a = presenca(t, de, ate), y = vh() * 0.44f;
    if (a <= 0.0f) return;
    opacidade(a);
    marca(kMargemMenu, y, kTxMarca, 100.0f * smoothstep01(de, de + 3.0f, t));
    txt(titulo, kMargemMenu, y + 74, {kTxTela});
    txt(apoio, kMargemMenu, y + 120, {kTxCorpo, kOsso2});
}

void pagina_de_creditos(const Pagina& p, float t) {
    const float a = presenca(t, p.de, p.ate);
    if (a <= 0.0f) return;
    opacidade(a);
    float y = vh() * 0.36f;
    txt(p.rotulo, kMargemMenu, y, {kTxCorpo, kLume});
    y += 72;
    for (const Linha& linha : p.linhas) {
        txt(linha.texto, kMargemMenu, y, {kTxTitulo});
        y += 42;
        for (const std::string& s : quebra(linha.apoio, kTxCorpo, kColuna)) {
            txt(s, kMargemMenu, y, {kTxCorpo, kOsso2});
            y += 34;
        }
        y += 62;
    }
}

}  // namespace

void desenhar_final() {
    const TelaFinal& f = *g_hud.final;
    const float abre = smoothstep01(0.0f, kAbre, f.t);
    deg_h(-g_q.margem, 0, g_q.margem + kMargemMenu + kColuna + 380, vh(), kTinta, 0.86f * abre, 0.0f);
    pagina_da_marca(f.t, 0.8f, 9.0f, "Marte tem chuva.", "Trezentas e doze pessoas vão acordar com o barulho dela.");
    for (const Pagina& p : paginas()) pagina_de_creditos(p, f.t);
    pagina_da_marca(f.t, 44.5f, kSegundosDoFinal, "Obrigado por jogar.", "O planeta é seu. Siga de onde parou.");
    opacidade(0.9f * abre);
    regua(kMargemMenu, vh() - 92, 420, 44, 11, aceso(f.t / kSegundosDoFinal, 44));
    desenhar_pular(vw() - kMargemHud - 24, vh() - 98, f.pular);
    opacidade(1.0f);
}

}  // namespace ui
