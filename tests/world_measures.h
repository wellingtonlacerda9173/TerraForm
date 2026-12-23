#pragma once

// Medidas do mundo gerado, para os testes de test_mundo.cpp. Tudo aqui olha so' para o World pronto,
// como um jogador faria: nenhuma medida confia no que o gerador diz que construiu.

#include "world.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace measure {

struct Tile {
    int x = 0;
    int z = 0;
};

inline float distance(Tile a, Tile b) { return std::hypot((float)(a.x - b.x), (float)(a.z - b.z)); }

constexpr int kSides[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}};

inline float meters(const World& world, int x, int z) {
    return (float)world.height_at(std::clamp(x, 0, world.w - 1), std::clamp(z, 0, world.h - 1)) * 0.25f;
}

// Inclinacao em graus numa base de 4 m: a escada de 0,25 m do heightmap nao conta como ladeira.
inline float slope_degrees(const World& world, int x, int z) {
    const float dx = 0.25f * (meters(world, x + 2, z) - meters(world, x - 2, z));
    const float dz = 0.25f * (meters(world, x, z + 2) - meters(world, x, z - 2));
    return std::atan(std::hypot(dx, dz)) * 57.29578f;
}

struct Slopes {
    float median;
    float steep_percent;   // acima de 48 graus
};

inline Slopes slopes(const World& world) {
    std::vector<float> values;
    values.reserve(world.heightmap.size());
    for (int z = 0; z < world.h; ++z)
        for (int x = 0; x < world.w; ++x) values.push_back(slope_degrees(world, x, z));
    const auto steep = std::count_if(values.begin(), values.end(), [](float v) { return v > 48.0f; });
    const auto middle = values.begin() + (std::ptrdiff_t)(values.size() / 2);
    std::nth_element(values.begin(), middle, values.end());
    return {*middle, 100.0f * (float)steep / (float)values.size()};
}

// Colunas alcancaveis a pe a partir de `from`: degrau de ate 1 m por metro (45 graus), sem agua nem lava.
inline std::vector<uint8_t> walkable_from(const World& world, Tile from) {
    std::vector<uint8_t> reached(world.heightmap.size());
    std::vector<int> frontier = {from.z * world.w + from.x};
    reached[(size_t)frontier.back()] = 1;
    while (!frontier.empty()) {
        const int x = frontier.back() % world.w, z = frontier.back() / world.w;
        frontier.pop_back();
        for (int side = 0; side < 4; ++side) {
            const int nx = x + kSides[side][0], nz = z + kSides[side][1];
            if (!world.in_bounds(nx, nz)) continue;
            const size_t next = (size_t)nz * (size_t)world.w + (size_t)nx;
            if (reached[next] || world.ground[next] == Block::Water || world.ground[next] == Block::Lava) continue;
            if (std::abs(world.height_at(nx, nz) - world.height_at(x, z)) > 4) continue;
            reached[next] = 1;
            frontier.push_back((int)next);
        }
    }
    return reached;
}

inline float reachable_percent(const World& world, const std::vector<uint8_t>& reached) {
    size_t dry = 0, walked = 0;
    for (size_t i = 0; i < reached.size(); ++i) {
        if (world.ground[i] == Block::Water) continue;
        ++dry;
        walked += reached[i];
    }
    return 100.0f * (float)walked / (float)dry;
}

// Junta as colunas vizinhas (inclusive na diagonal) em que `belongs(indice)` vale.
template <class Belongs>
std::vector<std::vector<Tile>> patches(const World& world, const Belongs& belongs) {
    std::vector<std::vector<Tile>> found;
    std::vector<uint8_t> seen(world.heightmap.size());
    for (int z = 0; z < world.h; ++z) {
        for (int x = 0; x < world.w; ++x) {
            const size_t start = (size_t)z * (size_t)world.w + (size_t)x;
            if (seen[start] || !belongs(start)) continue;
            seen[start] = 1;
            std::vector<Tile> patch = {{x, z}};
            for (size_t k = 0; k < patch.size(); ++k) {
                const Tile tile = patch[k];
                for (const auto& side : kSides) {
                    const Tile next = {tile.x + side[0], tile.z + side[1]};
                    if (!world.in_bounds(next.x, next.z)) continue;
                    const size_t i = (size_t)next.z * (size_t)world.w + (size_t)next.x;
                    if (seen[i] || !belongs(i)) continue;
                    seen[i] = 1;
                    patch.push_back(next);
                }
            }
            found.push_back(std::move(patch));
        }
    }
    return found;
}

inline float nearest_distance(const std::vector<Tile>& patch, Tile from) {
    float nearest = 1e9f;
    for (const Tile tile : patch) nearest = std::min(nearest, distance(tile, from));
    return nearest;
}

inline bool is_ore(Block block) {
    return block == Block::Coal || block == Block::Iron || block == Block::Copper || block == Block::Crystal || block == Block::Metal;
}

