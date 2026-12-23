#include "worldgen/surface.h"

#include "worldgen/noise_field.h"
#include "worldgen/random.h"

#include <cmath>

namespace worldgen {

namespace {

// Camadas de rocha com espessura e dureza proprias, iguais no mapa todo: a mesma faixa que aparece numa
// parede do canion continua na parede da frente.
class Strata {
public:
    explicit Strata(uint32_t seed) {
        Rng rng(seed, 100);
        float top = 0.0f;
        while (top < 420.0f) {
            const float thickness = rng.range(4.0f, 8.0f);
            layers_.push_back({top, thickness, rng.range(0.25f, 1.0f)});
            top += thickness;
        }
    }

    // Reparte a subida de cada camada: patamar embaixo, degrau quase vertical em cima.
    float shape(float height, float strength) const {
        if (height <= 0.0f || height >= layers_.back().bottom) return height;
        const auto next = std::upper_bound(layers_.begin(), layers_.end(), height,
                                           [](float h, const Layer& layer) { return h < layer.bottom; });
        const Layer& layer = *(next - 1);
        const float t = (height - layer.bottom) / layer.thickness;
        const float stepped = t < 0.66f ? 0.30f * t / 0.66f : 0.30f + 0.70f * (t - 0.66f) / 0.34f;
        return layer.bottom + layer.thickness * mix(t, stepped, strength * layer.hardness);
    }

private:
    struct Layer { float bottom, thickness, hardness; };
    std::vector<Layer> layers_;
};

}  // namespace

Surface::Surface(const Layout& layout)
    : frame{1.0f, layout.half_x(), layout.half_z()}
    , height(layout.columns_x, layout.columns_z)
    , ground(layout.columns_x, layout.columns_z, Block::Dirt)
    , object(layout.columns_x, layout.columns_z, Block::Air)
    , slope(layout.columns_x, layout.columns_z) {}

void refine_height(Surface& surface, const Terrain& terrain, const Layout& layout,
                   const std::vector<float>& lake_levels, int workers) {
    const NoiseField noise(layout.seed, 101), tilt(layout.seed, 102);
    const Strata strata(layout.seed);
    const int w = surface.height.w, h = surface.height.h;

    parallel_rows(h, workers, [&](int z) {
        for (int x = 0; x < w; ++x) {
            const Point p = surface.frame.center(x, z);
            const float u = terrain.frame.column(p.x), v = terrain.frame.row(p.z);
            float height = terrain.height.cubic(u, v);

            const float sx = 0.25f * (terrain.height.bilinear(u + 1.0f, v) - terrain.height.bilinear(u - 1.0f, v));
            const float sz = 0.25f * (terrain.height.bilinear(u, v + 1.0f) - terrain.height.bilinear(u, v - 1.0f));
            const float steep = std::hypot(sx, sz);

            // Areia e agua sao lisas; rocha e' aspera na medida da inclinacao.
            const float smoothness = std::max(terrain.dune.bilinear(u, v), smooth(-1.5f, 0.0f, terrain.lava.bilinear(u, v)));
            const float rough = (0.16f + 1.0f * smooth(0.25f, 0.95f, steep)) * (1.0f - 0.92f * smoothness);
            height += rough * noise.fbm(p.x / 9.0f, p.z / 9.0f, 3);

            const float layered = terrain.strata.bilinear(u, v) * smooth(0.30f, 0.62f, steep);
            if (layered > 0.01f) {
                // A camada ondula de leve, senao a parede vira uma escada nivelada a laser.
                const float shift = 3.0f * tilt.fbm(p.x / 260.0f, p.z / 260.0f, 2);
                height = strata.shape(height + shift, layered) - shift;
            }

            Block ground = Block::Dirt;
            for (size_t k = 0; k < layout.lakes.size(); ++k) {
                if (distance(p, layout.lakes[k].center) > layout.lakes[k].radius * 1.45f) continue;
                const bool wet = terrain.height.bilinear(u, v) < lake_levels[k];
                if (wet) {
                    ground = layout.lakes[k].always_frozen || coldness(layout, layout.lakes[k].center, lake_levels[k]) > 0.56f ? Block::Ice : Block::Water;
                    height = lake_levels[k];
                } else {
                    height = std::max(height, lake_levels[k] + 0.25f);
                }
            }
            if (terrain.lava.bilinear(u, v) > 0.0f) ground = Block::Lava;
            surface.ground.at(x, z) = ground;
            surface.height.at(x, z) = (int16_t)std::lround(std::max(height, 5.5f) * 4.0f);
        }
    });

    parallel_rows(h, workers, [&](int z) {
        for (int x = 0; x < w; ++x) {
            const float dx = 0.125f * (float)(surface.height.clamped(x + 1, z) - surface.height.clamped(x - 1, z));
            const float dz = 0.125f * (float)(surface.height.clamped(x, z + 1) - surface.height.clamped(x, z - 1));
            surface.slope.at(x, z) = std::hypot(dx, dz);
        }
    });
}

float coldness(const Layout& layout, Point p, float height) {
    const NoiseField noise(layout.seed, 103);
    const float north = clamp01(0.5f - p.z / 1536.0f);
    return 0.36f + 0.34f * north + 0.055f * noise.fbm(p.x / 380.0f, p.z / 380.0f, 2) + 0.0016f * (height - kPlainLevel);
}

void lay_soil(Surface& surface, const Terrain& terrain, const Layout& layout, int workers) {
    const NoiseField broad(layout.seed, 105), patch(layout.seed, 106), grain(layout.seed, 107);
    const int w = surface.height.w, h = surface.height.h;
    parallel_rows(h, workers, [&](int z) {
        for (int x = 0; x < w; ++x) {
            Block& ground = surface.ground.at(x, z);
            if (ground != Block::Dirt) continue;   // agua, gelo e lava ja decididos
            const Point p = surface.frame.center(x, z);
            const float u = terrain.frame.column(p.x), v = terrain.frame.row(p.z);
            const float level = surface.level(x, z), slope = surface.slope.at(x, z);
            const float edge = grain.fbm(p.x / 13.0f, p.z / 13.0f, 3);

            const float dune = terrain.dune.bilinear(u, v);
            const float volcanic = terrain.volcanic.bilinear(u, v);
            const float cold = coldness(layout, p, level);
            // A neve segura melhor no plano; na encosta ela escorrega e a rocha aparece.
            const float snow = cold - 0.700f + 0.030f * patch.fbm(p.x / 55.0f, p.z / 55.0f, 3) + 0.012f * edge - 0.10f * smooth(0.45f, 1.0f, slope);
            const float rock = slope - 0.78f + 0.10f * edge;

            if (dune > 0.5f) ground = Block::Sand;
            else if (snow > 0.0f) ground = Block::Snow;
            else if (rock > 0.0f) ground = Block::Stone;
            else if (volcanic + 0.20f * edge > 0.52f) ground = Block::Basalt;
            else {
                // Areia se junta em baixadas: onde o chao esta abaixo da media do entorno.
                const float around = 0.25f * (terrain.height.bilinear(u - 24.0f, v) + terrain.height.bilinear(u + 24.0f, v) +
                                              terrain.height.bilinear(u, v - 24.0f) + terrain.height.bilinear(u, v + 24.0f));
                const float hollow = std::clamp((around - level) / 9.0f, -0.5f, 0.8f);
                const float sand = broad.fbm(p.x / 330.0f, p.z / 330.0f, 3) + 0.55f * hollow + 0.10f * edge - 0.9f * smooth(0.18f, 0.40f, slope);
                if (sand > 0.30f) ground = Block::Sand;
            }
        }
    });
}

Grid<uint8_t> walkable_from(const Surface& surface, Point from) {
    const int w = surface.height.w, h = surface.height.h;
    Grid<uint8_t> reached(w, h);
    auto open = [&](int x, int z) {
        const Block ground = surface.ground.at(x, z);
        return ground != Block::Water && ground != Block::Lava;
    };
    std::vector<int> frontier;
    const int start_x = std::clamp((int)surface.frame.column(from.x), 0, w - 1);
    const int start_z = std::clamp((int)surface.frame.row(from.z), 0, h - 1);
    reached.at(start_x, start_z) = 1;
    frontier.push_back((int)reached.index(start_x, start_z));
    while (!frontier.empty()) {
        const int cell = frontier.back();
        frontier.pop_back();
        const int x = cell % w, z = cell / w;
        constexpr int kSides[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        for (const auto& side : kSides) {
            const int nx = x + side[0], nz = z + side[1];
            if (!reached.inside(nx, nz) || reached.at(nx, nz) || !open(nx, nz)) continue;
            if (std::abs(surface.height.at(nx, nz) - surface.height.at(x, z)) > 4) continue;
            reached.at(nx, nz) = 1;
            frontier.push_back((int)reached.index(nx, nz));
        }
    }
    return reached;
}

}  // namespace worldgen
