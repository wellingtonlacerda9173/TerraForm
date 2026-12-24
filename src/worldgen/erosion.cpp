#include "worldgen/erosion.h"

#include "worldgen/random.h"

#include <cmath>

namespace worldgen {

namespace {

constexpr int kBlock = 128;          // celulas por lado de cada bloco de gotas
constexpr int kLifetime = 56;        // passos de uma celula
constexpr int kBrush = 3;            // raio do desgaste, em celulas

// Uma gota nunca sai de um raio de kLifetime + kBrush do bloco onde nasceu. Rodando os blocos em 4
// cores, dois da mesma cor nunca tocam a mesma celula: paralelo e com resultado fixo.
static_assert(2 * (kLifetime + kBrush + 1) < kBlock, "blocos da mesma cor se sobreporiam");

constexpr float kInertia = 0.12f;
constexpr float kCapacity = 0.34f;
constexpr float kErode = 0.30f;
constexpr float kDeposit = 0.22f;
constexpr float kEvaporate = 0.018f;
constexpr float kGravity = 2.2f;
constexpr float kMaxSpeed = 3.2f;
constexpr float kMinDrop = 0.012f;

struct Brush {
    std::vector<int> dx, dy;
    std::vector<float> weight;

    Brush() {
        float total = 0.0f;
        for (int y = -kBrush; y <= kBrush; ++y) {
            for (int x = -kBrush; x <= kBrush; ++x) {
                const float w = (float)kBrush + 0.5f - std::hypot((float)x, (float)y);
                if (w <= 0.0f) continue;
                dx.push_back(x);
                dy.push_back(y);
                weight.push_back(w);
                total += w;
            }
        }
        for (float& w : weight) w /= total;
    }
};

void run_droplet(Terrain& terrain, const Brush& brush, float x, float y) {
    Grid<float>& height = terrain.height;
    float dir_x = 0.0f, dir_y = 0.0f, speed = 1.0f, water = 1.0f, sediment = 0.0f;
    for (int step = 0; step < kLifetime; ++step) {
        const int xi = (int)x, yi = (int)y;
        if (xi < kBrush || yi < kBrush || xi >= height.w - kBrush - 1 || yi >= height.h - kBrush - 1) return;
        const float u = x - (float)xi, v = y - (float)yi;
        const float a = height.at(xi, yi), b = height.at(xi + 1, yi);
        const float c = height.at(xi, yi + 1), d = height.at(xi + 1, yi + 1);
        const float slope_x = (b - a) * (1.0f - v) + (d - c) * v;
        const float slope_y = (c - a) * (1.0f - u) + (d - b) * u;
        const float here = mix(mix(a, b, u), mix(c, d, u), v);

        dir_x = dir_x * kInertia - slope_x * (1.0f - kInertia);
        dir_y = dir_y * kInertia - slope_y * (1.0f - kInertia);
        const float length = std::hypot(dir_x, dir_y);
        if (length < 1e-4f) return;
        dir_x /= length;
        dir_y /= length;
        const float next_x = x + dir_x, next_y = y + dir_y;
        const int nxi = (int)next_x, nyi = (int)next_y;
        if (nxi < 0 || nyi < 0 || nxi >= height.w - 1 || nyi >= height.h - 1) return;
        const float drop = here - height.bilinear(next_x, next_y);

        const float capacity = std::max(drop, kMinDrop) * speed * water * kCapacity;
        if (drop < 0.0f || sediment > capacity) {
            const float laid = drop < 0.0f ? std::min(-drop, sediment) : (sediment - capacity) * kDeposit;
            sediment -= laid;
            height.at(xi, yi) += laid * (1.0f - u) * (1.0f - v);
            height.at(xi + 1, yi) += laid * u * (1.0f - v);
            height.at(xi, yi + 1) += laid * (1.0f - u) * v;
            height.at(xi + 1, yi + 1) += laid * u * v;
        } else {
            const float cut = std::min((capacity - sediment) * kErode, drop) * terrain.softness.at(xi, yi);
            for (size_t k = 0; k < brush.weight.size(); ++k) height.at(xi + brush.dx[k], yi + brush.dy[k]) -= cut * brush.weight[k];
            sediment += cut;
        }
        speed = std::min(kMaxSpeed, std::sqrt(std::max(0.05f, speed * speed + drop * kGravity)));
        water *= 1.0f - kEvaporate;
        x = next_x;
        y = next_y;
    }
}

}  // namespace

void erode_with_droplets(Terrain& terrain, uint32_t seed, float droplets_per_cell, int workers) {
    const Brush brush;
    const int blocks_x = (terrain.height.w + kBlock - 1) / kBlock;
    const int blocks_y = (terrain.height.h + kBlock - 1) / kBlock;
    for (int color = 0; color < 4; ++color) {
        std::vector<Point> blocks;
        for (int by = color / 2; by < blocks_y; by += 2)
            for (int bx = color % 2; bx < blocks_x; bx += 2) blocks.push_back({(float)bx, (float)by});
        parallel_tasks((int)blocks.size(), workers, [&](int k) {
            const int bx = (int)blocks[(size_t)k].x, by = (int)blocks[(size_t)k].z;
            Rng rng(seed, 5000 + (uint32_t)(by * blocks_x + bx));
            const int count = (int)(droplets_per_cell * (float)(kBlock * kBlock));
            for (int n = 0; n < count; ++n) {
                const float x = ((float)bx + rng.unit()) * (float)kBlock, y = ((float)by + rng.unit()) * (float)kBlock;
                if (x < (float)terrain.height.w && y < (float)terrain.height.h) run_droplet(terrain, brush, x, y);
            }
        });
    }
}

void settle_slopes(Terrain& terrain, int passes, int workers) {
    constexpr float kFlow = 0.10f;   // com 8 vizinhas, acima de 0,125 a conta oscila
    Grid<float> next = terrain.height;
    const float cell = terrain.frame.cell;
    for (int pass = 0; pass < passes; ++pass) {
        const Grid<float>& height = terrain.height;
        parallel_rows(height.h, workers, [&](int y) {
            for (int x = 0; x < height.w; ++x) {
                const float here = height.at(x, y), hold = terrain.max_slope.at(x, y);
                float change = 0.0f;
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        if ((dx == 0 && dy == 0) || !height.inside(x + dx, y + dy)) continue;
                        // Limite medio das duas: o que uma perde e' exatamente o que a outra ganha.
                        const float limit = 0.5f * (hold + terrain.max_slope.at(x + dx, y + dy)) * cell * ((dx != 0 && dy != 0) ? 1.41421356f : 1.0f);
                        const float difference = height.at(x + dx, y + dy) - here;
                        if (difference > limit) change += difference - limit;
                        else if (difference < -limit) change += difference + limit;
                    }
                }
                next.at(x, y) = here + change * kFlow;
            }
        });
        std::swap(terrain.height, next);
    }
}

}  // namespace worldgen
