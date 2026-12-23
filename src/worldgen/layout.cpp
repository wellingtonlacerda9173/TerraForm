#include "worldgen/layout.h"

#include "interiors.h"          // kInteriorDistrictX/Z
#include "worldgen/random.h"

#include <cmath>
#include <limits>

namespace worldgen {

namespace {

constexpr float kPi = 3.14159265f;

// Tres disposicoes de partida. Cada uma vira quatro com o espelhamento, e a semente ainda desloca e
// redimensiona tudo: os lugares sao sempre os mesmos tipos, nunca o mesmo mapa.
struct Template {
    std::vector<Point> main_range;
    std::vector<Point> minor_range;
    Point volcano;
    Point great_crater;
    std::vector<Point> canyon;
    Point frozen_lake;
    Point near_lake;
    Point far_lake;
    Region mesas;
    Region dunes;
};

const Template kTemplates[] = {
    // Serra a nordeste, vulcao a sudeste, canion a sudoeste.
    {{{470, -430}, {720, -375}, {930, -450}, {1110, -400}},
     {{300, 600}, {460, 645}, {610, 600}},
     {1000, 330}, {-960, -385},
     {{-1580, 190}, {-1180, 250}, {-820, 165}, {-480, 330}, {-150, 485}, {120, 470}},
     {-430, -450}, {285, 300}, {-1210, -90},
     {{-790, -85}, 300, 150}, {{-880, 570}, 430, 175}},
    // Serra a sudoeste, vulcao nevado a nordeste, canion a sudeste.
    {{{-1130, 340}, {-900, 425}, {-660, 360}, {-480, 455}},
     {{-420, -560}, {-260, -600}, {-90, -555}},
     {960, -270}, {-880, -330},
     {{1580, 335}, {1180, 255}, {830, 390}, {480, 345}, {190, 490}, {-90, 520}},
     {390, -485}, {-330, 160}, {1360, 60},
     {{680, 620}, 320, 125}, {{-1130, -20}, 340, 145}},
    // Serra e vulcao lado a lado no oeste, canion cortando o norte do leste.
    {{{-1110, -330}, {-900, -420}, {-690, -350}, {-510, -425}},
     {{250, 590}, {420, 640}, {600, 590}},
     {-890, 350}, {900, 250},
     {{1580, -260}, {1200, -335}, {860, -250}, {560, -385}, {250, -405}},
     {-120, -545}, {-250, 320}, {1330, 30},
     {{610, -50}, 280, 145}, {{1150, 585}, 350, 160}},
};

Point jitter(Rng& rng, Point p, float amount) {
    return {p.x + rng.range(-amount, amount), p.z + rng.range(-amount, amount)};
}

std::vector<Point> jitter(Rng& rng, std::vector<Point> path, float amount) {
    for (Point& p : path) p = jitter(rng, p, amount);
    return path;
}

float distance_to_path(const std::vector<Point>& path, Point p) { return nearest_on_path(path, p).distance; }

bool in_region(const Region& region, Point p, float margin) {
    return std::fabs(p.x - region.center.x) < region.half_x + margin &&
           std::fabs(p.z - region.center.z) < region.half_z + margin;
}

// Longe o bastante de tudo que uma cratera deformaria.
bool crater_fits(const Layout& layout, Point p, float radius) {
    if (!layout.contains(p, radius * 0.4f)) return false;
    if (distance(p, layout.landing) < 175.0f + radius) return false;
    if (distance(p, layout.district) < 110.0f + radius) return false;
    if (distance(p, layout.volcano.center) < layout.volcano.radius * 0.95f + radius) return false;
    if (distance(p, layout.great_crater.center) < layout.great_crater.radius * 1.35f + radius) return false;
    if (distance_to_path(layout.canyon, p) < 150.0f + radius) return false;
    if (in_region(layout.mesas, p, radius * 0.3f) || in_region(layout.dunes, p, radius * 0.3f)) return false;
    for (const Lake& lake : layout.lakes)
        if (distance(p, lake.center) < lake.radius * 1.6f + radius * 1.3f) return false;
    for (const CinderCone& cone : layout.cones)
        if (distance(p, cone.center) < cone.radius + radius * 1.4f) return false;
    for (const MountainRange& range : layout.ranges)
        if (distance_to_path(range.spine, p) < range.half_width * 0.85f) return false;
    // Uma encostando na outra acontece; uma dentro da outra apagaria as duas.
    for (const Crater& other : layout.craters)
        if (distance(p, other.center) < std::max(radius, other.radius) * 1.15f + 6.0f) return false;
    return true;
}

void place_cones(Layout& layout, Rng& rng) {
    const int wanted = 2 + rng.below(3);
    for (int attempt = 0; attempt < 400 && (int)layout.cones.size() < wanted; ++attempt) {
        const float angle = rng.range(0.0f, 2.0f * kPi);
        const float reach = layout.volcano.radius * rng.range(0.98f, 1.30f);
        const float radius = rng.range(38.0f, 60.0f);
        const CinderCone cone = {{layout.volcano.center.x + std::cos(angle) * reach,
                                  layout.volcano.center.z + std::sin(angle) * reach},
                                 radius, radius * rng.range(0.40f, 0.50f)};
        if (!layout.contains(cone.center, cone.radius + 25.0f)) continue;
        if (distance(cone.center, layout.landing) < 330.0f) continue;
        if (distance(cone.center, layout.district) < cone.radius + 130.0f) continue;
        if (distance_to_path(layout.canyon, cone.center) < 150.0f + cone.radius) continue;
        bool clear = true;
        for (const Lake& lake : layout.lakes)
            clear = clear && distance(cone.center, lake.center) > lake.radius * 1.7f + cone.radius + 25.0f;
        for (const CinderCone& other : layout.cones)
            clear = clear && distance(cone.center, other.center) > cone.radius + other.radius + 40.0f;
        for (const MountainRange& range : layout.ranges)
            clear = clear && distance_to_path(range.spine, cone.center) > range.half_width * 0.8f;
        if (clear) layout.cones.push_back(cone);
    }
}

void place_craters(Layout& layout, Rng& rng) {
    const int wanted = 9 + rng.below(6);
    for (int attempt = 0; attempt < 4000 && (int)layout.craters.size() < wanted; ++attempt) {
        // Muitas pequenas para poucas grandes, como em qualquer superficie de verdade.
        float radius = 15.0f + 65.0f * std::pow(rng.unit(), 2.2f);
        if (layout.craters.empty()) radius = 45.0f + 0.4f * radius;   // o ninho de criaturas pede uma grande
        const Point center = {rng.range(-layout.half_x(), layout.half_x()),
                              rng.range(-layout.half_z(), layout.half_z())};
        if (!crater_fits(layout, center, radius)) continue;
        const float age = rng.range(0.05f, 0.85f);
        const float freshness = 1.0f - 0.55f * age;
        layout.craters.push_back({center, radius, radius * 0.30f * freshness, radius * 0.085f * freshness, age, false});
    }
    std::stable_sort(layout.craters.begin(), layout.craters.end(),
                     [](const Crater& a, const Crater& b) { return a.age > b.age; });
}

// Rochas em volta da base, espalhadas em todas as direcoes. A primeira e' a cratera do gelo, do lado
// frio.
void place_outcrops(Layout& layout, Rng& rng) {
    constexpr int kCount = 7;
    const float first = -0.5f * kPi + rng.range(-0.6f, 0.6f);
    for (int i = 0; i < kCount; ++i) {
        const float angle = first + (2.0f * kPi * (float)i + rng.range(-1.3f, 1.3f)) / (float)kCount;
        const float reach = i == 0 ? rng.range(125.0f, 145.0f) : rng.range(98.0f, 158.0f);
        layout.outcrops.push_back({layout.landing.x + std::cos(angle) * reach,
                                   layout.landing.z + std::sin(angle) * reach});
    }
}

}  // namespace

Layout make_layout(uint32_t seed, int columns_x, int columns_z, float mountain_height, float volcano_height) {
    Rng rng(seed, 1);
    Layout layout;
    layout.seed = seed;
    layout.columns_x = columns_x;
    layout.columns_z = columns_z;
    layout.flip_x = rng.chance(0.5f);
    layout.flip_z = rng.chance(0.5f);
    const Template& base = kTemplates[rng.below((int)std::size(kTemplates))];

    layout.landing = {rng.range(-32.0f, 32.0f), rng.range(-20.0f, 20.0f)};
    const int district_x = layout.flip_x ? columns_x - 1 - kInteriorDistrictX : kInteriorDistrictX;
    const int district_z = layout.flip_z ? columns_z - 1 - kInteriorDistrictZ : kInteriorDistrictZ;
    layout.district = {(float)district_x + 0.5f - layout.half_x(), (float)district_z + 0.5f - layout.half_z()};

    layout.ranges.push_back({smooth_path(jitter(rng, base.main_range, 40.0f), 20.0f), rng.range(235.0f, 265.0f),
                             mountain_height * rng.range(0.93f, 1.07f)});
    layout.ranges.push_back({smooth_path(jitter(rng, base.minor_range, 30.0f), 20.0f), rng.range(115.0f, 135.0f),
                             mountain_height * rng.range(0.42f, 0.55f)});
    layout.volcano = {jitter(rng, base.volcano, 45.0f), rng.range(375.0f, 420.0f),
                      volcano_height * rng.range(0.95f, 1.08f), rng.range(22.0f, 27.0f)};
    layout.great_crater = {jitter(rng, base.great_crater, 45.0f), rng.range(152.0f, 168.0f), 40.0f, 25.0f, 0.25f, true};
    layout.canyon = smooth_path(jitter(rng, base.canyon, 45.0f), 12.0f);
    layout.mesas = {jitter(rng, base.mesas.center, 30.0f), base.mesas.half_x, base.mesas.half_z};
    layout.dunes = {jitter(rng, base.dunes.center, 30.0f), base.dunes.half_x, base.dunes.half_z};

    layout.lakes.push_back({jitter(rng, base.frozen_lake, 30.0f), rng.range(84.0f, 98.0f), false});
    layout.lakes.push_back({jitter(rng, base.near_lake, 25.0f), rng.range(31.0f, 37.0f), false});
    layout.lakes.push_back({jitter(rng, base.far_lake, 30.0f), rng.range(42.0f, 60.0f), false});

    place_outcrops(layout, rng);
    layout.lakes.push_back({layout.outcrops.front(), 9.0f, true});
    place_cones(layout, rng);
    place_craters(layout, rng);
    return layout;
}

std::vector<Point> smooth_path(const std::vector<Point>& control, float step) {
    std::vector<Point> path;
    const int last = (int)control.size() - 1;
    for (int i = 0; i < last; ++i) {
        const Point a = control[(size_t)std::max(i - 1, 0)], b = control[(size_t)i];
        const Point c = control[(size_t)i + 1], d = control[(size_t)std::min(i + 2, last)];
        const int pieces = std::max(1, (int)std::ceil(distance(b, c) / step));
        for (int k = 0; k < pieces; ++k) {
            const float t = (float)k / (float)pieces, t2 = t * t, t3 = t2 * t;
            auto blend = [&](float pa, float pb, float pc, float pd) {
                return 0.5f * (2.0f * pb + (pc - pa) * t + (2.0f * pa - 5.0f * pb + 4.0f * pc - pd) * t2 +
                               (3.0f * pb - pa - 3.0f * pc + pd) * t3);
            };
            path.push_back({blend(a.x, b.x, c.x, d.x), blend(a.z, b.z, c.z, d.z)});
        }
    }
    path.push_back(control.back());
    return path;
}

PathHit nearest_on_path(const std::vector<Point>& path, Point p) {
    PathHit best = {std::numeric_limits<float>::max(), 0.0f, 1.0f, 0, 0.0f};
    float walked = 0.0f;
    for (int i = 0; i + 1 < (int)path.size(); ++i) {
        const Point a = path[(size_t)i], b = path[(size_t)i + 1];
        const float dx = b.x - a.x, dz = b.z - a.z;
        const float length2 = dx * dx + dz * dz;
        const float t = length2 > 0.0f ? clamp01(((p.x - a.x) * dx + (p.z - a.z) * dz) / length2) : 0.0f;
        const float ox = p.x - a.x - dx * t, oz = p.z - a.z - dz * t;
        const float d2 = ox * ox + oz * oz;
        const float length = std::sqrt(length2);
        if (d2 < best.distance) {
            best = {d2, walked + length * t, dx * oz - dz * ox < 0.0f ? -1.0f : 1.0f, i, t};
        }
        walked += length;
    }
    best.distance = std::sqrt(best.distance);
    return best;
}

}  // namespace worldgen
