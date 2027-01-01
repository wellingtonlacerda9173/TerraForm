#pragma once

// Kit de desenho da interface. Mesmos nomes e numeros de docs/design/maquetes/ui.js: tudo em px de
// referencia 1080, entre comecar() e terminar().

#include "ui_theme.h"

#include <functional>
#include <string>
#include <vector>

namespace ui {

void carregar();      // fontes e atlas de icones; chamar com a janela aberta
void descarregar();

void comecar(int largura_px, int altura_px, float escala);
void terminar();
float escala();
float vw();
float vh();
float limitar_largura(float maximo);   // centra uma area de `maximo`; devolve a faixa que sobra de cada lado
void opacidade(float a);   // multiplica tudo o que for desenhado depois

// ---- Formas ----
void ret(float x, float y, float w, float h, Color cor, float a = 1.0f);
void deg_h(float x, float y, float w, float h, Color cor, float a0, float a1);
void deg_v(float x, float y, float w, float h, Color cor, float a0, float a1);
void faixa(float y0, float y1, float fade, float a);
void capsula(float x, float y, float w, float h, float a = 0.72f);
void caixa(float x, float y, float w, float h, float raio, Color cor, float a, float borda = 0.0f);
void linha(float x0, float y0, float x1, float y1, float e, Color cor, float a = 1.0f);
void disco(float cx, float cy, float r, Color cor, float a = 1.0f);
void anel(float cx, float cy, float r0, float r1, float a0, float a1, Color cor, float a = 1.0f);  // 0 = 12h
// Anel com o alfa indo de a0 (raio de dentro) a a1 (de fora): vinheta do mostrador.
void anel_suave(float cx, float cy, float r0, float r1, float g0, float g1, Color cor, float a0, float a1);
// Cone de visao: `graus` = direcao (0 = 12h), alfa do centro ate' zero na borda.
void cone(float cx, float cy, float r, float graus, float abertura, Color cor, float a);
void tri(float x0, float y0, float x1, float y1, float x2, float y2, Color cor, float a = 1.0f);
void losango(float cx, float cy, float r, Color cor, float a = 1.0f, float borda = 0.0f);
void imagem_cobrindo(Texture2D textura);
void imagem(Texture2D textura, float x, float y, float w, float h, Color cor = kOsso);

// ---- Icones (assets/ui/icons.png) ----
void icone(const char* nome, float cx, float cy, float t, Color cor, float a = 1.0f);
void icone_sombra(const char* nome, float cx, float cy, float t, Color cor, float a = 1.0f);

// ---- Texto (y = linha de base) ----
struct Texto {
    float t = kTxApoio;
    Color cor = kOsso;
    float al = 0.0f;     // 0 esquerda, .5 centro, 1 direita
    float esp = 0.0f;
    float a = 1.0f;
    bool sombra = true;
};
float medir(const std::string& s, float t, float esp = 0.0f);
float txt(const std::string& s, float x, float y, const Texto& o = {});
float num(const std::string& s, float x, float y, const Texto& o = {});   // algarismos em celula fixa
std::vector<std::string> quebra(const std::string& s, float t, float largura);

// ---- A escala graduada ----
struct Marca {
    Color cor;
    float a;
};
using CorMarca = std::function<Marca(int)>;
CorMarca aceso(float fracao, int n, Color cor = kOsso, float a_on = 0.95f, float a_off = 0.26f);
Color nivel(float valor);

struct Aro {
    float a0 = 0.0f, a1 = 360.0f, e = 2.0f, c = 8.0f, cm = 13.0f;
    bool pula_topo = false;
};
void aro(float cx, float cy, float r, int n, int maior, const CorMarca& cor, const Aro& o = {});
void regua(float x, float y, float w, int n, int maior, const CorMarca& cor, float h = 8.0f, float hm = 14.0f,
           float e = 2.0f);

// ---- Componentes ----
// `s` e' um marcador de acao (action_text.h): tecla, icone do mouse ou botoes do controle, conforme o aparelho.
float tecla(const std::string& s, float cx, float cy, Color cor = kOsso, float t_botao = 34.0f);
float largura_tecla(const std::string& s, float t_botao = 34.0f);
// `segurando` de 0 a 1 enche o anel em volta da tecla: a acao pede para segurar.
float dica(float x, float y, const std::string& tec, const std::string& s, Color cor = kOsso2, float segurando = 0.0f);
struct Dica {
    const char* tecla;
    const char* texto;
    float segurando = 0.0f;
};
void rodape(const std::vector<Dica>& dicas);

struct ItemLista {
    std::string s;
    std::string d;             // descricao sob o item
    const char* ic = nullptr;
    bool off = false;
};
// `marca` e' a posicao (fracionaria durante o deslize de 90 ms) da marca de foco.
void lista(float x, float y, const std::vector<ItemLista>& itens, int sel, float marca, float passo = 60.0f);
void marca_foco(float x, float y);
void medidor(float cx, float cy, float r, int valor, const std::string& legenda, bool corpo);
void controle(float x, float y, float w, int n, int maior, float v, bool foco);
void marca(float x, float y, float t, float terraformacao);   // logotipo

}  // namespace ui
