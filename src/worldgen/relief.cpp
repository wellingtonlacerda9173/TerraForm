// Planicies, calota, serras, vulcoes e mesas.

#include "worldgen/mountains.h"
#include "worldgen/noise_field.h"
#include "worldgen/random.h"
#include "worldgen/terrain.h"
#include "world.h"              // kWorldHeight

#include <cmath>

namespace worldgen {

namespace {

constexpr float kWorkCell = 2.0f;
constexpr float kPolarEdge = (float)kWorldHeight * 0.5f;

// Direcao unitaria de `from` ate `p`. Amostrar ruido nela da uma borda irregular que fecha a volta sem
// emenda, o que o angulo nao daria.
Point direction(Point from, Point p, float away) {
    const float inverse = 1.0f / std::max(away, 0.001f);
    return {(p.x - from.x) * inverse, (p.z - from.z) * inverse};
}

float plain_height(const NoiseField& noise, const Layout& layout, Point p) {
    const float x = p.x + 70.0f * noise.fbm(p.x / 520.0f + 3.0f, p.z / 520.0f, 2);
    const float z = p.z + 70.0f * noise.fbm(p.x / 520.0f, p.z / 520.0f + 9.0f, 2);
    const float broad = 10.0f * noise.fbm(x / 1250.0f, z / 1250.0f, 2);
    const float hills = 6.0f * noise.fbm(x / 420.0f + 11.0f, z / 420.0f, 2);
    const float knolls = 3.0f * noise.fbm(x / 145.0f, z / 145.0f + 23.0f, 3);
    const float calm = 1.0f - smooth(210.0f, 430.0f, distance(p, layout.landing));
    return kPlainLevel + broad * (1.0f - 0.75f * calm) + hills * (1.0f - 0.45f * calm) + knolls * (1.0f - 0.30f * calm);
}

}  // namespace

Terrain::Terrain(const Layout& layout) {
    frame = {kWorkCell, layout.half_x(), layout.half_z()};
    const int w = (int)std::ceil((float)layout.columns_x / kWorkCell);
    const int h = (int)std::ceil((float)layout.columns_z / kWorkCell);
    height = Grid<float>(w, h);
    softness = Grid<float>(w, h, 0.30f);
    max_slope = Grid<float>(w, h, 0.70f);
    strata = Grid<float>(w, h);
    volcanic = Grid<float>(w, h);
    dune = Grid<float>(w, h);
    lava = Grid<float>(w, h, -99.0f);
    polar = Grid<float>(w, h);
}

void lay_plains(Terrain& terrain, const Layout& layout, int workers) {
    const NoiseField noise(layout.seed, 10), margin(layout.seed, 11);
    const float landing_level = plain_height(noise, layout, layout.landing);
    parallel_rows(terrain.height.h, workers, [&](int j) {
        for (int i = 0; i < terrain.height.w; ++i) {
            const Point p = terrain.frame.center(i, j);
            float height = plain_height(noise, layout, p);

            // A calota so' existe onde o mapa chega ao extremo norte; a margem recua e avanca em lobos.
            const float reach = 160.0f + 110.0f * margin.fbm(p.x / 390.0f, p.z / 390.0f, 2) +
                                60.0f * margin.fbm(p.x / 140.0f + 40.0f, p.z / 140.0f, 3);
            const float inside = reach - (p.z + kPolarEdge);
            // Rampa de largura variavel: a neve termina no solo, sem degrau acompanhando a borda.
            const float run = 150.0f + 90.0f * margin.at(p.x / 260.0f, p.z / 260.0f + 8.0f);
            height += 11.0f * smooth(-0.5f * run, run, inside) + 2.5f * margin.fbm(p.x / 210.0f, p.z / 90.0f, 2) * smooth(0.0f, 60.0f, inside);
            terrain.polar.at(i, j) = smooth(-12.0f, 45.0f, inside);
            if (inside > 0.0f) terrain.softness.at(i, j) = 0.12f;

            const float pad = 1.0f - smooth(48.0f, 112.0f, distance(p, layout.landing));
            terrain.height.at(i, j) = mix(height, landing_level + 0.35f * noise.at(p.x / 36.0f, p.z / 36.0f), pad);
            terrain.softness.at(i, j) *= 1.0f - 0.9f * pad;
        }
    });
}

void add_ranges(Terrain& terrain, const Layout& layout, int workers) {
    std::vector<MountainPatch> patches(layout.ranges.size());
    parallel_tasks((int)patches.size(), workers, [&](int r) {
        patches[(size_t)r] = raise_mountains(layout.ranges[(size_t)r], layout.district, layout.seed, 20 + 4 * (uint32_t)r);
    });

    const NoiseField bend(layout.seed, 30);
    parallel_rows(terrain.height.h, workers, [&](int j) {
        for (int i = 0; i < terrain.height.w; ++i) {
            const Point p = terrain.frame.center(i, j);
            for (const MountainPatch& patch : patches) {
                // Entorta a leitura em alguns metros: esconde a grade de 4 m da serra.
                const float u = (p.x + 5.0f * bend.fbm(p.x / 34.0f, p.z / 34.0f, 2) - patch.corner.x) / patch.cell;
                const float v = (p.z + 5.0f * bend.fbm(p.x / 34.0f + 7.0f, p.z / 34.0f, 2) - patch.corner.z) / patch.cell;
                if (u < 0.0f || v < 0.0f || u > (float)(patch.height.w - 1) || v > (float)(patch.height.h - 1)) continue;
                const float rise = std::max(0.0f, patch.height.cubic(u, v));
                if (rise <= 0.0f) continue;
                const float rock = smooth(2.0f, 22.0f, rise);
                terrain.height.at(i, j) += rise;
                terrain.softness.at(i, j) = mix(terrain.softness.at(i, j), 1.0f, rock);
                terrain.max_slope.at(i, j) = mix(terrain.max_slope.at(i, j), 0.72f, rock);
            }
        }
    });
}

void add_volcanoes(Terrain& terrain, const Layout& layout, int workers) {
    const NoiseField noise(layout.seed, 40);
    const ShieldVolcano& volcano = layout.volcano;
    const float pit = volcano.caldera * 2.1f;
    const float rim_level = volcano.height * std::pow(1.0f - pit / volcano.radius, 1.3f);

    parallel_rows(terrain.height.h, workers, [&](int j) {
        for (int i = 0; i < terrain.height.w; ++i) {
            const Point p = terrain.frame.center(i, j);
            const float away = distance(p, volcano.center);
            if (away < volcano.radius * 1.5f) {
                const Point d = direction(volcano.center, p, away);
                const float outline = 1.0f + 0.13f * noise.fbm(d.x * 1.7f, d.z * 1.7f, 2);
                const float r = away / (volcano.radius * outline);
                const float cover = 1.0f - smooth(0.88f, 1.22f, r + 0.16f * noise.fbm(p.x / 85.0f, p.z / 85.0f, 3));
                terrain.volcanic.at(i, j) = std::max(terrain.volcanic.at(i, j), cover);
                if (r < 1.0f) {
                    // Derrames antigos: lobos compridos no sentido da encosta, porque o ruido quase nao
                    // muda ao longo do raio.
                    const float stretch = 4.6f + 1.5f * r;
                    const float lobes = noise.fbm(d.x * stretch + 5.0f, d.z * stretch, 3);
                    float shield = volcano.height * std::pow(1.0f - r, 1.3f) + 7.0f * lobes * smooth(1.0f, 0.55f, r) * smooth(0.10f, 0.30f, r);
                    // Caldeira em dois degraus: um abatimento largo e, dentro dele, o lago de lava.
                    const float wobble = 1.0f + 0.16f * noise.fbm(d.x * 1.9f + 20.0f, d.z * 1.9f, 3);
                    const float edge = pit * wobble - away;
                    if (edge > 0.0f) {
                        const float bench = rim_level - std::min(9.0f, edge * 1.1f);
                        const float well = volcano.caldera * (0.6f + 0.4f * wobble) + 5.0f - away;
                        shield = std::min(shield, bench) - (well > 0.0f ? std::min(12.0f, well * 1.7f) : 0.0f);
                    }
                    terrain.height.at(i, j) += shield;
                    terrain.softness.at(i, j) = mix(terrain.softness.at(i, j), 0.34f, smooth(1.0f, 0.8f, r));
                    terrain.max_slope.at(i, j) = mix(terrain.max_slope.at(i, j), away < pit * 1.4f ? 2.6f : 0.80f, smooth(1.0f, 0.9f, r));
                }
            }

            for (const CinderCone& cone : layout.cones) {
                const float reach = distance(p, cone.center);
                if (reach > cone.radius * 2.0f) continue;
                const Point d = direction(cone.center, p, reach);
                const float r = reach / (cone.radius * (1.0f + 0.16f * noise.fbm(d.x * 1.3f + 9.0f, d.z * 1.3f, 2)));
                const float lip = 0.30f + 0.05f * noise.at(d.x * 2.0f, d.z * 2.0f + 5.0f);
                const float flank = std::max(0.0f, (1.0f - r) / (1.0f - lip)) * cone.height;
                const float bowl = cone.height * (1.0f - 0.45f * (lip - r) / lip);
                terrain.height.at(i, j) += r < lip ? bowl : flank;
                terrain.volcanic.at(i, j) = std::max(terrain.volcanic.at(i, j), 1.0f - smooth(0.95f, 1.7f, r + 0.3f * noise.fbm(p.x / 40.0f, p.z / 40.0f, 2)));
            }
        }
    });
}

void add_mesas(Terrain& terrain, const Layout& layout, int workers) {
    const NoiseField shape(layout.seed, 50), rough(layout.seed, 51);
    const Region& region = layout.mesas;
    Rng rng(layout.seed, 52);

    struct Tower { Point center; float radius, height; };
    std::vector<Tower> towers;
    for (float z = -region.half_z; z < region.half_z; z += 62.0f) {
        for (float x = -region.half_x; x < region.half_x; x += 62.0f) {
            const Point center = {region.center.x + x + rng.range(6.0f, 56.0f), region.center.z + z + rng.range(6.0f, 56.0f)};
            const float radius = rng.range(5.0f, 12.0f), height = rng.range(20.0f, 38.0f);
            if (rng.chance(0.42f)) towers.push_back({center, radius, height});
        }
    }

    // Quanto a encosta da mesa ja subiu a `inside` metros da beirada: talude, penhasco, topo plano.
    auto rise = [](float inside, float height) {
        const float talus = height * 0.42f;
        const float run = talus / 0.55f;                       // ~29 graus
        if (inside < -run) return 0.0f;
        if (inside < 0.0f) return talus * (inside + run) / run * (0.5f + 0.5f * (inside + run) / run);
        return talus + (height - talus) * smooth(0.0f, 4.5f, inside);
    };

    parallel_rows(terrain.height.h, workers, [&](int j) {
        for (int i = 0; i < terrain.height.w; ++i) {
            const Point p = terrain.frame.center(i, j);
            const float ex = (p.x - region.center.x) / region.half_x, ez = (p.z - region.center.z) / region.half_z;
            const float inside = 1.0f - std::sqrt(ex * ex + ez * ez) + 0.22f * shape.fbm(p.x / 160.0f, p.z / 160.0f, 2);
            const float zone = smooth(-0.05f, 0.30f, inside) * smooth(80.0f, 150.0f, distance(p, layout.district));
            if (zone <= 0.0f) continue;

            auto field = [&](float x, float z) {
                return shape.fbm(x / 118.0f + 60.0f, z / 118.0f, 4) + 0.10f * rough.fbm(x / 22.0f, z / 22.0f, 2);
            };
            // Valor / inclinacao do campo = distancia aproximada, em metros, ate a beirada. Com ela a
            // encosta tem largura de verdade em vez de seguir o quanto o ruido varia ali.
            const float f = field(p.x, p.z);
            const float gx = (field(p.x + 3.0f, p.z) - field(p.x - 3.0f, p.z)) / 6.0f;
            const float gz = (field(p.x, p.z + 3.0f) - field(p.x, p.z - 3.0f)) / 6.0f;
            const float steep = std::max(std::hypot(gx, gz), 0.0035f);
            const float lower = rise((f - 0.24f) / steep, 25.0f);
            const float upper = rise((f - 0.52f) / steep, 19.0f);
            float top = lower + upper;
            for (const Tower& tower : towers) {
                const float away = distance(p, tower.center);
                if (away > tower.radius + 40.0f) continue;
                const float edge = tower.radius * (1.0f + 0.35f * rough.fbm(p.x / 14.0f, p.z / 14.0f, 2)) - away;
                top = std::max(top, rise(edge, tower.height));
            }
            terrain.height.at(i, j) += top * zone;
            const float cliff = smooth(1.0f, 9.0f, top) * zone;
            terrain.strata.at(i, j) = std::max(terrain.strata.at(i, j), cliff);
            terrain.softness.at(i, j) = mix(terrain.softness.at(i, j), 0.22f, cliff);
            terrain.max_slope.at(i, j) = mix(terrain.max_slope.at(i, j), 6.0f, cliff);
        }
    });
}

void flatten_district(Terrain& terrain, const Layout& layout) {
    constexpr float kFlat = 58.0f, kBlend = 130.0f;   // a caixa dos interiores cabe num raio de 58 m
    const int ci = (int)terrain.frame.column(layout.district.x), cj = (int)terrain.frame.row(layout.district.z);
    const int reach = (int)(kBlend / terrain.frame.cell) + 1;
    float sum = 0.0f;
    int count = 0;
    for (int pass = 0; pass < 2; ++pass) {
        for (int j = std::max(0, cj - reach); j <= std::min(terrain.height.h - 1, cj + reach); ++j) {
            for (int i = std::max(0, ci - reach); i <= std::min(terrain.height.w - 1, ci + reach); ++i) {
                const float away = distance(terrain.frame.center(i, j), layout.district);
                if (away > kBlend) continue;
                if (pass == 0) { sum += terrain.height.at(i, j); ++count; continue; }
                terrain.height.at(i, j) = mix(sum / (float)count, terrain.height.at(i, j), smooth(kFlat, kBlend, away));
                terrain.strata.at(i, j) *= smooth(kFlat, kBlend, away);
            }
        }
    }
}

}  // namespace worldgen
