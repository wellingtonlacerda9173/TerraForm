#pragma once

#include "terrain/block.h"

// O que nasce do chão num bloco: afloramentos de minério e pedras soltas. Só dados, como block.h.
namespace terrain {

struct RockVertex {
    float x, y, z;
    int8_t normal[4];
    uint8_t ore;                // OreKind
    uint8_t amount;             // 0 rocha comum, 255 cheio de minério
    uint8_t shard;              // 255 = ponta de cristal
    uint8_t depth;              // 0 junto do chão, 255 no alto
};
static_assert(sizeof(RockVertex) == 20, "RockVertex fora do formato de terrain_rock.vs");

enum class OreKind : uint8_t { Stone, Coal, Iron, Copper, Crystal, Metal };

struct Outcrops {
    std::vector<RockVertex> vertices;
    std::vector<uint32_t> indices;
};

// Rocha contínua sobre as colunas ocupadas por minério, com cerca de 1 m de altura, que é a colisão delas.
// Pedido do dono: nada de cubo nem de pedra em grade. Tirar uma coluna tira a parte dela.
Outcrops build_outcrops(const Region& region);

// Pedra solta. As grandes são colunas de Block::Stone isoladas e têm colisão; o resto é enfeite baixo, que
// se atravessa sem estranhar.
struct Stone {
    float x, y, z, yaw, size;       // size multiplica o modelo
    uint8_t model;                  // índice em kStoneModels (stones.cpp)
    uint8_t shade;                  // variação de tom
};
// `border`: colunas a mais em volta do bloco, para quem precisa saber das pedras do vizinho.
std::vector<Stone> build_stones(const Region& region, int border = 0);
// Raio do modelo em volta do pé, em metros.
float stone_radius(const Stone& stone);

constexpr int kPebbleModels = 6, kBoulderModels = 6;    // nessa ordem

}  // namespace terrain
