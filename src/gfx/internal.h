#pragma once

#include "raylib_platform.h"

// Partes de src/gfx/ que só o próprio motor usa.
namespace gfx {

constexpr unsigned kFrameBinding = 0;   // ligação do bloco Frame (frame.glsl)
constexpr int kShadowUnit = 15;

// Alvo HDR e a cadeia de telas que o leva até a janela.
namespace post {
bool load();
void unload();
bool resize(int width, int height);     // falso: a placa recusou os alvos
unsigned scene_target();                // framebuffer HDR com profundidade
void run(int window_width, int window_height, float bloom, float vignette, float brightness);
}  // namespace post

}  // namespace gfx
