#pragma once

#include "worldgen/terrain.h"

namespace worldgen {

// Gotas de chuva que descem a encosta cavando onde aceleram e largando sedimento onde param.
void erode_with_droplets(Terrain& terrain, uint32_t seed, float droplets_per_cell, int workers);

// Desmoronamento: encosta mais ingreme que max_slope escorre para o pe.
void settle_slopes(Terrain& terrain, int passes, int workers);

}  // namespace worldgen
