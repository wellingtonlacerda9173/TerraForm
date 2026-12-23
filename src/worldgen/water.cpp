#include "worldgen/water.h"

#include "worldgen/drainage.h"
#include "worldgen/noise_field.h"

#include <cmath>
#include <queue>

namespace worldgen {

namespace {

constexpr int kCoarse = 2;                       // a drenagem roda em celulas de 4 m
constexpr float kHeadArea = 15000.0f;            // m2 de captacao para um vale comecar
constexpr float kMouthArea = 52000.0f;           // e para valer a pena chegar ate a foz
constexpr float kBranchArea = 34000.0f;
constexpr size_t kMaxValleys = 26;

// 0 no centro, 1 na margem. Irregular, mas sem ilhas: a margem e' uma volta so'.
float shore_distance(const NoiseField& noise, const Lake& lake, Point p) {
    const float away = distance(p, lake.center);
    const float dx = away > 0.0f ? (p.x - lake.center.x) / away : 0.0f;
    const float dz = away > 0.0f ? (p.z - lake.center.z) / away : 0.0f;
    const float x = lake.center.x * 0.013f + dx * 0.9f, z = lake.center.z * 0.013f + dz * 0.9f;
    const float outline = 1.0f + (lake.always_frozen ? 0.10f : 0.26f) * noise.fbm(x, z, 3) +
                          0.05f * noise.fbm(p.x / 19.0f, p.z / 19.0f, 2);
    return away / (lake.radius * outline);
}

struct Valley {
    std::vector<int> cells;      // da foz para a nascente
};

}  // namespace

std::vector<float> choose_lake_levels(const Terrain& terrain, const Layout& layout) {
    std::vector<float> levels;
    for (const Lake& lake : layout.lakes) {
        std::vector<float> around;
        const float inner = lake.always_frozen ? 0.0f : 1.05f, outer = lake.always_frozen ? 1.0f : 1.55f;
        const int reach = (int)(lake.radius * outer / terrain.frame.cell) + 1;
        const int ci = (int)terrain.frame.column(lake.center.x), cj = (int)terrain.frame.row(lake.center.z);
        for (int j = cj - reach; j <= cj + reach; ++j) {
            for (int i = ci - reach; i <= ci + reach; ++i) {
                if (!terrain.height.inside(i, j)) continue;
                const float r = distance(terrain.frame.center(i, j), lake.center) / lake.radius;
                if (r >= inner && r <= outer) around.push_back(terrain.height.at(i, j));
            }
        }
        if (around.empty()) { levels.push_back(kPlainLevel); continue; }
        const size_t pick = lake.always_frozen ? around.size() / 2 : around.size() / 7;
        std::nth_element(around.begin(), around.begin() + (std::ptrdiff_t)pick, around.end());
        const float level = around[pick] + (lake.always_frozen ? 0.4f : -1.0f);
        levels.push_back(std::round(level * 4.0f) * 0.25f);   // o mapa guarda passos de 0,25 m
    }
    return levels;
}

void shape_lakes(Terrain& terrain, const Layout& layout, const std::vector<float>& levels) {
    const NoiseField noise(layout.seed, 90);
    for (size_t k = 0; k < layout.lakes.size(); ++k) {
        const Lake& lake = layout.lakes[k];
        const float level = levels[k];
        // Alem da praia o aterro se desfaz aos poucos: cortado num raio fixo, virava um degrau em linha.
        const float fade = std::max(30.0f, lake.radius * 0.7f);
        const int reach = (int)((lake.radius * 2.0f + fade) * 1.4f / terrain.frame.cell) + 1;
        const int ci = (int)terrain.frame.column(lake.center.x), cj = (int)terrain.frame.row(lake.center.z);
        for (int j = std::max(0, cj - reach); j <= std::min(terrain.height.h - 1, cj + reach); ++j) {
            for (int i = std::max(0, ci - reach); i <= std::min(terrain.height.w - 1, ci + reach); ++i) {
                const float r = shore_distance(noise, lake, terrain.frame.center(i, j));
                const float from_shore = (r - 1.0f) * lake.radius;
                if (from_shore > lake.radius + fade) continue;
                float& height = terrain.height.at(i, j);
                if (from_shore < 0.0f) {
                    height = std::min(height, level - std::min(2.5f, 0.35f - from_shore * 0.12f));
                } else {
                    // Praia: sobe devagar a partir da agua e so' depois encontra o relevo natural.
                    const float beach = level + 0.55f + from_shore * 0.07f;
                    const float natural = smooth(0.0f, lake.radius * 0.75f, from_shore);
                    const float banked = std::max(level + 0.55f, mix(beach, height, natural));
                    height = mix(banked, height, smooth(lake.radius, lake.radius + fade, from_shore));
                }
                terrain.strata.at(i, j) *= smooth(1.0f, 1.5f, r);
                if (r < 1.0f) terrain.softness.at(i, j) = 0.0f;
            }
        }
    }
}

void carve_valleys(Terrain& terrain, const Layout& layout, const std::vector<float>& levels, int workers) {
    const NoiseField noise(layout.seed, 91), meander(layout.seed, 92);
    const Frame frame = {terrain.frame.cell * kCoarse, terrain.frame.half_x, terrain.frame.half_z};
    Grid<float> height(terrain.height.w / kCoarse, terrain.height.h / kCoarse);
    Grid<uint8_t> outlet(height.w, height.h);
    parallel_rows(height.h, workers, [&](int j) {
        for (int i = 0; i < height.w; ++i) {
            float sum = 0.0f;
            for (int k = 0; k < kCoarse * kCoarse; ++k) sum += terrain.height.at(i * kCoarse + k % kCoarse, j * kCoarse + k / kCoarse);
            height.at(i, j) = sum / (float)(kCoarse * kCoarse);
            const Point p = frame.center(i, j);
            for (const Lake& lake : layout.lakes)
                if (distance(p, lake.center) < lake.radius * 1.4f && shore_distance(noise, lake, p) < 0.95f) outlet.at(i, j) = 1;
        }
    });
    for (const Point p : layout.canyon) {
        const int ci = (int)frame.column(p.x), cj = (int)frame.row(p.z);
        for (int j = cj - 5; j <= cj + 5; ++j)
            for (int i = ci - 5; i <= ci + 5; ++i)
                if (height.inside(i, j)) outlet.at(i, j) = 1;
    }

    const float landing_level = terrain.height.bilinear(terrain.frame.column(layout.landing.x), terrain.frame.row(layout.landing.z));
    Drainage drainage;
    route_water(height, outlet, layout.seed + 93, drainage);
    std::vector<float> area(height.cells.size(), frame.cell * frame.cell);
    std::vector<int> main_donor(height.cells.size(), -1);
    for (size_t k = drainage.order.size(); k-- > 0;) {
        const int cell = drainage.order[k], down = drainage.receiver[(size_t)cell];
        if (down < 0) continue;
        area[(size_t)down] += area[(size_t)cell];
        if (main_donor[(size_t)down] < 0 || area[(size_t)cell] > area[(size_t)main_donor[(size_t)down]]) main_donor[(size_t)down] = cell;
    }

    // Tronco: da foz para cima, sempre pelo maior afluente. Os outros afluentes grandes viram ramos.
    using Mouth = std::pair<float, int>;
    std::priority_queue<Mouth> mouths;
    for (const int cell : drainage.order) {
        const int down = drainage.receiver[(size_t)cell];
        if (down >= 0 && drainage.receiver[(size_t)down] < 0 && area[(size_t)cell] > kMouthArea) mouths.push({area[(size_t)cell], cell});
    }
    std::vector<Valley> valleys;
    while (!mouths.empty() && valleys.size() < kMaxValleys) {
        int cell = mouths.top().second;
        mouths.pop();
        Valley valley;
        if (drainage.receiver[(size_t)cell] >= 0) valley.cells.push_back(drainage.receiver[(size_t)cell]);
        while (cell >= 0 && area[(size_t)cell] > kHeadArea) {
            valley.cells.push_back(cell);
            const int up = main_donor[(size_t)cell];
            const int x = cell % height.w, y = cell / height.w;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    if (!height.inside(x + dx, y + dy)) continue;
                    const int other = cell + dy * height.w + dx;
                    if (other != up && drainage.receiver[(size_t)other] == cell && area[(size_t)other] > kBranchArea) mouths.push({area[(size_t)other], other});
                }
            }
            cell = up;
        }
        if (valley.cells.size() > 32) valleys.push_back(std::move(valley));
    }

    for (const Valley& valley : valleys) {
        std::vector<Point> path;
        for (const int cell : valley.cells) path.push_back(frame.center(cell % height.w, cell / height.w));
        // A drenagem anda de celula em celula; a media tira os dentes e o ruido devolve o meandro.
        for (int pass = 0; pass < 10; ++pass) {
            std::vector<Point> eased = path;
            for (size_t k = 1; k + 1 < path.size(); ++k) {
                eased[k] = {0.25f * path[k - 1].x + 0.5f * path[k].x + 0.25f * path[k + 1].x,
                            0.25f * path[k - 1].z + 0.5f * path[k].z + 0.25f * path[k + 1].z};
            }
            path.swap(eased);
        }

        std::vector<ChannelNode> nodes;
        for (size_t k = 0; k < path.size(); k += 3) {
            const int cell = valley.cells[k];
            const float flow = area[(size_t)cell] / kHeadArea;
            const float half = std::clamp(3.6f * std::pow(flow, 0.45f), 3.5f, 15.0f);
            const float swing = half * 1.6f * std::min(1.0f, (float)k / 12.0f);
            const Point p = {path[k].x + swing * meander.fbm(path[k].x / (half * 9.0f), path[k].z / (half * 9.0f), 2),
                             path[k].z + swing * meander.fbm(path[k].x / (half * 9.0f) + 33.0f, path[k].z / (half * 9.0f), 2)};
            // Na serra o vale ja existe; na planicie e' o rio que precisa abrir caminho.
            const float mountain = smooth(0.5f, 0.9f, terrain.softness.bilinear(terrain.frame.column(p.x), terrain.frame.row(p.z)));
            const float depth = std::clamp(1.5f * std::pow(flow, 0.42f), 1.5f, 8.0f) * (1.0f - 0.65f * mountain);
            nodes.push_back({p, drainage.filled[(size_t)cell] - depth, half});
        }
        if (nodes.size() < 2) continue;
        // A agua so' desce: da nascente (fim da lista) ate a foz.
        for (size_t k = nodes.size() - 1; k-- > 0;) nodes[k].bed = std::min(nodes[k].bed, nodes[k + 1].bed);
        for (ChannelNode& node : nodes) {
            const float near_base = 1.0f - smooth(150.0f, 260.0f, distance(node.p, layout.landing));
            node.bed = mix(node.bed, std::max(node.bed, landing_level - 3.0f), near_base);
        }
        for (const ChannelNode& node : nodes) {
            for (size_t l = 0; l < layout.lakes.size(); ++l) {
                if (distance(node.p, layout.lakes[l].center) > layout.lakes[l].radius * 1.6f) continue;
                for (ChannelNode& low : nodes) low.bed = std::max(low.bed, levels[l] + 0.5f);
            }
        }
        carve_channel(terrain, nodes, 0.38f, 64.0f, layout.seed + 7, workers);
    }
}

}  // namespace worldgen
