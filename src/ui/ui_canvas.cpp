#include "ui_canvas.h"

#include "action_text.h"
#include "user_paths.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <unordered_map>

namespace ui {
namespace {

struct Fonte {
    Font base[2]{};               // 64 e 128 px
    float tamanho = 1.0f;         // tamanho do raylib (ascender - descender) por em
    float subida = 0.8f;          // linha de base abaixo do topo, em em
    bool propria = false;
};

Fonte g_fonte;
Texture2D g_atlas{};
std::unordered_map<std::string, Vector2> g_icones;
Shader g_formas{};
float g_s = 1.0f, g_vw = 1920.0f, g_vh = 1080.0f, g_alfa = 1.0f, g_margem = 0.0f;

constexpr float kGrau = PI / 180.0f;

Color tinta(Color c, float a) {
    c.a = (unsigned char)std::clamp(a * g_alfa * c.a + 0.5f, 0.0f, 255.0f);
    return c;
}

void vertice(Vector2 p, Color c) {
    rlColor4ub(c.r, c.g, c.b, c.a);
    rlVertex2f(p.x, p.y);
}

void triangulo(Vector2 a, Color ca, Vector2 b, Color cb, Vector2 c, Color cc) {
    rlCheckRenderBatchLimit(3);
    vertice(a, ca);
    vertice(b, cb);
    vertice(c, cc);
}

void quad(Vector2 a, Color ca, Vector2 b, Color cb, Vector2 c, Color cc, Vector2 d, Color cd) {
    triangulo(a, ca, b, cb, c, cc);
    triangulo(a, ca, c, cc, d, cd);
}

// Sem MSAA (mudaria a imagem 3D): a borda suave e' uma franja de 1 px real que vai a alfa zero.
std::vector<Vector2> deslocado(const std::vector<Vector2>& p, float d) {
    const int n = (int)p.size();
    float area = 0.0f;
    for (int i = 0; i < n; ++i) area += p[i].x * p[(i + 1) % n].y - p[(i + 1) % n].x * p[i].y;
    const float sentido = area >= 0.0f ? 1.0f : -1.0f;
    auto normal = [&](int i) {
        const Vector2 a = p[i], b = p[(i + 1) % n];
        const float dx = b.x - a.x, dy = b.y - a.y, l = std::max(1e-5f, std::sqrt(dx * dx + dy * dy));
        return Vector2{sentido * dy / l, -sentido * dx / l};
    };
    std::vector<Vector2> out(n);
    for (int i = 0; i < n; ++i) {
        const Vector2 a = normal((i + n - 1) % n), b = normal(i);
        const float k = d / std::max(0.35f, 1.0f + a.x * b.x + a.y * b.y);
        out[i] = {p[i].x + (a.x + b.x) * k, p[i].y + (a.y + b.y) * k};
    }
    return out;
}

void faixa_de_pontos(const std::vector<Vector2>& a, Color ca, const std::vector<Vector2>& b, Color cb) {
    const int n = (int)a.size();
    for (int i = 0; i < n; ++i) {
        const int j = (i + 1) % n;
        quad(a[i], ca, a[j], ca, b[j], cb, b[i], cb);
    }
}

void convexo(const std::vector<Vector2>& p, Color cor) {
    const float meio = 0.5f / g_s;
    const std::vector<Vector2> dentro = deslocado(p, -meio), fora = deslocado(p, meio);
    Color nada = cor;
    nada.a = 0;
    rlBegin(RL_TRIANGLES);
    for (size_t i = 1; i + 1 < dentro.size(); ++i) triangulo(dentro[0], cor, dentro[i], cor, dentro[i + 1], cor);
    faixa_de_pontos(dentro, cor, fora, nada);
    rlEnd();
}

// ---- Formas num quadrilatero so' ----
// Disco, anel, capsula, caixa e linha sao um quad; a borda suave (1 px real) sai do sombreador. O mesmo
// sombreador desenha texto e icones, entao alternar entre eles nao descarrega o lote. Por vertice:
// texcoord = posicao relativa ao centro; normal (x, y, -1) e z da posicao = medidas da forma. Geometria
// comum chega com normal (0, 0, 1) e passa direto.
const char* const kVertice = R"(#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexColor;
uniform mat4 mvp;
out vec2 uv;
out vec4 cor;
out vec3 medidas;
out float forma;
void main() {
    forma = vertexNormal.z < 0.0 ? 1.0 : 0.0;
    medidas = forma > 0.5 ? vec3(vertexNormal.xy / -vertexNormal.z, vertexPosition.z) : vec3(0.0);
    uv = vertexTexCoord;
    cor = vertexColor;
    gl_Position = mvp * vec4(vertexPosition.xy, 0.0, 1.0);
}
)";

// medidas.z >= 0: caixa (meia largura, meia altura, raio do canto). < 0: anel (r0, r1, -arco em radianos).
const char* const kFragmento = R"(#version 330
in vec2 uv;
in vec4 cor;
in vec3 medidas;
in float forma;
uniform sampler2D texture0;
uniform vec4 colDiffuse;
out vec4 saida;
void main() {
    vec4 amostra = texture(texture0, uv);
    float px = length(dFdx(uv));
    if (forma < 0.5) {
        saida = amostra * colDiffuse * cor;
        return;
    }
    float cobre;
    if (medidas.z >= 0.0) {
        vec2 q = abs(uv) - medidas.xy + medidas.z;
        float d = medidas.z > 0.0 ? length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - medidas.z : max(q.x, q.y);
        cobre = clamp(0.5 - d / px, 0.0, 1.0);
    } else {
        float d = length(uv);
        cobre = clamp((d - medidas.x) / px + 0.5, 0.0, 1.0) * clamp((medidas.y - d) / px + 0.5, 0.0, 1.0);
        float angulo = atan(uv.x, -uv.y);
        if (angulo < 0.0) angulo += 6.2831853;
        if (-medidas.z < 6.283 && angulo > -medidas.z) cobre = 0.0;
    }
    saida = vec4(cor.rgb, cor.a * cobre);
}
)";

