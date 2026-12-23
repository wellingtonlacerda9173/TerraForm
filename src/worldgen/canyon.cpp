// Canion no estilo de Valles Marineris e leitos em geral.

#include "worldgen/noise_field.h"
#include "worldgen/random.h"
#include "worldgen/terrain.h"

#include <cmath>
#include <limits>

namespace worldgen {

namespace {

constexpr float kPi = 3.14159265f;

// Quanto o chao ja desceu a `inside` metros da borda: penhasco da rocha de cima, encosta de esporoes e
// talude de detritos no pe.
float wall_drop(float inside, float depth) {
    constexpr float kCap = 11.0f, kCapRun = 4.5f, kSpur = 1.12f, kScree = 0.60f;
    if (inside <= 0.0f) return 0.0f;
    if (inside < kCapRun) return kCap * inside / kCapRun;
    const float scree_from = depth * 0.70f;
    const float spur_run = (scree_from - kCap) / kSpur;
    inside -= kCapRun;
    if (inside < spur_run) return kCap + inside * kSpur;
    return std::min(depth, scree_from + (inside - spur_run) * kScree);
}

struct Tributary {
    std::vector<Point> path;      // da boca, no eixo do canion, ate a cabeceira na planicie
    float mouth_along;
};

// Afluentes alternados dos dois lados. Compridos de proposito: sao as descidas a pe, e o comprimento e'
// o que mantem a rampa abaixo de 30 graus.
std::vector<Tributary> plan_tributaries(const Layout& layout, const std::vector<Point>& axis, float length) {
    Rng rng(layout.seed, 60);
    std::vector<Tributary> tributaries;
    float side = rng.chance(0.5f) ? 1.0f : -1.0f;
    for (float along = 150.0f; along < length - 190.0f; along += rng.range(175.0f, 255.0f)) {
        float walked = 0.0f;
        size_t k = 1;
        while (k + 1 < axis.size() && walked < along) { walked += distance(axis[k - 1], axis[k]); ++k; }
        const Point from = axis[k];
        if (!layout.contains(from, 60.0f)) continue;
        const float heading = std::atan2(axis[k].z - axis[k - 1].z, axis[k].x - axis[k - 1].x);

        // Tenta deste lado e, se esbarrar em lago ou na base, do outro.
        for (int attempt = 0; attempt < 6; ++attempt) {
            const float away = heading + side * (0.5f * kPi + rng.range(-0.45f, 0.45f));
            const float reach = rng.range(250.0f, 330.0f);
            const float curl = (rng.chance(0.5f) ? 1.0f : -1.0f) * rng.range(30.0f, 55.0f);
            std::vector<Point> control = {from};
            for (int step = 1; step <= 4; ++step) {
                const float t = (float)step / 4.0f;
                const float sway = rng.range(-20.0f, 20.0f) + curl * t * t;   // vira cada vez mais ate a cabeceira
                control.push_back({from.x + std::cos(away) * reach * t - std::sin(away) * sway,
                                   from.z + std::sin(away) * reach * t + std::cos(away) * sway});
            }
            const Point head = control.back();
            bool clear = layout.contains(head, 40.0f) && distance(head, layout.landing) > 270.0f &&
                         distance(head, layout.district) > 190.0f;
            // Afluente nao rasga o mar de dunas: a areia acabaria cobrindo os paredoes.
            for (const Point p : control)
                clear = clear && (std::fabs(p.x - layout.dunes.center.x) > layout.dunes.half_x * 0.8f ||
                                  std::fabs(p.z - layout.dunes.center.z) > layout.dunes.half_z * 0.8f);
            for (const Lake& lake : layout.lakes)
                clear = clear && nearest_on_path(control, lake.center).distance > lake.radius * 1.5f + 45.0f;
            side = -side;
            if (!clear) continue;
            tributaries.push_back({smooth_path(control, 8.0f), along});
            break;
        }
    }
    return tributaries;
}

}  // namespace

void carve_canyon(Terrain& terrain, const Layout& layout, float depth, int workers) {
    const NoiseField noise(layout.seed, 61), scallop(layout.seed, 62);
    const std::vector<Point>& axis = layout.canyon;
    float length = 0.0f;
    for (size_t i = 1; i < axis.size(); ++i) length += distance(axis[i - 1], axis[i]);

    // O fundo segue a cota da planicie, nao cada morro da borda; por isso a profundidade e' uma cota.
    auto floor_level = [&](float along) {
        const float closed_end = smooth(length, length - 230.0f, along);
        const float deep = depth * (0.90f + 0.16f * noise.at(along / 330.0f, 0.5f));
        return kPlainLevel - deep * closed_end;
    };

    parallel_rows(terrain.height.h, workers, [&](int j) {
        for (int i = 0; i < terrain.height.w; ++i) {
            const Point p = terrain.frame.center(i, j);
            const Point bent = {p.x + 15.0f * scallop.fbm(p.x / 95.0f, p.z / 95.0f, 3),
                                p.z + 15.0f * scallop.fbm(p.x / 95.0f + 30.0f, p.z / 95.0f, 3)};
            const PathHit hit = nearest_on_path(axis, bent);
            if (hit.distance > 190.0f) continue;
            const float end = smooth(length + 5.0f, length - 200.0f, hit.along);
            const float width = 88.0f + 34.0f * noise.fbm(hit.along / 240.0f + 50.0f, hit.side * 3.0f, 2) +
                                13.0f * scallop.at(hit.along / 62.0f, hit.side * 7.0f + 2.0f);
            const float rim = std::clamp(width, 56.0f, 124.0f) * (0.35f + 0.65f * end);
            // Esporoes: a encosta avanca e recua, mais forte embaixo do que na borda.
            const float spur = 9.0f * scallop.ridged(hit.along / 46.0f, hit.side * 5.0f + hit.distance / 210.0f, 2) - 4.0f;
            float inside = rim - hit.distance;
            if (inside <= -6.0f) continue;
            inside += spur * smooth(0.0f, 24.0f, inside);
            const float floor_y = floor_level(hit.along) + 1.6f * noise.fbm(p.x / 46.0f, p.z / 46.0f, 3);
            float& height = terrain.height.at(i, j);
            const float local_depth = std::max(0.0f, height - floor_y);
            if (inside > 0.0f) height -= wall_drop(inside, local_depth);

            const float wall = smooth(-6.0f, 3.0f, inside);
            terrain.strata.at(i, j) = std::max(terrain.strata.at(i, j), wall);
            terrain.softness.at(i, j) = mix(terrain.softness.at(i, j), 0.30f, wall);
            terrain.max_slope.at(i, j) = mix(terrain.max_slope.at(i, j), 3.5f, wall);
        }
    });

    for (const Tributary& tributary : plan_tributaries(layout, axis, length)) {
        std::vector<ChannelNode> nodes;
        const float reach = nearest_on_path(tributary.path, tributary.path.back()).along;
        const Point head = tributary.path.back();
        const float top = terrain.height.bilinear(terrain.frame.column(head.x), terrain.frame.row(head.z)) - 6.0f;   // cabeceira em anfiteatro
        const float bottom = floor_level(tributary.mouth_along) + 1.0f;
        float walked = 0.0f;
        for (size_t k = 0; k < tributary.path.size(); ++k) {
            if (k > 0) walked += distance(tributary.path[k - 1], tributary.path[k]);
            const float t = walked / reach;
            // Leque raso na boca; perto da cabeceira o fundo encosta suave na planicie, sem ponta.
            const float climb = t < 0.12f ? 0.0f : 1.0f - std::pow((1.0f - t) / 0.88f, 1.35f);
            const float swell = 1.0f + 0.35f * noise.at(walked / 55.0f, tributary.mouth_along);
            nodes.push_back({tributary.path[k], mix(bottom, top, climb), mix(12.0f, 18.0f, t * t) * swell});
        }
        carve_channel(terrain, nodes, 0.95f, 120.0f, layout.seed, workers);
    }
}

void carve_channel(Terrain& terrain, const std::vector<ChannelNode>& nodes, float side_slope, float reach, uint32_t seed,
                   int workers) {
    const NoiseField noise(seed, 65);
    std::vector<Point> path;
    float low_x = std::numeric_limits<float>::max(), low_z = low_x, high_x = -low_x, high_z = -low_x;
    for (const ChannelNode& node : nodes) {
        path.push_back(node.p);
        low_x = std::min(low_x, node.p.x);
        high_x = std::max(high_x, node.p.x);
        low_z = std::min(low_z, node.p.z);
        high_z = std::max(high_z, node.p.z);
    }
    const int i0 = std::max(0, (int)terrain.frame.column(low_x - reach));
    const int i1 = std::min(terrain.height.w - 1, (int)terrain.frame.column(high_x + reach) + 1);
    const int j0 = std::max(0, (int)terrain.frame.row(low_z - reach));
    const int j1 = std::min(terrain.height.h - 1, (int)terrain.frame.row(high_z + reach) + 1);
    parallel_rows(j1 - j0 + 1, workers, [&](int row) {
        const int j = j0 + row;
        for (int i = i0; i <= i1; ++i) {
            const Point p = terrain.frame.center(i, j);
            const Point bent = {p.x + 5.0f * noise.fbm(p.x / 38.0f, p.z / 38.0f, 3),
                                p.z + 5.0f * noise.fbm(p.x / 38.0f + 20.0f, p.z / 38.0f, 3)};
            const PathHit hit = nearest_on_path(path, bent);
            if (hit.distance > reach) continue;
            const ChannelNode& a = nodes[(size_t)hit.segment];
            const ChannelNode& b = nodes[(size_t)hit.segment + 1];
            const float bed = mix(a.bed, b.bed, hit.t);
            const float half = mix(a.half_width, b.half_width, hit.t);
            const float slope = side_slope * (1.0f + 0.35f * noise.fbm(p.x / 70.0f, p.z / 70.0f + 9.0f, 2));
            const float bank = bed + std::max(0.0f, hit.distance - half) * slope;
            float& height = terrain.height.at(i, j);
            if (bank > height + 4.0f) continue;
            height = std::min(height, smooth_min(height, bank, 4.0f));
            // O fundo do vale e' detrito solto: sem camadas, e e' por ele que se desce a pe.
            terrain.strata.at(i, j) *= smooth(half, half + 9.0f, hit.distance);
            // Sobra de penhasco cortada pelo leito vira lamina fina: ali o material assenta.
            float& hold = terrain.max_slope.at(i, j);
            hold = mix(std::min(hold, 1.0f), hold, smooth(half + 20.0f, half + 45.0f, hit.distance));
        }
    });
}

}  // namespace worldgen
