// Mar de dunas: ondas de areia assimetricas, com a face oposta ao vento no angulo de repouso.

#include "worldgen/noise_field.h"
#include "worldgen/random.h"
#include "worldgen/terrain.h"

#include <cmath>

namespace worldgen {

namespace {

constexpr float kReposeSlope = 0.62f;        // ~32 graus
constexpr float kHeightPerLength = 0.150f;   // deixa a face do vento entre 10 e 15 graus

// Um trem de dunas. Varios, em direcoes parecidas, se cruzam: e' dai que saem as juncoes em Y das
// cristas de verdade.
struct Train {
    float cos_wind, sin_wind;
    float length;
    float phase;
};

float dune_height(const Train& train, const NoiseField& noise, Point p, int index) {
    const float u = p.x * train.cos_wind + p.z * train.sin_wind;
    const float v = -p.x * train.sin_wind + p.z * train.cos_wind;
    const float seed_shift = (float)index * 41.0f;
    const float sway = train.length * (0.95f * noise.at(v / 170.0f + seed_shift, u / 310.0f) + 0.30f * noise.at(v / 52.0f, u / 120.0f + seed_shift));
    const float phase = (u + sway) / train.length + train.phase;
    const float crest = std::floor(phase);
    const float f = phase - crest;
    // Cada crista tem a propria altura e some e reaparece ao longo do comprimento.
    const float strength = clamp01(0.62f + 0.85f * noise.fbm(v / 125.0f + crest * 17.3f, crest * 5.1f + seed_shift, 2));
    const float height = train.length * kHeightPerLength * strength;
    const float lee = height / (kReposeSlope * train.length);
    if (f > 1.0f - lee) return height * (1.0f - f) / std::max(lee, 0.001f);
    const float climb = f / (1.0f - lee);
    return height * (0.5f * climb + 0.5f * climb * climb * (3.0f - 2.0f * climb));
}

}  // namespace

void add_dunes(Terrain& terrain, const Layout& layout, int workers) {
    Rng rng(layout.seed, 80);
    const NoiseField noise(layout.seed, 81);
    const Region& region = layout.dunes;
    const float wind = rng.range(-0.5f, 0.5f) + (rng.chance(0.5f) ? 3.14159265f : 0.0f);
    std::vector<Train> trains;
    for (const float turn : {0.0f, 0.21f, -0.26f}) {
        const float angle = wind + turn + rng.range(-0.06f, 0.06f);
        trains.push_back({std::cos(angle), std::sin(angle), rng.range(44.0f, 66.0f), rng.unit()});
    }

    const Grid<float> ground = terrain.height;
    const float span = 6.0f * terrain.frame.cell;
    parallel_rows(terrain.height.h, workers, [&](int j) {
        for (int i = 0; i < terrain.height.w; ++i) {
            const Point p = terrain.frame.center(i, j);
            const float ex = (p.x - region.center.x) / region.half_x, ez = (p.z - region.center.z) / region.half_z;
            const float edge = 1.0f - std::pow(std::pow(std::fabs(ex), 2.6f) + std::pow(std::fabs(ez), 2.6f), 1.0f / 2.6f) +
                               0.20f * noise.fbm(p.x / 120.0f + 70.0f, p.z / 120.0f, 3);
            // Areia solta nao se segura em parede: os afluentes do canion cortam o campo sem cobertura.
            const float steep = std::hypot(ground.clamped(i + 3, j) - ground.clamped(i - 3, j),
                                           ground.clamped(i, j + 3) - ground.clamped(i, j - 3)) / span;
            const float zone = smooth(0.0f, 0.30f, edge) * smooth(3.0f, 0.0f, terrain.strata.at(i, j) * 4.0f) *
                               smooth(0.45f, 0.20f, steep);
            if (zone <= 0.0f) continue;
            float sand = 0.0f;
            for (size_t k = 0; k < trains.size(); ++k) sand = std::max(sand, dune_height(trains[k], noise, p, (int)k));
            // Na margem falta areia: sobram dunas soltas, com o chao aparecendo entre elas.
            sand = std::max(0.0f, sand - (1.0f - zone) * 7.0f);
            terrain.height.at(i, j) += sand;
            terrain.dune.at(i, j) = std::max(smooth(0.55f, 0.95f, zone), smooth(0.15f, 0.8f, sand));
            terrain.softness.at(i, j) = 0.0f;
        }
    });
}

}  // namespace worldgen
