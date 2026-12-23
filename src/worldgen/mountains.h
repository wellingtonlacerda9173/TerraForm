#pragma once

#include "worldgen/grid.h"
#include "worldgen/layout.h"

namespace worldgen {

// Serra pronta para somar ao terreno: altura em metros sobre o entorno, zero na borda.
struct MountainPatch {
    Point corner;           // centro da celula (0, 0)
    float cell;             // metros por celula
    Grid<float> height;
};

// Soergue o terreno enquanto a agua o corta, ate os dois se equilibrarem. E' o que da vales que se
// ramificam e cristas entre eles; somar ruido so' faz morro.
MountainPatch raise_mountains(const MountainRange& range, Point keep_flat, uint32_t seed, uint32_t stream);

}  // namespace worldgen
