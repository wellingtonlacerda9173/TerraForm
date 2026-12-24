#pragma once

#include "blocks.h"
#include "worldgen/terrain.h"

#include <cstdint>

namespace worldgen {

// O mundo em colunas de 1 m, ainda sem espelhar.
struct Surface {
    Frame frame;
    Grid<int16_t> height;     // passos de 0,25 m, como no World
    Grid<Block> ground;
    Grid<Block> object;       // Air = nada em cima do solo
    Grid<float> slope;        // tangente da inclinacao, medida em 2 m

    explicit Surface(const Layout& layout);
    float level(int x, int z) const { return (float)height.at(x, z) * 0.25f; }
};

// De 2 m para 1 m: micro-relevo, camadas de rocha e a lamina d'agua.
void refine_height(Surface& surface, const Terrain& terrain, const Layout& layout,
                   const std::vector<float>& lake_levels, int workers);

// Que material fica a' mostra em cada coluna.
void lay_soil(Surface& surface, const Terrain& terrain, const Layout& layout, int workers);

// Frio relativo, 0 (quente) a 1 (gelado): latitude, altitude e uma variacao regional.
float coldness(const Layout& layout, Point p, float height);

// Afloramentos de minerio. Os de perto da base sao garantidos; os outros seguem a geologia.
void place_ore(Surface& surface, const Terrain& terrain, const Layout& layout, float coverage);

// Pedras soltas e os 8 destrocos de missoes antigas.
void scatter_rocks(Surface& surface, const Terrain& terrain, const Layout& layout, int workers);
void place_wrecks(Surface& surface, const Layout& layout);

// Colunas alcancaveis a pe a partir de `from`, com degrau de ate 1 m por metro e sem entrar em agua ou
// lava.
Grid<uint8_t> walkable_from(const Surface& surface, Point from);

}  // namespace worldgen