// Quad de meia largura (ex, ey) no eixo (ux, uy). `gira` = angulo (0 = 12h) que vira o zero do anel.
void forma(float cx, float cy, float ex, float ey, float ux, float uy, float m0, float m1, float m2, Color cor,
           float gira = 0.0f) {
    const float co = std::cos(gira), se = std::sin(gira);
    rlBegin(RL_QUADS);
    rlCheckRenderBatchLimit(4);
    rlColor4ub(cor.r, cor.g, cor.b, cor.a);
    rlNormal3f(m0 / g_s, m1 / g_s, -1.0f);   // a matriz multiplica a normal pela escala
    for (const auto& k : {Vector2{-1, -1}, Vector2{-1, 1}, Vector2{1, 1}, Vector2{1, -1}}) {
        const float x = k.x * ex, y = k.y * ey;
        rlTexCoord2f(x * co + y * se, y * co - x * se);
        rlVertex3f(cx + x * ux - y * uy, cy + x * uy + y * ux, m2);
    }
    rlNormal3f(0.0f, 0.0f, 1.0f);
    rlEnd();
}

void forma_caixa(float cx, float cy, float w, float h, float raio, Color cor, float ux = 1.0f, float uy = 0.0f) {
    const float px = 1.0f / g_s;
    forma(cx, cy, w * 0.5f + px, h * 0.5f + px, ux, uy, w * 0.5f, h * 0.5f,
          std::max(0.0f, std::min({raio, w * 0.5f, h * 0.5f})), cor);
}

int segmentos(float raio, float graus) {
    return std::max(6, (int)std::ceil(std::sqrt(raio * g_s) * 6.0f * graus / 360.0f) + 4);
}

std::vector<Vector2> retangulo_redondo(float x, float y, float w, float h, float r) {
    r = std::max(0.01f, std::min({r, w * 0.5f, h * 0.5f}));
    const int n = segmentos(r, 90.0f);
    const Vector2 centros[4] = {{x + w - r, y + r}, {x + w - r, y + h - r}, {x + r, y + h - r}, {x + r, y + r}};
    std::vector<Vector2> p;
    for (int q = 0; q < 4; ++q) {
        for (int i = 0; i <= n; ++i) {
            const float a = (q * 90.0f - 90.0f + 90.0f * i / n) * kGrau;
            p.push_back({centros[q].x + std::cos(a) * r, centros[q].y + std::sin(a) * r});
        }
    }
    return p;
}

