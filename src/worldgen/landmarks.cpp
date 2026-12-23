// Pedras soltas e destrocos de missoes antigas.

#include "worldgen/noise_field.h"
#include "worldgen/random.h"
#include "worldgen/surface.h"

#include <cmath>

namespace worldgen {

void scatter_rocks(Surface& surface, const Terrain& terrain, const Layout& layout, int workers) {
    const NoiseField field(layout.seed, 120);
    const int w = surface.height.w, h = surface.height.h;
    parallel_rows(h, workers, [&](int z) {
        for (int x = 0; x < w; ++x) {
            const Block ground = surface.ground.at(x, z);
            if (ground == Block::Water || ground == Block::Ice || ground == Block::Lava || surface.object.at(x, z) != Block::Air) continue;
            const Point p = surface.frame.center(x, z);
            if (distance(p, layout.landing) < 52.0f || distance(p, layout.district) < 70.0f) continue;
            const float u = terrain.frame.column(p.x), v = terrain.frame.row(p.z);
            if (terrain.dune.bilinear(u, v) > 0.05f) continue;
            // Campos de pedra no pe' das encostas e em volta das crateras; quase nada no resto.
            const float slope = surface.slope.at(x, z);
            const float litter = smooth(0.05f, 0.55f, field.fbm(p.x / 70.0f, p.z / 70.0f, 3));
            const float density = 0.0006f + 0.0075f * litter * smooth(0.9f, 0.45f, slope) + 0.0030f * smooth(0.15f, 0.40f, slope) * smooth(0.8f, 0.5f, slope);
            if (hash01(x, z, layout.seed + 121) < density) surface.object.at(x, z) = Block::Stone;
        }
    });
}

namespace {

struct Piece { int dx, dz; Block block; };

// Os mesmos quatro naufragios de sempre: o scanner e uma missao procuram por estes blocos.
const std::vector<Piece> kWrecks[4] = {
    {{0, 0, Block::RocketNose}, {1, 0, Block::RocketFin}, {-1, 0, Block::RocketFin}, {0, 1, Block::RocketWindow}},
    {{0, 0, Block::Antenna}, {1, 0, Block::DomeFrame}, {-1, 0, Block::DomeFrame}, {0, 1, Block::PipeH}, {0, -1, Block::PipeV}},
    {{0, 0, Block::RocketHull}, {1, 0, Block::RocketHull}, {-1, 0, Block::RocketHull}, {0, 1, Block::RocketEngine}, {0, -1, Block::RocketDoor}},
    {{0, 0, Block::DomeGlass}, {1, 0, Block::LandingPad}, {-1, 0, Block::LandingPad}, {0, 1, Block::LandingPad}, {0, -1, Block::LandingPad}},
};
const Piece kLoot[] = {
    {2, 0, Block::Crystal}, {-2, 0, Block::Crystal}, {0, 2, Block::Metal}, {0, -2, Block::Metal}, {1, 1, Block::Components},
};

// Nota do lugar: menor e' melhor. Negativa quando nao serve.
float roughness_around(const Surface& surface, const Grid<uint8_t>& reachable, int cx, int cz) {
    int low = surface.height.at(cx, cz), high = low;
    for (int dz = -4; dz <= 4; ++dz) {
        for (int dx = -4; dx <= 4; ++dx) {
            const int x = cx + dx, z = cz + dz;
            if (!surface.height.inside(x, z) || !reachable.at(x, z)) return -1.0f;
            const Block ground = surface.ground.at(x, z);
            if (ground == Block::Water || ground == Block::Ice || ground == Block::Lava) return -1.0f;
            low = std::min(low, (int)surface.height.at(x, z));
            high = std::max(high, (int)surface.height.at(x, z));
        }
    }
    return high - low <= 6 ? (float)(high - low) : -1.0f;
}

}  // namespace

void place_wrecks(Surface& surface, const Layout& layout) {
    constexpr int kSectorsX = 4, kSectorsZ = 2;   // um por setor: 8 destrocos bem espalhados
    constexpr float kMargin = 60.0f, kFromBase = 200.0f, kSpacing = 220.0f;
    const Grid<uint8_t> reachable = walkable_from(surface, layout.landing);
    Rng rng(layout.seed, 125);
    const float sector_x = (2.0f * layout.half_x() - 2.0f * kMargin) / (float)kSectorsX;
    const float sector_z = (2.0f * layout.half_z() - 2.0f * kMargin) / (float)kSectorsZ;

    // Nem todo mundo tem um lugar plano e alcancavel em cada setor: o que sobrar cai em qualquer um.
    std::vector<Point> placed;
    for (int turn = 0; turn < 3 * kSectorsX * kSectorsZ && placed.size() < (size_t)(kSectorsX * kSectorsZ); ++turn) {
        const int sector = turn % (kSectorsX * kSectorsZ);
        const bool anywhere = turn >= kSectorsX * kSectorsZ;
        const float x0 = anywhere ? -layout.half_x() + kMargin : -layout.half_x() + kMargin + (float)(sector % kSectorsX) * sector_x;
        const float z0 = anywhere ? -layout.half_z() + kMargin : -layout.half_z() + kMargin + (float)(sector / kSectorsX) * sector_z;
        const float span_x = anywhere ? 2.0f * (layout.half_x() - kMargin) : sector_x;
        const float span_z = anywhere ? 2.0f * (layout.half_z() - kMargin) : sector_z;
        Point best;
        float best_score = -1.0f;
        for (int attempt = 0; attempt < 300; ++attempt) {
            const Point p = {x0 + rng.unit() * span_x, z0 + rng.unit() * span_z};
            if (distance(p, layout.landing) < kFromBase || distance(p, layout.district) < 90.0f) continue;
            bool apart = true;
            for (const Point other : placed) apart = apart && distance(p, other) >= kSpacing;
            if (!apart) continue;
            const float score = roughness_around(surface, reachable, (int)surface.frame.column(p.x), (int)surface.frame.row(p.z));
            if (score >= 0.0f && (best_score < 0.0f || score < best_score)) { best = p; best_score = score; }
            if (best_score >= 0.0f && best_score <= 2.0f) break;
        }
        if (best_score < 0.0f) continue;
        placed.push_back(best);

        const int cx = (int)surface.frame.column(best.x), cz = (int)surface.frame.row(best.z);
        for (int dz = -2; dz <= 2; ++dz)
            for (int dx = -2; dx <= 2; ++dx) surface.object.at(cx + dx, cz + dz) = Block::Air;
        // Pre-espelhadas: no World o destroco sai sempre com o mesmo desenho.
        const int sx = layout.flip_x ? -1 : 1, sz = layout.flip_z ? -1 : 1;
        auto put = [&](const Piece& piece) { surface.object.at(cx + sx * piece.dx, cz + sz * piece.dz) = piece.block; };
        for (const Piece& piece : kWrecks[(placed.size() - 1) % 4]) put(piece);
        for (const Piece& piece : kLoot) put(piece);
    }
}

}  // namespace worldgen
