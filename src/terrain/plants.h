#pragma once

#include "terrain/block.h"

// Onde cresce cada planta de um bloco. Só dados, como block.h: função pura das colunas e da semente do mundo,
// então o mesmo lugar tem sempre as mesmas plantas. QUANDO cada uma brota é outra história (vegetation.h).
namespace terrain {

// Na ordem de kPlants em plants.cpp.
enum class Plant : uint8_t {
    GrassFine, GrassTall, GrassLow, Cattail, Rush, Moss, Lichen, Fern, FernOpen, Shrub, ShrubSlim, Tree, TreeSlim, TreeSmall,
    Harvest,        // Block::Leaves: o arbusto que se colhe
    Lily,           // Block::Leaves sobre a água, de mundo salvo
    Log,            // Block::Wood sem folhagem em volta
    kCount
};
constexpr int kPlantCount = (int)Plant::kCount;

struct PlantKind {
    const char* file;           // assets/models/plants
    float reach;                // até onde se desenha, em metros, na qualidade média
    float near_lod, far_lod;    // onde acabam os dois primeiros níveis de detalhe
    float height, radius;       // do modelo em tamanho 1
    float span;                 // quanto do crescimento do planeta leva de broto a adulta
    float shadow;               // até onde faz sombra
    bool cutout;                // folha recortada pelo alfa da textura
};
const PlantKind& plant_kind(Plant plant);

// Vai para a placa como está: é a instância de assets/shaders/plant.glsl.
struct PlantSpot {
    float x, y, z;
    uint8_t yaw, size;          // size: 64 = tamanho 1
    uint8_t tone;
    uint8_t born;               // em que ponto do crescimento (0 a 1) começa a brotar; 0 = sempre adulta
    int8_t lean_x, lean_z;      // inclinação do chão, para o que cresce rente a ele
    uint8_t rank;               // 255 fica até o fim do alcance; os menores somem antes
    Plant plant;
};
static_assert(sizeof(PlantSpot) == 20, "PlantSpot fora do formato de plant.glsl");

// Retângulo com cantos redondos onde nada brota.
struct KeepClear {
    float x0, z0, x1, z1, round;
    bool operator==(const KeepClear& o) const { return x0 == o.x0 && z0 == o.z0 && x1 == o.x1 && z1 == o.z1 && round == o.round; }
    float distance(float x, float z) const;     // negativa dentro
};

// O tapete (capim, juncos) é muito e pequeno: vem agrupado em células, por planta e do maior para o menor rank.
constexpr int kCellTiles = 8, kCellsPerSide = kBlockTiles/kCellTiles, kCarpetPlants = 5;
struct Plants {
    struct Run { uint32_t first = 0, count = 0; };
    std::vector<PlantSpot> carpet;
    std::array<std::array<Run, kCarpetPlants>, (size_t)(kCellsPerSide*kCellsPerSide)> cells{};
    std::vector<PlantSpot> loose;               // o resto, uma a uma
    std::vector<PlantSpot> blocks;              // folhas e madeira que são blocos do mundo: não dependem do crescimento
};

// `ground`: a malha fina deste bloco. Sem `wild`, só o que é bloco do mundo.
Plants build_plants(const Region& region, const Ground& ground, const std::vector<KeepClear>& keep_clear, bool wild);

// Umidade do chão, 0 a 1: manchas de dezenas e centenas de metros. O material do solo lê o mesmo ruído, por isso
// ele esverdeia onde o capim nasce.
float ground_moisture(float x, float z);

constexpr int kNoiseSize = 512;
const std::vector<uint8_t>& noise_pixels();     // RGBA; os quatro ruídos de noiseMap

}  // namespace terrain