void degrade(float x, float y, float w, float h, Color cor, float a0, float a1, bool vertical) {
    constexpr int n = 12;
    rlBegin(RL_TRIANGLES);
    for (int i = 0; i < n; ++i) {
        const float t0 = (float)i / n, t1 = (float)(i + 1) / n;
        auto alfa = [&](float t) { return tinta(cor, a0 + (a1 - a0) * t * t * (3.0f - 2.0f * t)); };
        const Color c0 = alfa(t0), c1 = alfa(t1);
        if (vertical) {
            quad({x, y + h * t0}, c0, {x + w, y + h * t0}, c0, {x + w, y + h * t1}, c1, {x, y + h * t1}, c1);
        } else {
            quad({x + w * t0, y}, c0, {x + w * t1, y}, c1, {x + w * t1, y + h}, c1, {x + w * t0, y + h}, c0);
        }
    }
    rlEnd();
}

float piso(float t) { return std::max(t, kPisoTextoPx / g_s); }

const Font& fonte_para(float t) { return g_fonte.base[t * g_fonte.tamanho * g_s > 80.0f ? 1 : 0]; }

struct Pedaco {
    std::string s;
    float dx, dy, t;
    int botao = 0;      // desenho de um botao do controle no meio da frase
};
constexpr float kPassoBotao = 1.5f, kTamanhoBotao = 1.34f, kMeioBotao = 0.34f;     // em relacao ao texto

float largura(const std::string& s, float t, float esp) {
    return MeasureTextEx(fonte_para(t), s.c_str(), t * g_fonte.tamanho, esp).x;
}

// '₂' nao existe na Bahnschrift: vira um "2" a 66%, 0,12 em abaixo da linha. Botao vira o desenho dele.
std::vector<Pedaco> pedacos(const std::string& s, float t, float esp, float& total) {
    static const std::string kSub = "\xE2\x82\x82";
    const auto especial = [&](size_t i) { return s.compare(i, kSub.size(), kSub) == 0 || botao_da_letra(s, i) != 0; };
    std::vector<Pedaco> out;
    float x = 0.0f;
    size_t de = 0;
    while (de < s.size()) {
        if (const int codigo = botao_da_letra(s, de)) {
            out.push_back({"", x, 0.0f, t, codigo});
            de += kLetraBotao;
            x += t * kPassoBotao + esp;
            continue;
        }
        size_t ate = de;
        while (ate < s.size() && !especial(ate)) ++ate;
        if (ate == de) {
            out.push_back({"2", x, t * 0.12f, t * 0.66f});
            de += kSub.size();
        } else {
            out.push_back({s.substr(de, ate - de), x, 0.0f, t});
            de = ate;
        }
        x += largura(out.back().s, out.back().t, esp) + esp;
    }
    total = out.empty() ? 0.0f : x - esp;
    return out;
}

void glifos(const std::vector<Pedaco>& l, float x, float y, float esp, Color cor) {
    for (const Pedaco& p : l) {
        if (p.botao) continue;
        const Vector2 pos{x + p.dx, y + p.dy - p.t * g_fonte.subida};
        DrawTextEx(fonte_para(p.t), p.s.c_str(), pos, p.t * g_fonte.tamanho, esp, cor);
    }
}

void pinta(const std::vector<Pedaco>& l, float x, float y, const Texto& o) {
    if (o.sombra) {
        static constexpr float kSombra[5][3] = {
            {-1.6f, -1.6f, 0.42f}, {1.6f, -1.6f, 0.42f}, {-1.6f, 1.6f, 0.42f}, {1.6f, 1.6f, 0.42f}, {0.0f, 2.0f, 0.55f}};
        for (const auto& s : kSombra) glifos(l, x + s[0], y + s[1], o.esp, tinta(kTinta, s[2] * o.a));
    }
    glifos(l, x, y, o.esp, tinta(o.cor, o.a));
    for (const Pedaco& p : l)
        if (p.botao) botao(p.botao, x + p.dx + p.t * kPassoBotao * 0.5f, y - p.t * kMeioBotao, p.t * kTamanhoBotao, kOsso, o.a);
}

