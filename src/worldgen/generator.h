#pragma once

struct World;
struct TerrainConfig;

namespace worldgen {

// Preenche alturas, solo e objetos do mundo a partir de world.seed. `workers` muda so' a velocidade: o
// resultado e' o mesmo com qualquer numero de threads.
void generate(World& world, const TerrainConfig& config, int workers);

}  // namespace worldgen
