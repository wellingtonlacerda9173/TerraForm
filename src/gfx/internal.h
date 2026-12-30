#pragma once

#include "gfx/gfx.h"

// Partes de src/gfx/ que só o próprio motor usa.
namespace gfx {

constexpr unsigned kFrameBinding = 0;   // ligação do bloco Frame (frame.glsl)
constexpr int kShadowUnit = 15;
constexpr int kSkyUnit = 14;            // manchas do céu: nuvem, véu, crateras (sky.glsl)

// Alvo HDR e a cadeia de telas que o leva até a janela.
namespace post {
bool load();
void unload();
bool resize(int width, int height);     // falso: a placa recusou os alvos
unsigned scene_target();                // framebuffer HDR com profundidade
void run(int window_width, int window_height, float bloom, float vignette, float brightness);
}  // namespace post

// O céu: uma tela no fundo da cena. Sem ele o motor segue, com o horizonte liso atrás de tudo.
namespace sky {
void load();
void unload();
void bind_map();
void draw(const Sky& sky, const Matrix& camera_view, Vector4 lens);
void draw_drops(const Drops& drops, const Matrix& view_proj);
}  // namespace sky

}  // namespace gfx
