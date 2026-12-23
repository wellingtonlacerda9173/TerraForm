// Minerio em afloramentos: poucos, alongados, onde a rocha esta exposta.

#include "worldgen/noise_field.h"
#include "worldgen/random.h"
#include "worldgen/surface.h"

#include <cmath>
#include <iterator>

namespace worldgen {

namespace {

// Onde cada minerio prefere aparecer. Altura em metros sobre a planicie; os pesos somam a' nota do lugar.
struct OreRule {
    Block block;
    float share;            // abundancia relativa
    float low, high;        // faixa de altura preferida
    float cold;             // > 0 pede frio
    float volcanic;         // > 0 pede vulcao por perto
    float iron_side;        // +1 na provincia do ferro, -1 fora dela
};

const OreRule kRules[] = {
    {Block::Iron,    1.00f,   4.0f, 170.0f, 0.0f, 0.0f,  1.0f},   // serra
    {Block::Coal,    0.62f, -95.0f,   8.0f, 0.0f, 0.0f,  0.0f},   // baixadas e parede do canion
    {Block::Copper,  0.80f, -25.0f, 120.0f, 0.0f, 0.0f, -1.0f},   // encosta longe do ferro
    {Block::Crystal, 0.75f,  45.0f, 400.0f, 1.0f, 0.0f,  0.0f},   // alto e frio
    {Block::Metal,   0.10f,   0.0f, 200.0f, 0.0f, 1.0f,  0.0f},   // raro, perto de vulcao
};

float band(float v, float low, float high, float soft) {
    return smooth(low - soft, low, v) * smooth(high + soft, high, v);
}

bool buildable(const Surface& surface, int x, int z) {
    if (!surface.ground.inside(x, z) || surface.object.at(x, z) != Block::Air) return false;
    const Block ground = surface.ground.at(x, z);
    return ground != Block::Water && ground != Block::Ice && ground != Block::Lava;
}

// Faz o afloramento crescer ao longo da curva de nivel, que e' como uma camada de rocha corta a encosta.
// Devolve quantas colunas couberam.
int grow_vein(Surface& surface, Rng& rng, Point start, Block block, int size) {
    float x = surface.frame.column(start.x), z = surface.frame.row(start.z);
    float heading = rng.range(0.0f, 6.2831853f);
    const int cx = (int)std::lround(x), cz = (int)std::lround(z);
    if (!surface.height.inside(cx, cz)) return 0;
    const float gx = (float)(surface.height.clamped(cx + 3, cz) - surface.height.clamped(cx - 3, cz));
    const float gz = (float)(surface.height.clamped(cx, cz + 3) - surface.height.clamped(cx, cz - 3));
    if (std::hypot(gx, gz) > 2.0f) heading = std::atan2(gx, -gz) + rng.range(-0.35f, 0.35f);

    int placed = 0;
    auto put = [&](float px, float pz) {
        const int ix = (int)std::lround(px), iz = (int)std::lround(pz);
        if (placed >= size || !buildable(surface, ix, iz)) return;
        surface.object.at(ix, iz) = block;
        ++placed;
    };
    for (int step = 0; step < size * 2 && placed < size; ++step) {
        put(x, z);
        // Mais grosso no meio que nas pontas.
        const float middle = 1.0f - std::fabs((float)placed / (float)size - 0.5f) * 2.0f;
        if (rng.chance(0.25f + 0.55f * middle)) put(x - std::sin(heading), z + std::cos(heading));
        if (rng.chance(0.35f * middle)) put(x + std::sin(heading), z - std::cos(heading));
        heading += rng.range(-0.32f, 0.32f);
        x += std::cos(heading);
        z += std::sin(heading);
    }
    return placed;
}

// Os que o jogador precisa nos primeiros minutos, repartidos pelas rochas em volta da base.
void place_starters(Surface& surface, const Layout& layout, Rng& rng) {
    constexpr Block kStarters[] = {Block::Iron, Block::Copper, Block::Coal, Block::Iron, Block::Copper,
                                   Block::Iron, Block::Coal, Block::Crystal, Block::Iron, Block::Copper};
    const int rocks = (int)layout.outcrops.size() - 1;   // a primeira e' a cratera do gelo
    for (int k = 0; k < (int)std::size(kStarters); ++k) {
        const Point rock = layout.outcrops[(size_t)(1 + k % rocks)];
        const int size = 9 + rng.below(9);
        for (int attempt = 0; attempt < 40; ++attempt) {
            const float angle = rng.range(0.0f, 6.2831853f), away = rng.range(4.0f, 20.0f);
            const Point p = {rock.x + std::cos(angle) * away, rock.z + std::sin(angle) * away};
            const int x = (int)surface.frame.column(p.x), z = (int)surface.frame.row(p.z);
            if (!surface.slope.inside(x, z)) continue;
            // Prefere a encosta da rocha; desiste do capricho nas ultimas tentativas.
            if (attempt < 30 && (surface.slope.at(x, z) < 0.14f || surface.slope.at(x, z) > 0.85f)) continue;
            if (grow_vein(surface, rng, p, kStarters[k], size) >= 5) break;
        }
    }
}

}  // namespace

void place_ore(Surface& surface, const Terrain& terrain, const Layout& layout, float coverage) {
    Rng rng(layout.seed, 110);
    const NoiseField province(layout.seed, 111), pockets(layout.seed, 112);
    place_starters(surface, layout, rng);

    // Um candidato por quadra: espalha sem amontoar e sem deixar a grade aparecer, porque cada quadra
    // escolhe a rocha mais exposta entre varios sorteios.
    constexpr float kBlockSize = 27.0f;
    constexpr int kTries = 7;
    struct Candidate { Point p; float score; Block block; };
    std::vector<Candidate> candidates;
    for (float bz = -layout.half_z(); bz < layout.half_z(); bz += kBlockSize) {
        for (float bx = -layout.half_x(); bx < layout.half_x(); bx += kBlockSize) {
            Candidate best = {{0.0f, 0.0f}, 0.0f, Block::Air};
            for (int attempt = 0; attempt < kTries; ++attempt) {
                const Point p = {bx + rng.unit() * kBlockSize, bz + rng.unit() * kBlockSize};
                const float luck = rng.range(0.75f, 1.25f);
                const int x = (int)surface.frame.column(p.x), z = (int)surface.frame.row(p.z);
                if (!surface.slope.inside(x, z) || !buildable(surface, x, z)) continue;
                if (distance(p, layout.landing) < 90.0f || distance(p, layout.district) < 75.0f) continue;
                const float u = terrain.frame.column(p.x), v = terrain.frame.row(p.z);
                if (terrain.dune.bilinear(u, v) > 0.2f) continue;
                // Rocha exposta e ainda alcancavel: nem planicie, nem paredao.
                const float exposed = 0.05f + smooth(0.16f, 0.46f, surface.slope.at(x, z)) * smooth(1.5f, 0.9f, surface.slope.at(x, z)) +
                                      0.45f * terrain.strata.bilinear(u, v);
                const float level = surface.level(x, z) - kPlainLevel;
                const float iron = province.fbm(p.x / 520.0f, p.z / 520.0f, 2) * 2.2f;
                for (const OreRule& rule : kRules) {
                    float fit = rule.share * band(level, rule.low, rule.high, 22.0f);
                    fit *= 1.0f + 0.85f * std::clamp(iron, -1.0f, 1.0f) * rule.iron_side;
                    if (rule.cold > 0.0f) fit *= smooth(0.56f, 0.72f, coldness(layout, p, surface.level(x, z)));
                    if (rule.volcanic > 0.0f) fit *= 0.15f + 3.0f * terrain.volcanic.bilinear(u, v);
                    // Bolsoes: a mesma encosta tem trechos ricos e trechos vazios.
                    const float pocket = 0.55f + 0.9f * pockets.fbm(p.x / 95.0f + (float)rule.block * 13.0f, p.z / 95.0f, 2);
                    const float score = exposed * fit * std::max(0.0f, pocket) * luck;
                    if (score > best.score) best = {p, score, rule.block};
                }
            }
            if (best.block != Block::Air) candidates.push_back(best);
        }
    }

    constexpr float kAverageVein = 11.5f;
    const size_t wanted = (size_t)(coverage * (float)layout.columns_x * (float)layout.columns_z / kAverageVein);
    std::stable_sort(candidates.begin(), candidates.end(),
                     [](const Candidate& a, const Candidate& b) { return a.score > b.score; });
    if (candidates.size() > wanted) candidates.resize(wanted);
    for (const Candidate& candidate : candidates) {
        const int size = candidate.block == Block::Metal ? 5 + rng.below(4) : 6 + rng.below(14);
        grow_vein(surface, rng, candidate.p, candidate.block, size);
    }
}

}  // namespace worldgen
