#pragma once

#include "gfx/gfx.h"
#include "sky.h"        // SkyPalette

#include <vector>

// ============= Iluminacao do quadro =============
// Traduz o estado do jogo (hora do dia, luas, bioma, luminarias, lava) no gfx::Environment que os
// shaders recebem. A conta de luz e' toda da placa (assets/shaders/lighting.glsl); aqui so' se decide
// QUAIS luzes existem.

// Fonte pontual. x/y em tiles, altura absoluta no mundo.
struct Light2D {
    float x, y;
    float height;
    float radius;
    float intensity;      // 0-1
    float r, g, b;
    bool flicker;
    float flicker_speed;
};

// As luzes deste quadro, da mais para a menos importante (a F3 lista as primeiras).
extern std::vector<Light2D> g_lights;

// Espelha os campos de luz do menu de opcoes (GameSettings).
struct LightingSettings {
    bool enabled = true;
    bool shadows_enabled = true;
    float bloom_intensity = 0.55f;
    float vignette_intensity = 0.30f;
};
extern LightingSettings g_lighting;

extern bool g_debug_lights;

// Quanto a superficie da lava brilha (nivel de gfx::emissive_u).
constexpr float kLavaGlow = 2.0f;
// Lava escorrendo num degrau baixo entre dois tiles de lava: sem isto, de quem olha encosta acima o rio
// some, porque so' se veem os degraus. Paredao alto e margem continuam rocha (pedido do jogador).
constexpr float kLavaFallGlow = 1.0f, kLavaFallMax = 2.5f;

// Preenche g_lights e devolve a luz do quadro. `horizon`: alcance do terreno desenhado, em metros.
gfx::Environment lighting_environment(const SkyPalette& sky, float horizon);

// So' o laco antigo do terreno (main.cpp) e terrain_mesh.cpp ainda chamam; saem junto com eles.
inline void sample_lightmap(float, float, float& r, float& g, float& b) { r = g = b = 1.0f; }
inline float compute_depth_factor(float, float) { return 1.0f; }
inline void apply_color_grading(float&, float&, float&) {}
