#include "meteor_crater.h"

#include "math_core.h"
#include "world.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr float kCrestRadius = 9.0f;      // crista da borda
constexpr float kOuterRadius = 13.5f;     // onde a borda morre no terreno em volta
constexpr float kDepth = 4.0f;
constexpr float kRimHeight = 1.0f;
constexpr float kScorchedRadius = 7.5f;   // terra revirada, com os veios de ferro
constexpr float kMoltenRadius = 2.6f;

float smooth01(float t) { return t * t * (3.0f - 2.0f * t); }

float hash01(float v) {
    const float h = std::sin(v) * 43758.5453f;
    return h - std::floor(h);
}

template <class Visit>
void for_each_column(const World& world, int ix, int iz, Visit visit) {
    const int radius = (int)std::ceil(kOuterRadius);
    for (int tz = iz - radius; tz <= iz + radius; ++tz) {
        for (int tx = ix - radius; tx <= ix + radius; ++tx) {
            const float distance = std::hypot((float)(tx - ix), (float)(tz - iz));
            if (world.in_bounds(tx, tz) && distance < kOuterRadius) visit(tx, tz, distance);
        }
    }
}

// Terra revirada, sem vegetacao nem rocha em cima, com o nucleo ainda derretido. O ferro exposto e' o que
// da' proposito ao meteoro: um unico drop nao faria diferenca no gargalo de ferro. Hash da posicao, e nao
// sorteio: a mesma cratera tem sempre os mesmos veios.
void scorch_column(World& world, int tx, int tz, float distance) {
    if (distance <= kMoltenRadius) {
        world.set_ground(tx, tz, Block::Lava);
        world.set(tx, tz, Block::Lava);
        return;
    }
    world.set_ground(tx, tz, Block::Dirt);
    if (hash01((float)tx * 12.9898f + (float)tz * 78.233f) > 0.72f) world.set(tx, tz, Block::Iron);
    else if (world.get(tx, tz) != Block::Air) world.set(tx, tz, Block::Dirt);
}

// Comeca fora da borda de proposito: rocha e' obstaculo, e em cima da lombada a borda viraria um muro.
void scatter_ejecta(World& world, int ix, int iz) {
    constexpr int kRocks = 26;
    for (int i = 0; i < kRocks; ++i) {
        const float angle = hash01((float)i * 12.9898f + (float)ix * 0.017f) * 6.2831853f;
        const float distance = kOuterRadius + 1.0f + hash01((float)i * 78.233f + (float)iz * 0.023f) * 5.0f;
        const int tx = ix + (int)std::lround(std::cos(angle) * distance);
        const int tz = iz + (int)std::lround(std::sin(angle) * distance);
        const Block ground = world.get_ground(tx, tz);
        if (ground == Block::Water || ground == Block::Ice || ground == Block::Lava) continue;
        if (world.get(tx, tz) == Block::Air) world.set(tx, tz, Block::Stone);   // nao apaga o que ja' existe
    }
}

}  // namespace

float meteor_crater_offset(float distance) {
    if (distance >= kOuterRadius) return 0.0f;
    if (distance <= kCrestRadius) return -kDepth + (kDepth + kRimHeight) * smooth01(distance / kCrestRadius);
    return kRimHeight * (1.0f - smooth01((distance - kCrestRadius) / (kOuterRadius - kCrestRadius)));
}

void carve_meteor_crater(World& world, int ix, int iz) {
    for_each_column(world, ix, iz, [&](int tx, int tz, float distance) {
        // Escavar a agua deixaria um poco seco com uma parede de agua ao lado, e um meteoro drenaria o
        // lago: perto da praia a cratera para na linha d'agua e e' a agua que entra nela depois.
        const Block ground = world.get_ground(tx, tz), top = world.get(tx, tz);
        if (ground == Block::Water || ground == Block::Ice) return;
        if (is_module(top) || is_base_structure(top) || is_base_structure(ground)) return;

        const int offset = (int)std::lround(meteor_crater_offset(distance) / kHeightScale);
        world.set_height(tx, tz, (int16_t)std::clamp((int)world.height_at(tx, tz) + offset, 0, kMaxTerrainUnits));
        if (distance <= kScorchedRadius) scorch_column(world, tx, tz, distance);
    });
    scatter_ejecta(world, ix, iz);

    // A agua ao lado so' escorre se alguem a acordar ("a agua bugou e nao preencheu o buraco", relato do
    // jogador). A lava do impacto e' o contrario: nao ha' camara magmatica alimentando nada, entao ela so'
    // esfria. Nao chamar lava_flood_from em nenhuma coluna daqui - mesmo nas vizinhas do nucleo ela puxa a
    // lava para fora (medido: 21 -> 96 colunas).
    for_each_column(world, ix, iz, [&](int tx, int tz, float) {
        water_flood_from(world, tx, tz);
        lava_cool_enqueue(world, tx, tz);
    });
}