bool carregar_fonte(const char* arquivo, float tamanho, float subida) {
    if (!FileExists(arquivo)) return false;
    std::vector<int> letras;
    for (int c = 32; c < 127; ++c) letras.push_back(c);
    for (int c = 160; c < 256; ++c) letras.push_back(c);
    for (int c : {0x2013, 0x2014, 0x2026, 0x2082}) letras.push_back(c);
    for (int i = 0; i < 2; ++i) {
        Font f = LoadFontEx(arquivo, i ? 128 : 64, letras.data(), (int)letras.size());
        if (f.texture.id == 0 || f.texture.id == GetFontDefault().texture.id) return false;
        GenTextureMipmaps(&f.texture);
        SetTextureFilter(f.texture, TEXTURE_FILTER_TRILINEAR);
        g_fonte.base[i] = f;
    }
    g_fonte.tamanho = tamanho;
    g_fonte.subida = subida;
    g_fonte.propria = true;
    return true;
}

void carregar_icones() {
    const std::string pasta = exe_dir() + "assets/ui/";
    g_atlas = LoadTexture((pasta + "icons.png").c_str());
    GenTextureMipmaps(&g_atlas);
    SetTextureFilter(g_atlas, TEXTURE_FILTER_TRILINEAR);

    std::ifstream f(pasta + "icons.json");
    const std::string json((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    size_t p = json.find("\"icones\"");
    while (p != std::string::npos) {
        const size_t abre = json.find('[', p + 1);
        if (abre == std::string::npos) break;
        const size_t fim = json.rfind('"', abre), ini = json.rfind('"', fim - 1);
        char* resto = nullptr;
        const float coluna = std::strtof(json.c_str() + abre + 1, &resto);
        const float linha_ = std::strtof(resto + 1, nullptr);
        g_icones[json.substr(ini + 1, fim - ini - 1)] = {coluna, linha_};
        p = abre;
    }
}

}  // namespace

void carregar() {
    if (g_atlas.id) return;
    if (!carregar_fonte("C:/Windows/Fonts/bahnschrift.ttf", 1.0f, 0.794f) &&
        !carregar_fonte("C:/Windows/Fonts/segoeui.ttf", 1.330f, 1.079f)) {
        g_fonte = {};
        g_fonte.base[0] = g_fonte.base[1] = GetFontDefault();
    }
    carregar_icones();
    g_formas = LoadShaderFromMemory(kVertice, kFragmento);
}

void descarregar() {
    if (g_fonte.propria) {
        UnloadFont(g_fonte.base[0]);
        UnloadFont(g_fonte.base[1]);
    }
    if (g_atlas.id) UnloadTexture(g_atlas);
    if (g_formas.id) UnloadShader(g_formas);
    g_fonte = {};
    g_atlas = {};
    g_formas = {};
    g_icones.clear();
}

void comecar(int largura_px, int altura_px, float esc) {
    g_s = std::max(0.1f, altura_px / 1080.0f * esc);
    g_vw = largura_px / g_s;
    g_vh = altura_px / g_s;
    g_alfa = 1.0f;
    g_margem = 0.0f;
    rlDrawRenderBatchActive();
    rlDisableBackfaceCulling();
    rlDisableDepthTest();
    // Projecao propria: nao depender de a HUD ter trocado para 2D antes.
    rlMatrixMode(RL_PROJECTION);
    rlLoadIdentity();
    rlOrtho(0, largura_px, altura_px, 0, 0.0, 1.0);
    rlMatrixMode(RL_MODELVIEW);
    rlLoadIdentity();
    rlPushMatrix();
    rlScalef(g_s, g_s, 1.0f);
    BeginShaderMode(g_formas);
    rlNormal3f(0.0f, 0.0f, 1.0f);   // sobra do 3D nao pode passar por forma
}

void terminar() {
    EndShaderMode();
    rlPopMatrix();
    rlDrawRenderBatchActive();
    rlEnableBackfaceCulling();
}

float limitar_largura(float maximo) {
    if (g_vw <= maximo) return 0.0f;
    g_margem = (g_vw - maximo) * 0.5f;
    g_vw = maximo;
    rlTranslatef(g_margem, 0.0f, 0.0f);
    return g_margem;
}

float escala() { return g_s; }
float vw() { return g_vw; }
float vh() { return g_vh; }
void opacidade(float a) { g_alfa = std::clamp(a, 0.0f, 1.0f); }

void ret(float x, float y, float w, float h, Color cor, float a) {
    DrawRectangleRec({x, y, w, h}, tinta(cor, a));
}

void deg_h(float x, float y, float w, float h, Color cor, float a0, float a1) { degrade(x, y, w, h, cor, a0, a1, false); }
void deg_v(float x, float y, float w, float h, Color cor, float a0, float a1) { degrade(x, y, w, h, cor, a0, a1, true); }

void faixa(float y0, float y1, float fade, float a) {
    // De borda a borda mesmo com a HUD limitada ao centro.
    const float x = -g_margem, w = g_vw + 2 * g_margem;
    deg_v(x, y0 - fade, w, fade, kTinta, 0, a);
    ret(x, y0, w, std::min(y1, g_vh) - y0, kTinta, a);
    if (y1 < g_vh) deg_v(x, y1, w, fade, kTinta, a, 0);
}

void capsula(float x, float y, float w, float h, float a) { caixa(x, y, w, h, h * 0.5f, kTinta, a); }

void caixa(float x, float y, float w, float h, float raio, Color cor, float a, float borda) {
    if (borda <= 0.0f) {
        forma_caixa(x + w * 0.5f, y + h * 0.5f, w, h, raio, tinta(cor, a));
        return;
    }
    const std::vector<Vector2> meio = retangulo_redondo(x, y, w, h, raio);
    const float px = 0.5f / g_s;
    const Color c = tinta(cor, a);
    Color nada = c;
    nada.a = 0;
    const auto fora0 = deslocado(meio, borda * 0.5f + px), fora1 = deslocado(meio, borda * 0.5f - px);
    const auto dentro1 = deslocado(meio, -borda * 0.5f + px), dentro0 = deslocado(meio, -borda * 0.5f - px);
    rlBegin(RL_TRIANGLES);
    faixa_de_pontos(fora0, nada, fora1, c);
    faixa_de_pontos(fora1, c, dentro1, c);
    faixa_de_pontos(dentro1, c, dentro0, nada);
    rlEnd();
}

void linha(float x0, float y0, float x1, float y1, float e, Color cor, float a) {
    const float dx = x1 - x0, dy = y1 - y0, l = std::sqrt(dx * dx + dy * dy);
    if (l <= 0.0f) return;
    forma_caixa((x0 + x1) * 0.5f, (y0 + y1) * 0.5f, l, std::max(e, 1.0f / g_s), 0.0f, tinta(cor, a), dx / l, dy / l);
}

void disco(float cx, float cy, float r, Color cor, float a) { forma_caixa(cx, cy, 2 * r, 2 * r, r, tinta(cor, a)); }

void anel(float cx, float cy, float r0, float r1, float a0, float a1, Color cor, float a) {
    if (a1 <= a0) return;
    const float e = r1 + 1.0f / g_s;
    forma(cx, cy, e, e, 1.0f, 0.0f, r0, r1, -std::min(360.0f, a1 - a0) * kGrau, tinta(cor, a),
          a1 - a0 >= 360.0f ? 0.0f : a0 * kGrau);
}

void anel_suave(float cx, float cy, float r0, float r1, float g0, float g1, Color cor, float a0, float a1) {
    const int n = segmentos(r1, g1 - g0);
    const Color c0 = tinta(cor, a0), c1 = tinta(cor, a1);
    auto ponto = [&](float r, int i) {
        const float ang = (g0 + (g1 - g0) * i / n - 90.0f) * kGrau;
        return Vector2{cx + std::cos(ang) * r, cy + std::sin(ang) * r};
    };
    rlBegin(RL_TRIANGLES);
    for (int i = 0; i < n; ++i) quad(ponto(r0, i), c0, ponto(r0, i + 1), c0, ponto(r1, i + 1), c1, ponto(r1, i), c1);
    rlEnd();
}

void cone(float cx, float cy, float r, float graus, float abertura, Color cor, float a) {
    anel_suave(cx, cy, 0, r, graus - abertura * 0.5f, graus + abertura * 0.5f, cor, a, 0.0f);
}

void tri(float x0, float y0, float x1, float y1, float x2, float y2, Color cor, float a) {
    convexo({{x0, y0}, {x1, y1}, {x2, y2}}, tinta(cor, a));
}

void losango(float cx, float cy, float r, Color cor, float a, float borda) {
    const std::vector<Vector2> p = {{cx, cy - r}, {cx + r, cy}, {cx, cy + r}, {cx - r, cy}};
    if (borda <= 0.0f) {
        convexo(p, tinta(cor, a));
        return;
    }
    for (int i = 0; i < 4; ++i) linha(p[i].x, p[i].y, p[(i + 1) % 4].x, p[(i + 1) % 4].y, borda, cor, a);
}

void imagem_cobrindo(Texture2D t) {
    if (!t.id) {
        ret(0, 0, g_vw, g_vh, kTinta);
        return;
    }
    const float k = std::max(g_vw / t.width, g_vh / t.height);
    imagem(t, (g_vw - t.width * k) * 0.5f, (g_vh - t.height * k) * 0.5f, t.width * k, t.height * k, WHITE);
}

void imagem(Texture2D t, float x, float y, float w, float h, Color cor) {
    if (t.id) DrawTexturePro(t, {0, 0, (float)t.width, (float)t.height}, {x, y, w, h}, {0, 0}, 0, tinta(cor, 1.0f));
}

void icone(const char* nome, float cx, float cy, float t, Color cor, float a) {
    const auto it = g_icones.find(nome);
    if (it == g_icones.end()) return;
    const float lado = std::max(1.0f, std::round(t * g_s)) / g_s;
    const float x = std::round((cx - t * 0.5f) * g_s) / g_s, y = std::round((cy - t * 0.5f) * g_s) / g_s;
    DrawTexturePro(g_atlas, {it->second.x * 64.0f, it->second.y * 64.0f, 64.0f, 64.0f}, {x, y, lado, lado}, {0, 0}, 0,
                   tinta(cor, a));
}

void icone_sombra(const char* nome, float cx, float cy, float t, Color cor, float a) {
    icone(nome, cx, cy + 1.5f, t, kTinta, 0.7f * a);
    icone(nome, cx, cy, t, cor, a);
}

float medir(const std::string& s, float t, float esp) {
    float total = 0.0f;
    pedacos(traduzir(s), piso(t), esp, total);
    return total;
}

float txt(const std::string& s, float x, float y, const Texto& o) {
    float w = 0.0f;
    const std::vector<Pedaco> l = pedacos(traduzir(s), piso(o.t), o.esp, w);
    pinta(l, x - w * o.al, y, o);
    return w;
}

float num(const std::string& s, float x, float y, const Texto& o) {
    const float t = piso(o.t);
    std::vector<Pedaco> l;
    float w = 0.0f;
    for (size_t i = 0; i < s.size();) {
        size_t n = 1;
        while (i + n < s.size() && (s[i + n] & 0xC0) == 0x80) ++n;
        const std::string c = s.substr(i, n);
        const float r = largura(c, t, 0.0f);
        const float celula = (n == 1 && c[0] >= '0' && c[0] <= '9') ? t * 0.57f : r;
        l.push_back({c, w + (celula - r) * 0.5f, 0.0f, t});
        w += celula;
        i += n;
    }
    Texto sem_esp = o;
    sem_esp.esp = 0.0f;
    pinta(l, x - w * o.al, y, sem_esp);
    return w;
}

std::vector<std::string> quebra(const std::string& texto, float t, float larg) {
    const std::string s = traduzir(texto);
    std::vector<std::string> linhas;
    std::string atual;
    size_t de = 0;
    while (de < s.size()) {
        size_t ate = s.find(' ', de);
        if (ate == std::string::npos) ate = s.size();
        const std::string palavra = s.substr(de, ate - de);
        const std::string junta = atual.empty() ? palavra : atual + " " + palavra;
        if (medir(junta, t) > larg && !atual.empty()) {
            linhas.push_back(atual);
            atual = palavra;
        } else {
            atual = junta;
        }
        de = ate + 1;
    }
    linhas.push_back(atual);
    return linhas;
}

CorMarca aceso(float fracao, int n, Color cor, float a_on, float a_off) {
    return [=](int i) { return (float)i / n < fracao ? Marca{cor, a_on} : Marca{kOsso, a_off}; };
}

Color nivel(float v) { return v <= 10.0f ? kSinal : v <= 25.0f ? kAmbar : kOsso; }

void aro(float cx, float cy, float r, int n, int maior, const CorMarca& cor, const Aro& o) {
    const bool fechado = o.a1 - o.a0 >= 360.0f;
    for (int i = 0; i < n; ++i) {
        if (o.pula_topo && i == 0) continue;
        const float an = (o.a0 + (o.a1 - o.a0) * i / (fechado ? n : n - 1) - 90.0f) * kGrau;
        const bool grande = i % maior == 0;
        const Marca m = cor(i);
        const float l = grande ? o.cm : o.c, co = std::cos(an), se = std::sin(an);
        linha(cx + co * (r - l * 0.5f), cy + se * (r - l * 0.5f), cx + co * (r + l * 0.5f), cy + se * (r + l * 0.5f),
              o.e * (grande ? 1.3f : 1.0f), m.cor, m.a);
    }
}

void regua(float x, float y, float w, int n, int maior, const CorMarca& cor, float h, float hm, float e) {
    for (int i = 0; i <= n; ++i) {
        const bool grande = i % maior == 0;
        const Marca m = cor(i);
        const float px = x + w * i / n;
        linha(px, y, px, y - (grande ? hm : h), grande ? e * 1.2f : e, m.cor, m.a);
    }
}

constexpr float kEntreBotoes = 6.0f;

float largura_tecla(const std::string& s, float t_botao) {
    const std::string q = tecla_da_dica(s);
    if (q.empty()) return 0.0f;
    if (q[0] == '#') return t_botao;
    if (botao_da_letra(q, 0)) return (float)(q.size() / kLetraBotao) * (t_botao + kEntreBotoes) - kEntreBotoes;
    return std::max(32.0f, medir(q, kTxApoio) + 18.0f);
}

float tecla(const std::string& s, float cx, float cy, Color cor, float t_botao) {
    const std::string q = tecla_da_dica(s);
    const float w = largura_tecla(q, t_botao);
    if (q.empty()) return 0.0f;
    if (q[0] == '#') {
        icone(q.c_str() + 1, cx, cy, t_botao, kOsso);
    } else if (botao_da_letra(q, 0)) {
        float x = cx - w * 0.5f + t_botao * 0.5f;
        for (size_t i = 0; i < q.size(); i += kLetraBotao, x += t_botao + kEntreBotoes) botao(botao_da_letra(q, i), x, cy, t_botao, cor);
    } else {
        constexpr float t = kTxApoio, h = 32.0f;
        caixa(cx - w * 0.5f, cy - h * 0.5f, w, h, 6.0f, kTinta, 0.72f);
        caixa(cx - w * 0.5f, cy - h * 0.5f, w, h, 6.0f, cor, 0.9f, 2.0f);
        txt(q, cx, cy + t * 0.36f, {t, cor, 0.5f, 0, 1, false});
    }
    return w;
}

float dica(float x, float y, const std::string& tec, const std::string& s, Color cor, float segurando) {
    constexpr float kBotao = 28.0f;
    const float w = largura_tecla(tec, kBotao);
    tecla(tec, x + w * 0.5f, y, kOsso, kBotao);
    if (segurando > 0.0f) {
        anel(x + w * 0.5f, y, 19, 22.5f, 0, 360, kOsso, 0.28f);
        anel(x + w * 0.5f, y, 19, 22.5f, 0, 360 * segurando, kSinal);
    }
    const float ate_o_texto = w + (segurando > 0.0f ? 17.0f : 10.0f);      // o anel passa da borda do botao
    return ate_o_texto + txt(s, x + ate_o_texto, y + 7.0f, {kTxApoio, segurando > 0.0f ? kOsso : cor}) + 34.0f;
}

void rodape(const std::vector<Dica>& dicas) {
    float x = kMargemMenu;
    for (const Dica& d : dicas) x += dica(x, g_vh - 62.0f, d.tecla, d.texto, kOsso2, d.segurando);
}

void marca_foco(float x, float y) {
    linha(x, y, x + 44, y, 3.4f, kLume);
    tri(x + 44, y - 6, x + 54, y, x + 44, y + 6, kLume);
}

void lista(float x, float y, const std::vector<ItemLista>& itens, int sel, float marca_y, float passo) {
    const int n = ((int)itens.size() - 1) * 5;
    for (int i = 0; i <= n; ++i) {
        const bool grande = i % 5 == 0;
        if (i != sel * 5) {
            linha(x, y + i * passo / 5, x + (grande ? 20 : 10), y + i * passo / 5, 2, kOsso, grande ? 0.75f : 0.35f);
        }
    }
    marca_foco(x, y + marca_y * passo);
    for (size_t i = 0; i < itens.size(); ++i) {
        const ItemLista& it = itens[i];
        const bool s = (int)i == sel;
        const Color c = it.off ? kOsso3 : s ? kOsso : kOsso2;
        const float dx = s ? 72.0f : 40.0f, iy = y + i * passo;
        if (it.ic) icone(it.ic, x + dx + 14, iy, 28, s ? kLume : c);
        txt(it.s, x + dx + (it.ic ? 40 : 0), iy + 10, {s ? kTxItem + 4 : kTxItem, c});
        if (!it.d.empty()) txt(it.d, x + dx, iy + 36, {kTxRotulo, kOsso2});
    }
}

void medidor(float cx, float cy, float r, int valor, const std::string& legenda, bool corpo) {
    if (corpo) disco(cx, cy, r * 1.12f, kTinta, 0.54f);
    aro(cx, cy, r, 60, 5, aceso(valor / 100.0f, 60, kLume), {0, 360, 3, r * 0.09f, r * 0.15f, true});
    const float k = r / 99.0f;
    tri(cx - 7 * k, cy - r - r * 0.085f, cx + 7 * k, cy - r - r * 0.085f, cx, cy - r + r * 0.075f, kLume);
    txt(std::to_string(valor) + "%", cx, cy + r * 0.13f, {r * 0.46f, kOsso, 0.5f});
    if (!legenda.empty()) txt(legenda, cx, cy + r * 0.36f, {kTxApoio, kOsso2, 0.5f});
}

void controle(float x, float y, float w, int n, int maior, float v, bool foco) {
    regua(x, y, w, n, maior, [&](int i) {
        return (float)i / n <= v + 1e-4f ? Marca{foco ? kLume : kOsso, foco ? 1.0f : 0.85f} : Marca{kOsso, 0.30f};
    }, 10, 18, 2.2f);
    const float px = x + w * v;
    tri(px - 7, y + 14, px + 7, y + 14, px, y + 4, foco ? kLume : kOsso);
}

void marca(float x, float y, float t, float terraformacao) {
    const float e = t * 0.15f, r = t * 0.355f;
    float c = x + txt("TERRAF", x, y, {t, kOsso, 0, e, 1, false}) + e;
    const float cx = c + r + t * 0.03f, cy = y - t * 0.355f;
    aro(cx, cy, r - t * 0.052f, 36, 9, aceso(terraformacao / 100.0f, 36, kLume, 1.0f, 0.64f),
        {0, 360, t * 0.036f, t * 0.105f, t * 0.105f, true});
    tri(cx - t * 0.055f, cy - r - t * 0.02f, cx + t * 0.055f, cy - r - t * 0.02f, cx, cy - r + t * 0.13f, kLume);
    txt("RMA", cx + r + t * 0.03f + e, y, {t, kOsso, 0, e, 1, false});
}

}  // namespace ui
