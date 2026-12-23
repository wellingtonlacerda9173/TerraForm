#include "worldgen/mountains.h"

#include "worldgen/drainage.h"
#include "worldgen/noise_field.h"
#include "worldgen/random.h"

#include <cmath>

namespace worldgen {

namespace {

constexpr float kCell = 4.0f;
constexpr int kSteps = 90;
constexpr float kUpliftPerStep = 4.6f;
// Quanto a agua corta por passo: maior = vales mais fundos e serra mais baixa.
constexpr float kIncision = 0.062f;
// Encosta mais ingreme que a rocha sustenta. Fica abaixo de 45 graus para a serra ser escalavel a pe.
constexpr float kMaxSlope = 0.80f;

}  // namespace

MountainPatch raise_mountains(const MountainRange& range, Point keep_flat, uint32_t seed, uint32_t stream) {
    const NoiseField outline(seed, stream), relief(seed, stream + 1), rough(seed, stream + 2);

    Point low = range.spine.front(), high = low;
    for (const Point p : range.spine) {
        low = {std::min(low.x, p.x), std::min(low.z, p.z)};
        high = {std::max(high.x, p.x), std::max(high.z, p.z)};
    }
    const float margin = range.half_width * 1.25f;
    MountainPatch patch;
    patch.cell = kCell;
    patch.corner = {low.x - margin, low.z - margin};
    const int w = (int)((high.x - low.x + 2.0f * margin) / kCell) + 1;
    const int h = (int)((high.z - low.z + 2.0f * margin) / kCell) + 1;
    patch.height = Grid<float>(w, h);

    float length = 0.0f;
    for (size_t i = 1; i < range.spine.size(); ++i) length += distance(range.spine[i - 1], range.spine[i]);

    Grid<float> uplift(w, h);
    for (int j = 0; j < h; ++j) {
        for (int i = 0; i < w; ++i) {
            const Point p = {patch.corner.x + (float)i * kCell, patch.corner.z + (float)j * kCell};
            const Point bent = {p.x + 46.0f * outline.fbm(p.x / 230.0f, p.z / 230.0f, 3),
                                p.z + 46.0f * outline.fbm(p.x / 230.0f + 40.0f, p.z / 230.0f - 70.0f, 3)};
            const PathHit hit = nearest_on_path(range.spine, bent);
            const float along = hit.along / length;
            // Um macico principal fora do meio e um colo: serra de altura constante parece um muro.
            const float crest = 0.62f + 0.38f * std::exp(-std::pow((along - 0.40f) / 0.20f, 2.0f)) +
                                0.20f * relief.at(hit.along / 170.0f, 0.5f);
            const float across = 1.0f - smooth(0.10f, 1.0f, hit.distance / range.half_width);
            const float rock = 0.80f + 0.45f * relief.fbm(p.x / 120.0f, p.z / 120.0f, 3);
            const float quiet = smooth(70.0f, 190.0f, distance(p, keep_flat));
            uplift.at(i, j) = std::max(0.0f, across * crest * rock * quiet);
            if (uplift.at(i, j) > 0.02f) patch.height.at(i, j) = 1.0f + 1.5f * rough.fbm(p.x / 26.0f, p.z / 26.0f, 3);
        }
    }

    Grid<uint8_t> outlet(w, h);
    for (size_t i = 0; i < outlet.cells.size(); ++i) outlet.cells[i] = uplift.cells[i] <= 0.02f;

    Drainage drainage;
    std::vector<float> area(patch.height.cells.size());
    for (int step = 0; step < kSteps; ++step) {
        route_water(patch.height, outlet, seed + (uint32_t)stream, drainage);
        std::fill(area.begin(), area.end(), kCell * kCell);
        for (size_t k = drainage.order.size(); k-- > 0;) {
            const int cell = drainage.order[k], down = drainage.receiver[(size_t)cell];
            if (down >= 0) area[(size_t)down] += area[(size_t)cell];
        }
        // Solucao implicita, da foz para a nascente (Braun e Willett, 2013): estavel com passo grande.
        for (const int cell : drainage.order) {
            const int down = drainage.receiver[(size_t)cell];
            if (down < 0) continue;
            const float run = kCell * drainage.step_length(cell, down);
            const float cut = kIncision * std::sqrt(area[(size_t)cell]) / run;
            const float base = patch.height.cells[(size_t)down];
            float& height = patch.height.cells[(size_t)cell];
            height = (height + kUpliftPerStep * uplift.cells[(size_t)cell] + cut * base) / (1.0f + cut);
            height = std::min(height, base + kMaxSlope * run);
        }
    }

    const float top = *std::max_element(patch.height.cells.begin(), patch.height.cells.end());
    const float scale = range.peak / std::max(top, 1.0f);
    for (float& height : patch.height.cells) height *= scale;
    return patch;
}

}  // namespace worldgen
