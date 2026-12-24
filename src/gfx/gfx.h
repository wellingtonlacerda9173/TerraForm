#pragma once

#include "raylib_platform.h"

#include <cstdint>
#include <functional>
#include <vector>

// Motor de desenho: sombra, cena em HDR com luz por pixel e pós-processamento. Um quadro é:
//
//     gfx::begin_frame(...);
//     for (int c = 0; c < gfx::kCascades; ++c)
//         if (gfx::begin_shadow(c)) { ...cada <nome>_draw(gfx::Pass::Shadow)... }
//     gfx::begin_scene();                        // céu, com cores de tela
//     gfx::begin_pass(gfx::Pass::Opaque);        ...
//     gfx::begin_pass(gfx::Pass::Transparent);   ...
//     gfx::end_frame();                          // pós; daqui em diante é interface, na janela
//
// Se os shaders não compilarem, begin_frame registra no log e as mesmas chamadas desenham direto na
// janela com o shader padrão da raylib: feio, mas nunca tela preta.
namespace gfx {

constexpr int kCascades = 2;
constexpr int kMaxLights = 16;

enum class Pass { Shadow, Opaque, Transparent };

struct PointLight {
    Vector3 position;
    float radius;
    Vector3 color;      // linear, na mesma escala do sol
};

// O que o jogo decide a cada quadro. Cores lineares, antes da exposição; direções no mundo.
struct Environment {
    Vector3 sun_dir{0.0f, 1.0f, 0.0f};      // aponta PARA o sol; de noite, para a lua
    Vector3 sun_color{};                    // zero onde o céu não chega
    Vector3 sky_ambient{}, ground_ambient{};
    Vector3 fog_color{};
    float fog_density = 0.0f;               // por metro, na altura fog_height
    float fog_height = 0.0f;
    float fog_falloff = 0.0f;
    float horizon = 1000.0f;                // onde o relevo carregado acaba
    float exposure = 1.0f;
    float time = 0.0f;
    std::vector<PointLight> lights;         // só as kMaxLights primeiras contam
};

struct View {
    int width = 0, height = 0;              // da janela
    Vector3 eye{};
    Vector3 focus{};                        // em volta de quem a sombra tem mais detalhe
    float near_plane = 0.1f, far_plane = 1000.0f;
};

struct Options {
    bool enabled = true;                    // falso força o caminho simples
    bool shadows = true;
    float scale = 0.85f;                    // resolução interna
    int cascades = kCascades;               // 1 = só a cascata próxima faz sombra
    float brightness = 1.0f;                // multiplica a exposição final, no pós
    float bloom = 0.0f, vignette = 0.0f;
};

// Projeção e câmera são as matrizes atuais do rlgl.
void begin_frame(const View& view, const Environment& environment, const Options& options);
bool begin_shadow(int cascade);             // falso: esta cascata não é desenhada neste quadro
void begin_scene();
void begin_pass(Pass pass);
void end_frame();
void shutdown();

// Esfera que aparece no passe atual (câmera ou cascata de sombra).
bool visible(Vector3 center, float radius);

// Sombra do que fica parado: refazer os vértices a cada quadro e cascata custava mais que o resto do
// passe. `emit` desenha no rlgl só quando `key` muda; no mais, a malha gravada volta direto da placa.
// Uso só no Pass::Shadow. Dentro de emit, visible() responde sempre sim.
class ShadowCache {
public:
    void draw(uint64_t key, const std::function<void()>& emit);

private:
    void record(const std::function<void()>& emit);
    unsigned m_vertex_array = 0, m_buffer = 0;
    int m_vertices = 0;
    bool m_recorded = false;
    uint64_t m_key = 0;
    Vector3 m_center{};
    float m_radius = 0.0f;
};

// Brilhos somados à cena (halo, feixe, chama), no lote do rlgl. A cor é a que deve aparecer na tela.
void begin_glow();
void end_glow();

// Para DrawMesh: o material do passe atual. Chamar a cada desenho, logo antes dele.
Shader mesh_shader();

// Malha com índices, já em espaço de mundo, no Pass::Shadow. DrawMesh sobe por peça uma dúzia de uniformes
// que a sombra não lê, e são centenas de pedaços de relevo.
void draw_shadow(const Mesh& mesh);

// Shader de assets/shaders com #include resolvido, bloco Frame e mapa de sombra ligados. id 0 = não
// compilou (o motivo vai para o log).
Shader load_shader(const char* vertex, const char* fragment);

// Peça que brilha por conta própria: vai somada em u, para não descarregar o lote a cada lâmpada.
// Nível 1 aparece na tela com a cor dada; cada nível acima é 2,8 vezes mais forte.
float emissive_u(float level);

// Enquanto existir, as peças sem textura do lote brilham.
struct Emissive {
    explicit Emissive(float level = 1.0f) { rlTexCoord2f(emissive_u(level), 0.0f); }
    ~Emissive() { rlTexCoord2f(0.0f, 0.0f); }
    Emissive(const Emissive&) = delete;
    Emissive& operator=(const Emissive&) = delete;
};

// Cor de tela (sRGB) -> linear, e a cor linear que, exposta e corrigida, volta a ser ela na tela.
Vector3 to_linear(Vector3 srgb);
Vector3 from_display(Vector3 srgb);

// Mediana por quadro desde a última leitura, em ms.
struct Timings { double shadow_cpu, shadow_gpu, scene_gpu, post_gpu; };
Timings take_timings();

}  // namespace gfx
