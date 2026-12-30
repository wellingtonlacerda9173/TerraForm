#pragma once

// Onde cada missao acontece. Tudo sai do mundo que ja' existe (relevo, gelo, lava, destrocos), entao
// serve para mundo novo e para mundo salvo. Mesma semente e mesmo mundo, mesmos lugares; o resultado vai
// para o save, porque o jogador muda o terreno depois.

#include "campaign/campaign_data.h"

#include <array>
#include <cstdint>
#include <vector>

struct World;

namespace campaign {

struct SitePos {
    int16_t x = -1, z = -1;
    bool valid() const { return x >= 0; }
};
using Sites = std::array<SitePos, kSiteCount>;

// `known`: lugares ja' gravados de um mundo antigo. Os que andam juntos (obeliscos com as ruinas) seguem os dele.
Sites compute_sites(const World& world, int base_x, int base_z, const Sites* known = nullptr);

// ---- Caminho a pe' ----

bool walkable(const World& world, int x, int z);                            // da' para ficar de pe' aqui
bool can_step(const World& world, int x, int z, int next_x, int next_z);    // passo entre colunas vizinhas

// Metros andados desde um ponto ate' cada coluna; kFar = nao se chega.
struct WalkField {
    static constexpr uint16_t kFar = 0xFFFF;
    int w = 0, h = 0;
    std::vector<uint16_t> steps;
    uint16_t at(int x, int z) const {
        return x >= 0 && z >= 0 && x < w && z < h ? steps[(size_t)z * w + x] : kFar;
    }
};
WalkField walk_from(const World& world, int x, int z);

}  // namespace campaign