// Veios de um minerio que um jogador a pe' encontra a ate `radius` metros de `from`.
inline int veins_near(const World& world, const std::vector<uint8_t>& reached, Block block, Tile from, float radius) {
    int count = 0;
    for (const auto& vein : patches(world, [&](size_t i) { return world.tiles[i] == block; }))
        count += vein.size() >= 5 && nearest_distance(vein, from) <= radius &&
                 reached[(size_t)vein.front().z * (size_t)world.w + (size_t)vein.front().x];
    return count;
}

struct Basin {
    Tile center;
    float width;        // menor das duas medidas da caixa que a contem
    size_t tiles;
    bool level;         // toda na mesma cota
};

// Lagos, congelados ou nao.
inline std::vector<Basin> basins(const World& world) {
    std::vector<Basin> found;
    for (const auto& patch : patches(world, [&](size_t i) { return world.ground[i] == Block::Water || world.ground[i] == Block::Ice; })) {
        if (patch.size() < 40) continue;
        Tile low = patch.front(), high = low;
        bool level = true;
        for (const Tile tile : patch) {
            low = {std::min(low.x, tile.x), std::min(low.z, tile.z)};
            high = {std::max(high.x, tile.x), std::max(high.z, tile.z)};
            level = level && world.height_at(tile.x, tile.z) == world.height_at(patch.front().x, patch.front().z);
        }
        found.push_back({{(low.x + high.x) / 2, (low.z + high.z) / 2},
                         (float)std::min(high.x - low.x, high.z - low.z) + 1.0f, patch.size(), level});
    }
    return found;
}

// Quadrados de `side` metros com no maximo `relief` metros de desnivel, alcancaveis e secos, distantes
// `apart` um do outro. Guloso: basta para dizer se existem tantos.
inline std::vector<Tile> flat_areas(const World& world, const std::vector<uint8_t>& reached, int side, float relief, float apart) {
    std::vector<Tile> found;
    for (int z = side; z < world.h - side; z += side / 2) {
        for (int x = side; x < world.w - side; x += side / 2) {
            const bool spaced = std::all_of(found.begin(), found.end(), [&](Tile other) { return distance(other, {x, z}) >= apart; });
            if (!spaced) continue;
            int low = world.height_at(x, z), high = low;
            bool dry = true;
            for (int dz = -side / 2; dz <= side / 2; ++dz) {
                for (int dx = -side / 2; dx <= side / 2; ++dx) {
                    low = std::min(low, (int)world.height_at(x + dx, z + dz));
                    high = std::max(high, (int)world.height_at(x + dx, z + dz));
                    const Block ground = world.get_ground(x + dx, z + dz);
                    dry = dry && ground != Block::Water && ground != Block::Ice && ground != Block::Lava;
                }
            }
            if (dry && (float)(high - low) * 0.25f <= relief && reached[(size_t)z * (size_t)world.w + (size_t)x]) found.push_back({x, z});
        }
    }
    return found;
}

// Maior desnivel entre duas colunas a `run` metros uma da outra: a altura de uma parede.
inline float tallest_wall(const World& world, Tile low, Tile high, int run) {
    float tallest = 0.0f;
    for (int z = std::max(run, low.z); z < std::min(world.h - run, high.z); z += 2) {
        for (int x = std::max(run, low.x); x < std::min(world.w - run, high.x); x += 2) {
            tallest = std::max({tallest, std::fabs(meters(world, x + run, z) - meters(world, x - run, z)),
                                std::fabs(meters(world, x, z + run) - meters(world, x, z - run))});
        }
    }
    return tallest;
}

// Descidas a pe' num corte do terreno: faixas de chao continuo, nunca mais ingremes que `max_degrees`,
// que ligam a cota `top` a' cota `bottom`. `inside(indice)` limita a busca ao lugar.
template <class Inside>
int descents(const World& world, float top, float bottom, float max_degrees, const Inside& inside) {
    // Alisa em 3 x 3 antes de medir: o pe' do jogador nao sente o degrau de 0,25 m.
    auto gentle = [&](int x, int z) {
        auto eased = [&](int cx, int cz) {
            float sum = 0.0f;
            for (int dz = -1; dz <= 1; ++dz)
                for (int dx = -1; dx <= 1; ++dx) sum += meters(world, cx + dx, cz + dz);
            return sum / 9.0f;
        };
        const float gx = 0.25f * (eased(x + 2, z) - eased(x - 2, z)), gz = 0.25f * (eased(x, z + 2) - eased(x, z - 2));
        return std::atan(std::hypot(gx, gz)) * 57.29578f <= max_degrees;
    };
    int count = 0;
    for (const auto& band : patches(world, [&](size_t i) {
             if (!inside(i)) return false;
             const float level = (float)world.heightmap[i] * 0.25f;
             return level <= top && level >= bottom && gentle((int)(i % (size_t)world.w), (int)(i / (size_t)world.w));
         })) {
        bool from_top = false, to_bottom = false;
        for (const Tile tile : band) {
            const float level = meters(world, tile.x, tile.z);
            from_top = from_top || level > top - 1.5f;
            to_bottom = to_bottom || level < bottom + 1.5f;
        }
        count += from_top && to_bottom;
    }
    return count;
}

}  // namespace measure
