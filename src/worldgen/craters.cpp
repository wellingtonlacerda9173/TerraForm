// Crateras de impacto, da grande a's de poucos metros, e as rochas em volta da base.

#include "worldgen/noise_field.h"
#include "worldgen/random.h"
#include "worldgen/terrain.h"

#include <cmath>

namespace worldgen {

namespace {

// Raio relativo em cada direcao: soma de ondas, irregular e sem quinas.
struct Outline {
    float phase[8];
    explicit Outline(Rng rng) {
        for (float& p : phase) p = rng.range(0.0f, 6.2831853f);
    }
    float at(float angle) const {
        float sum = 0.0f;
        for (int k = 0; k < 8; ++k) sum += std::sin((float)(k + 2) * angle + phase[k]) / (float)(k + 2);
        return 1.0f + 0.065f * sum;
    }
};

}  // namespace

void stamp_crater(Terrain& terrain, const Crater& crater, uint32_t seed) {
    // Ruido proprio por cratera, senao todas teriam a mesma borda torta.
    const NoiseField noise(seed, 70 + (uint32_t)(int)(crater.center.x * 7.0f + crater.center.z * 131.0f));
    const Outline shape(Rng(seed, 77 + (uint32_t)(int)(crater.center.x * 11.0f + crater.center.z * 137.0f)));
    const float reach = crater.radius * 2.7f;
    const int i0 = std::max(0, (int)terrain.frame.column(crater.center.x - reach));
    const int i1 = std::min(terrain.height.w - 1, (int)terrain.frame.column(crater.center.x + reach) + 1);
    const int j0 = std::max(0, (int)terrain.frame.row(crater.center.z - reach));
    const int j1 = std::min(terrain.height.h - 1, (int)terrain.frame.row(crater.center.z + reach) + 1);
    const float floor_edge = crater.central_peak ? 0.50f : mix(0.10f, 0.42f, crater.age);

    for (int j = j0; j <= j1; ++j) {
        for (int i = i0; i <= i1; ++i) {
            const Point p = terrain.frame.center(i, j);
            const float away = distance(p, crater.center);
            if (away > reach) continue;
            const float dx = away > 0.0f ? (p.x - crater.center.x) / away : 0.0f;
            const float dz = away > 0.0f ? (p.z - crater.center.z) / away : 0.0f;
            const float outline = shape.at(std::atan2(dz, dx)) +
                                  0.025f * noise.fbm(p.x / (crater.radius * 0.30f), p.z / (crater.radius * 0.30f), 2);
            const float q = away / (crater.radius * outline);
            // A borda sobe e desce ao longo da volta e quase some em um lado: ninguem ve' um anel perfeito.
            const float crest = crater.rim * std::clamp(0.85f + 0.75f * noise.fbm(dx * 1.1f + 13.0f, dz * 1.1f, 2), 0.25f, 1.5f);

            float rise;
            if (q < 1.0f) {
                float climb = clamp01((q - floor_edge) / (1.0f - floor_edge));
                if (crater.central_peak) {
                    // Terracos de escorregamento na parede da cratera grande, quebrados pelo ruido.
                    const float slump = std::sin(climb * 14.0f + 2.5f * noise.fbm(dx * 2.3f, dz * 2.3f + 7.0f, 2));
                    climb = clamp01(climb + 0.035f * slump * smooth(0.0f, 0.3f, climb) * smooth(1.0f, 0.7f, climb));
                }
                const float bowl = std::pow(climb, mix(1.9f, 1.5f, crater.age));
                rise = mix(-crater.depth, crest, bowl);
                if (crater.central_peak) {
                    const float peak = away / (crater.radius * 0.24f * (1.0f + 0.5f * noise.fbm(p.x / 26.0f, p.z / 26.0f, 2)));
                    rise += 19.0f * std::exp(-peak * peak * 1.6f) * (0.75f + 0.5f * noise.ridged(p.x / 34.0f, p.z / 34.0f, 3));
                }
            } else {
                // Manto de detritos: cai com a distancia, em raios.
                const float rays = 1.0f + 0.7f * noise.fbm(dx * 4.0f + 0.25f * q * dx, dz * 4.0f + 0.25f * q * dz, 3);
                rise = crest * std::pow(q, -3.4f) * smooth(2.6f, 1.2f, q) * (q < 1.12f ? 1.0f : std::max(0.25f, rays));
            }
            // Dentro, o relevo antigo quase desaparece: o impacto escavou tudo.
            float& height = terrain.height.at(i, j);
            height += rise;
            const float wall = smooth(1.45f, 0.95f, q);
            terrain.softness.at(i, j) = mix(terrain.softness.at(i, j), 0.75f, wall);
            terrain.max_slope.at(i, j) = mix(terrain.max_slope.at(i, j), 1.6f, wall);
            terrain.strata.at(i, j) = std::max(terrain.strata.at(i, j) * smooth(0.6f, 1.2f, q),
                                               crater.radius > 40.0f ? 0.55f * smooth(0.75f, 0.92f, q) * smooth(1.05f, 0.98f, q) : 0.0f);
        }
    }
}

void add_rock_knolls(Terrain& terrain, const Layout& layout) {
    Rng rng(layout.seed, 75);
    const NoiseField noise(layout.seed, 76);
    for (size_t k = 0; k < layout.outcrops.size(); ++k) {
        const Point center = layout.outcrops[k];
        if (k == 0) {
            // Funda e com borda alta: a sombra permanente guarda gelo mesmo na latitude da base.
            stamp_crater(terrain, {center, 24.0f, 7.0f, 2.2f, 0.25f, false}, layout.seed);
            continue;
        }
        if (k % 3 == 1) {
            const float radius = rng.range(15.0f, 24.0f);
            stamp_crater(terrain, {center, radius, radius * 0.24f, radius * 0.11f, 0.35f, false}, layout.seed);
            continue;
        }
        // Laje de rocha que a erosao do entorno deixou de pe: alongada, com um lado ingreme.
        const float heading = rng.range(0.0f, 6.2831853f), size = rng.range(15.0f, 24.0f), tall = rng.range(4.0f, 7.5f);
        const float c = std::cos(heading), s = std::sin(heading);
        const int span = (int)(size * 2.2f / terrain.frame.cell);
        const int ci = (int)terrain.frame.column(center.x), cj = (int)terrain.frame.row(center.z);
        for (int j = std::max(0, cj - span); j <= std::min(terrain.height.h - 1, cj + span); ++j) {
            for (int i = std::max(0, ci - span); i <= std::min(terrain.height.w - 1, ci + span); ++i) {
                const Point p = terrain.frame.center(i, j);
                const float u = ((p.x - center.x) * c + (p.z - center.z) * s) / size;
                const float v = (-(p.x - center.x) * s + (p.z - center.z) * c) / (size * 0.55f);
                const float r = std::sqrt(u * u + v * v) + 0.38f * noise.fbm(p.x / 17.0f, p.z / 17.0f, 3);
                const float rise = tall * smooth(1.25f, v > 0.0f ? 0.15f : 0.75f, r);
                terrain.height.at(i, j) += rise;
                const float rock = smooth(0.3f, 1.6f, rise);
                terrain.softness.at(i, j) = mix(terrain.softness.at(i, j), 0.15f, rock);
                terrain.max_slope.at(i, j) = mix(terrain.max_slope.at(i, j), 1.3f, rock);
            }
        }
    }
}

void scatter_small_craters(Terrain& terrain, const Layout& layout) {
    Rng rng(layout.seed, 78);
    const int count = (int)((float)layout.columns_x * (float)layout.columns_z / 11000.0f);
    for (int k = 0; k < count; ++k) {
        const Point center = {rng.range(-layout.half_x(), layout.half_x()), rng.range(-layout.half_z(), layout.half_z())};
        const float radius = 3.5f + 12.0f * std::pow(rng.unit(), 3.0f);
        const float age = rng.range(0.25f, 1.0f);
        if (distance(center, layout.landing) < 62.0f + radius) continue;
        if (distance(center, layout.district) < 70.0f + radius) continue;
        const int i = (int)terrain.frame.column(center.x), j = (int)terrain.frame.row(center.z);
        if (!terrain.height.inside(i, j)) continue;
        // Encosta, areia solta, calota e derrame novo nao guardam cratera pequena.
        if (terrain.dune.at(i, j) > 0.1f || terrain.strata.at(i, j) > 0.1f || terrain.softness.at(i, j) > 0.6f) continue;
        if (terrain.volcanic.at(i, j) > 0.5f && !rng.chance(0.3f)) continue;
        bool wet = false;
        for (const Lake& lake : layout.lakes) wet = wet || distance(center, lake.center) < lake.radius * 1.35f + radius * 2.0f;
        if (wet) continue;
        const float strength = 1.0f - 0.7f * age;
        stamp_crater(terrain, {center, radius, radius * 0.22f * strength, radius * 0.075f * strength, age, false}, layout.seed);
    }
}

}  // namespace worldgen
