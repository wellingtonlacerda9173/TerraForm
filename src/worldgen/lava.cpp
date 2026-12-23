// Lago de lava da caldeira e rios que descem a encosta do vulcao.

#include "worldgen/noise_field.h"
#include "worldgen/random.h"
#include "worldgen/terrain.h"

#include <cmath>

namespace worldgen {

namespace {

constexpr float kStep = 6.0f;

Point downhill(const Terrain& terrain, Point p) {
    constexpr float kReach = 9.0f;   // olha longe: a lava ignora a ondulacao miuda
    auto level = [&](float x, float z) { return terrain.height.bilinear(terrain.frame.column(x), terrain.frame.row(z)); };
    const float dx = level(p.x - kReach, p.z) - level(p.x + kReach, p.z);
    const float dz = level(p.x, p.z - kReach) - level(p.x, p.z + kReach);
    const float length = std::hypot(dx, dz);
    return length > 0.001f ? Point{dx / length, dz / length} : Point{0.0f, 0.0f};
}

void fill_caldera(Terrain& terrain, const ShieldVolcano& volcano) {
    const int reach = (int)(volcano.caldera * 1.5f / terrain.frame.cell);
    const int ci = (int)terrain.frame.column(volcano.center.x), cj = (int)terrain.frame.row(volcano.center.z);
    if (!terrain.height.inside(ci - reach, cj - reach) || !terrain.height.inside(ci + reach, cj + reach)) return;
    float level = 0.0f;
    int count = 0;
    for (int j = cj - 4; j <= cj + 4; ++j)
        for (int i = ci - 4; i <= ci + 4; ++i) { level += terrain.height.at(i, j); ++count; }
    level = level / (float)count + 1.4f;
    for (int j = cj - reach; j <= cj + reach; ++j) {
        for (int i = ci - reach; i <= ci + reach; ++i) {
            float& height = terrain.height.at(i, j);
            terrain.lava.at(i, j) = std::max(terrain.lava.at(i, j), level - height);
            height = std::max(height, level);
        }
    }
}

// Poca onde o derrame parou. A crosta em volta e' mais alta que a lava, como na frente de um derrame.
void add_lobe(Terrain& terrain, const NoiseField& noise, Point center, float radius) {
    const float level = terrain.height.bilinear(terrain.frame.column(center.x), terrain.frame.row(center.z)) + 0.3f;
    const int reach = (int)(radius * 2.4f / terrain.frame.cell) + 1;
    const int ci = (int)terrain.frame.column(center.x), cj = (int)terrain.frame.row(center.z);
    for (int j = std::max(0, cj - reach); j <= std::min(terrain.height.h - 1, cj + reach); ++j) {
        for (int i = std::max(0, ci - reach); i <= std::min(terrain.height.w - 1, ci + reach); ++i) {
            const Point p = terrain.frame.center(i, j);
            const float inside = radius * (1.0f + 0.30f * noise.fbm(p.x / 21.0f, p.z / 21.0f, 2)) - distance(p, center);
            float& height = terrain.height.at(i, j);
            if (inside > 0.0f) {
                height = level;
            } else if (inside > -radius) {
                const float crust = level + 1.1f * smooth(0.0f, -2.5f, inside);
                height = mix(crust, height, smooth(-3.0f, -radius, inside));
            }
            terrain.lava.at(i, j) = std::max(terrain.lava.at(i, j), inside);
            terrain.volcanic.at(i, j) = std::max(terrain.volcanic.at(i, j), smooth(-radius, -radius * 0.4f, inside));
        }
    }
}

}  // namespace

void pour_lava(Terrain& terrain, const Layout& layout, int workers) {
    Rng rng(layout.seed, 95);
    const NoiseField noise(layout.seed, 96);
    const ShieldVolcano& volcano = layout.volcano;
    if (!layout.contains(volcano.center, volcano.caldera * 3.0f)) return;   // mundo pequeno: sem vulcao
    fill_caldera(terrain, volcano);

    const int rivers = 2 + rng.below(2);
    // O primeiro desce para o lado da base: e' o brilho que se ve' de longe a' noite.
    const float toward_base = std::atan2(layout.landing.z - volcano.center.z, layout.landing.x - volcano.center.x);
    for (int river = 0; river < rivers; ++river) {
        const float angle = toward_base + (river == 0 ? rng.range(-0.35f, 0.35f)
                                                      : 6.2831853f * ((float)river + rng.range(-0.22f, 0.22f)) / (float)rivers);
        const float start = volcano.caldera * 2.1f + rng.range(14.0f, 40.0f);
        Point p = {volcano.center.x + std::cos(angle) * start, volcano.center.z + std::sin(angle) * start};
        Point heading = {std::cos(angle), std::sin(angle)};

        std::vector<ChannelNode> nodes;
        float bed = 1e9f;
        for (int step = 0; step < 90 && layout.contains(p, 40.0f); ++step) {
            const float level = terrain.height.bilinear(terrain.frame.column(p.x), terrain.frame.row(p.z));
            bed = std::min(bed - 0.02f, level - 1.3f);
            const float width = 2.6f + 0.045f * (float)step + 1.6f * noise.at((float)step * 0.13f, (float)river * 9.0f);
            nodes.push_back({p, bed, std::max(1.8f, width)});
            if (distance(p, volcano.center) > volcano.radius * 1.04f) break;
            const Point down = downhill(terrain, p);
            const float sway = 0.55f * noise.at(p.x / 60.0f, p.z / 60.0f + (float)river * 5.0f);
            heading = {0.55f * heading.x + 0.45f * down.x - sway * heading.z, 0.55f * heading.z + 0.45f * down.z + sway * heading.x};
            const float length = std::max(0.001f, std::hypot(heading.x, heading.z));
            heading = {heading.x / length, heading.z / length};
            p = {p.x + heading.x * kStep, p.z + heading.z * kStep};
        }
        if (nodes.size() < 16) continue;
        carve_channel(terrain, nodes, 0.75f, 26.0f, layout.seed + 11, workers);

        // O trecho final ja esfriou: a poca da frente fica separada do rio por uma crosta de basalto.
        const size_t molten = nodes.size() - 6;
        std::vector<Point> path;
        for (size_t k = 0; k < molten; ++k) path.push_back(nodes[k].p);
        const NoiseField edge(layout.seed + 11, 65);   // o mesmo desvio que carve_channel usa no leito
        for (size_t k = 0; k < molten; ++k) {
            const int ci = (int)terrain.frame.column(nodes[k].p.x), cj = (int)terrain.frame.row(nodes[k].p.z);
            for (int j = cj - 9; j <= cj + 9; ++j) {
                for (int i = ci - 9; i <= ci + 9; ++i) {
                    if (!terrain.height.inside(i, j)) continue;
                    const Point q = terrain.frame.center(i, j);
                    const Point bent = {q.x + 5.0f * edge.fbm(q.x / 38.0f, q.z / 38.0f, 3),
                                        q.z + 5.0f * edge.fbm(q.x / 38.0f + 20.0f, q.z / 38.0f, 3)};
                    const PathHit hit = nearest_on_path(path, bent);
                    const float half = mix(nodes[(size_t)hit.segment].half_width, nodes[(size_t)hit.segment + 1].half_width, hit.t);
                    terrain.lava.at(i, j) = std::max(terrain.lava.at(i, j), half - hit.distance);
                }
            }
        }
        add_lobe(terrain, noise, nodes.back().p, rng.range(11.0f, 14.0f));
    }
}

}  // namespace worldgen
