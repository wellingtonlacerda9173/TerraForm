#pragma once

#include "worldgen/terrain.h"

namespace worldgen {

// Cota da superficie de cada lago de Layout::lakes, na mesma ordem. Sai do terreno em volta: baixa o
// bastante para a margem conter a agua sem precisar de dique.
std::vector<float> choose_lake_levels(const Terrain& terrain, const Layout& layout);

// Afunda a bacia ate abaixo da cota e garante a margem acima dela em toda a volta.
void shape_lakes(Terrain& terrain, const Layout& layout, const std::vector<float>& levels);

// Vales secos por onde a agua de verdade escorreria: seguem o acumulo de fluxo do relevo ja composto.
void carve_valleys(Terrain& terrain, const Layout& layout, const std::vector<float>& levels, int workers);

}  // namespace worldgen
