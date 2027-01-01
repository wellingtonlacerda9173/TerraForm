#pragma once

#include "gfx/gfx.h"

// Texturas e shaders que o solo, a água, a rocha e as pedras soltas dividem.
namespace terrain {

// Unidade de textura de cada mapa. A 0 é do lote da raylib e a 15 é a sombra (gfx/internal.h).
enum MapUnit { kAlbedoUnit = 1, kReliefUnit, kNoiseUnit, kWaveUnit, kSurfaceUnit, kSoilAUnit, kSoilBUnit, kFloorUnit,
               kStoneColorUnit, kStoneNormalUnit, kPlantUnit };

struct Materials {
    unsigned albedo = 0, relief = 0, noise = 0, wave = 0;

    bool load();            // idempotente; falso: falta arquivo (o motivo vai para o log)
    void unload();
    void bind() const;
    size_t bytes() const;   // de memória de vídeo
};

// Programa de assets/shaders com os mapas acima já ligados às unidades. Guarda só o que muda por desenho.
struct Program {
    Shader shader{};
    int mvp = -1, level = -1, slide = -1, copy = -1, thaw = -1, water_fade = -1;
    int growth = -1, patches = -1, lod = -1, wind = -1, walker = -1;       // das plantas

    void load(const char* vertex, const char* fragment);
    void unload();
    bool ready() const { return shader.id != 0; }
};

}  // namespace terrain
