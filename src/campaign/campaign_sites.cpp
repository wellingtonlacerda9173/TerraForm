#include "campaign/campaign_sites.h"

#include "interiors.h"
#include "math_core.h"
#include "world.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>

namespace campaign {

// ============================================================================ caminho a pe'

bool walkable(const World& world, int x, int z) {
    if (!world.in_bounds(x, z)) return false;
    const Block ground = world.get_ground(x, z);
    if (ground == Block::Water || ground == Block::Lava) return false;
    return get_block_height(object_block_at(world, x, z)) <= 0.0f && world.stack_height_at(x, z) == 0;
}

// Mais folgado que o do gerador (4): 0,75 m por coluna nos dois eixos da' 47 graus na diagonal, e a
// fisica escorrega a partir de 48. Com 4, o caminho subia ladeira que ninguem sobe andando.
// Atravessar a encosta tambem escorrega: conta a inclinacao inteira do lugar, nao so' a do passo.
static bool gentle(const World& world, int x, int z) {
    constexpr float kMaxSlope = 4.2f;       // passos de 0,25 m por coluna: 46 graus
    if (x < 1 || z < 1 || x >= world.w - 1 || z >= world.h - 1) return false;
    const float across = (float)(world.height_at(x + 1, z) - world.height_at(x - 1, z)) * 0.5f;
    const float along = (float)(world.height_at(x, z + 1) - world.height_at(x, z - 1)) * 0.5f;
    return across * across + along * along <= kMaxSlope * kMaxSlope;
}

bool can_step(const World& world, int x, int z, int next_x, int next_z) {
    constexpr int kMaxRise = 3;
    return walkable(world, next_x, next_z) && gentle(world, next_x, next_z) &&
           std::abs(world.height_at(next_x, next_z) - world.height_at(x, z)) <= kMaxRise;
}

WalkField walk_from(const World& world, int x, int z) {
    WalkField field;
    field.w = world.w;
    field.h = world.h;
    field.steps.assign((size_t)world.w * world.h, WalkField::kFar);
    if (!world.in_bounds(x, z)) return field;
    std::vector<int> frontier = {z * world.w + x}, next;
    field.steps[frontier[0]] = 0;
    for (uint16_t distance = 1; !frontier.empty() && distance < WalkField::kFar; ++distance) {
        next.clear();
        for (const int cell : frontier) {
            const int cx = cell % world.w, cz = cell / world.w;
            constexpr int kSides[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            for (const auto& side : kSides) {
                const int nx = cx + side[0], nz = cz + side[1];
                if (nx < 0 || nz < 0 || nx >= world.w || nz >= world.h) continue;
                const int neighbor = nz * world.w + nx;
                if (field.steps[neighbor] != WalkField::kFar || !can_step(world, cx, cz, nx, nz)) continue;
                field.steps[neighbor] = distance;
                next.push_back(neighbor);
            }
        }
        frontier.swap(next);
    }
    return field;
}

// ============================================================================ escolha dos lugares

namespace {

struct Candidate {
    int x = 0, z = 0;
    int rough = 0;        // desnivel em volta, em passos de 0,25 m
    int height = 0;
    float base = 0;       // em linha reta ate' a base
    float path = 0;       // andando
};

float hash01(int x, int z, unsigned salt) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)z * 668265263u + salt * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xFFFFFF) / 16777216.0f;
}

float distance(int ax, int az, int bx, int bz) { return std::hypot((float)(ax - bx), (float)(az - bz)); }

class SiteFinder {
public:
    SiteFinder(const World& world, int base_x, int base_z)
        : m_world(world), m_base_x(base_x), m_base_z(base_z), m_walk(walk_from(world, base_x, base_z + 34)) {
        find_lava();
        collect_candidates();
    }

    Sites run(const Sites* known) {
        near_base();
        const SitePos ice = place_ice();
        place_lander(ice);
        place_aurora();
        place_far();
        if (known) {
            for (int i = 1; i < kSiteCount; ++i)
                if ((*known)[(size_t)i].valid()) m_sites[(size_t)i] = (*known)[(size_t)i];
            m_taken.clear();
            for (int i = 1; i <= (int)Site::Seeder; ++i) m_taken.push_back({m_sites[(size_t)i].x, m_sites[(size_t)i].z});
        }
        place_companions();
        return m_sites;
    }

private:
    static constexpr int kGrid = 8, kLavaCell = 8;

    void find_lava() {
        m_lava_w = m_world.w / kLavaCell + 1;
        m_lava_h = m_world.h / kLavaCell + 1;
        m_lava.assign((size_t)m_lava_w * m_lava_h, 0);
        for (int z = 0; z < m_world.h; ++z)
            for (int x = 0; x < m_world.w; ++x)
                if (m_world.ground[(size_t)z * m_world.w + x] == Block::Lava)
                    ++m_lava[(size_t)(z / kLavaCell) * m_lava_w + x / kLavaCell];
    }

    bool lava_within(int x, int z, int meters) const {
        const int reach = meters / kLavaCell + 1, cx = x / kLavaCell, cz = z / kLavaCell;
        for (int dz = -reach; dz <= reach; ++dz)
            for (int dx = -reach; dx <= reach; ++dx) {
                const int lx = cx + dx, lz = cz + dz;
                if (lx >= 0 && lz >= 0 && lx < m_lava_w && lz < m_lava_h && m_lava[(size_t)lz * m_lava_w + lx]) return true;
            }
        return false;
    }

    // Chao firme, alcancavel e livre num raio; devolve o desnivel, ou -1.
    int roughness(int x, int z, int radius, bool allow_ice) const {
        int low = std::numeric_limits<int>::max(), high = std::numeric_limits<int>::min();
        for (int dz = -radius; dz <= radius; ++dz)
            for (int dx = -radius; dx <= radius; ++dx) {
                const int tx = x + dx, tz = z + dz;
                if (m_walk.at(tx, tz) == WalkField::kFar) return -1;
                if (!allow_ice && m_world.get_ground(tx, tz) == Block::Ice) return -1;
                const int height = m_world.height_at(tx, tz);
                low = std::min(low, height);
                high = std::max(high, height);
            }
        return high - low;
    }

    bool reserved(int x, int z) const {
        int cx = 0, cz = 0;
        interior_district_center(cx, cz);
        return distance(x, z, cx, cz) < 130.0f;
    }

    bool describe(int x, int z, int radius, bool allow_ice, Candidate& out) const {
        if (reserved(x, z)) return false;
        const int rough = roughness(x, z, radius, allow_ice);
        if (rough < 0) return false;
        out = {x, z, rough, m_world.height_at(x, z), distance(x, z, m_base_x, m_base_z), (float)m_walk.at(x, z)};
        return true;
    }

    void collect_candidates() {
        for (int z = 16; z < m_world.h - 16; z += kGrid)
            for (int x = 16; x < m_world.w - 16; x += kGrid) {
                Candidate c;
                if (m_walk.at(x, z) == WalkField::kFar || !describe(x, z, 3, false, c)) continue;
                if (c.rough <= 12 && !lava_within(x, z, 12)) m_candidates.push_back(c);
            }
    }

    void put(Site site, int x, int z) {
        m_sites[(int)site] = {(int16_t)x, (int16_t)z};
        m_taken.push_back({x, z});
    }

    float nearest_taken(int x, int z) const {
        float best = 1e9f;
        for (const auto& [tx, tz] : m_taken) best = std::min(best, distance(x, z, tx, tz));
        return best;
    }

    using Score = std::function<float(const Candidate&)>;   // menor e' melhor; negativo nao serve

    // O melhor candidato do mapa, longe `apart` metros dos ja' escolhidos. Se nada servir, afrouxa: um
    // mundo dificil tem um lugar pior, nunca uma missao sem lugar.
    void place(Site site, float apart, const Score& score) {
        for (int relaxed = 0; relaxed < 4; ++relaxed) {
            const Candidate* best = nullptr;
            float best_score = std::numeric_limits<float>::max();
            for (const Candidate& c : m_candidates) {
                if (relaxed == 0 && c.rough > 6) continue;
                float s = score(c);
                if (s < 0.0f) {
                    if (relaxed < 3) continue;
                    s = std::fabs(c.path - 300.0f);
                }
                if (s >= best_score || nearest_taken(c.x, c.z) < apart / (float)(1 << relaxed)) continue;
                best = &c;
                best_score = s;
            }
            if (!best) continue;
            put(site, best->x, best->z);
            return;
        }
        put(site, m_base_x, m_base_z + 38);
    }

    // Lugar livre entre `near` e `far` metros de (x, z), de preferencia para o lado de (to_x, to_z).
    bool place_beside(Site site, int x, int z, float near, float far, int to_x, int to_z, float apart, bool allow_ice = false) {
        const float length = std::max(1.0f, distance(x, z, to_x, to_z));
        const float dir_x = (float)(to_x - x) / length, dir_z = (float)(to_z - z) / length;
        for (int max_rough : {2, 4, 8, 16}) {
            float best_score = std::numeric_limits<float>::max();
            int best_x = 0, best_z = 0;
            const int reach = (int)std::ceil(far);
            for (int dz = -reach; dz <= reach; ++dz)
                for (int dx = -reach; dx <= reach; ++dx) {
                    const float d = std::hypot((float)dx, (float)dz);
                    if (d < near || d > far) continue;
                    const float side = d > 0.0f ? (dx * dir_x + dz * dir_z) / d : 0.0f;
                    const float s = (1.0f - side) * 6.0f + std::fabs(d - (near + far) * 0.5f) * 0.3f + hash01(x + dx, z + dz, m_world.seed + 7u) * 2.0f;
                    if (s >= best_score) continue;
                    Candidate c;
                    if (!describe(x + dx, z + dz, 1, allow_ice, c) || c.rough > max_rough) continue;
                    if (nearest_taken(c.x, c.z) < apart || lava_within(c.x, c.z, 10)) continue;
                    best_score = s;
                    best_x = c.x;
                    best_z = c.z;
                }
            if (best_score == std::numeric_limits<float>::max()) continue;
            put(site, best_x, best_z);
            return true;
        }
        return false;
    }

    void near_base() {
        m_sites[(int)Site::Base] = {(int16_t)m_base_x, (int16_t)(m_base_z + 34)};
        // Ao lado da eclusa sul: e' a primeira coisa que se ve' ao chegar.
        if (!place_beside(Site::Panel, m_base_x + 4, m_base_z + 32, 0.0f, 3.0f, m_base_x + 8, m_base_z + 32, 0.0f))
            put(Site::Panel, m_base_x + 3, m_base_z + 34);
        if (!place_beside(Site::Supplies, m_base_x - 7, m_base_z + 36, 0.0f, 4.0f, m_base_x - 12, m_base_z + 36, 7.0f))
            put(Site::Supplies, m_base_x - 7, m_base_z + 36);
        for (int i = 0; i < 3; ++i) {
            const float angle = kPi * (0.28f + 2.0f / 3.0f * (float)i);
            const int x = m_base_x + (int)std::lround(std::cos(angle) * 54.0f);
            const int z = m_base_z + (int)std::lround(std::sin(angle) * 54.0f);
            const Site site = (Site)((int)Site::Post1 + i);
            if (!place_beside(site, x, z, 0.0f, 14.0f, x, z, 20.0f)) put(site, x, z);
        }
    }

    // A mancha de gelo mais perto de onde se anda; sem gelo, neve, que rende gelo do mesmo jeito.
    SitePos place_ice() {
        for (const Block kind : {Block::Ice, Block::Snow}) {
            float best = std::numeric_limits<float>::max();
            int best_x = 0, best_z = 0;
            for (int z = 8; z < m_world.h - 8; z += 3)
                for (int x = 8; x < m_world.w - 8; x += 3) {
                    if (m_world.get_ground(x, z) != kind || m_walk.at(x, z) == WalkField::kFar) continue;
                    const float path = m_walk.at(x, z);
                    if (path >= best || path < 60.0f || reserved(x, z)) continue;
                    int count = 0;
                    for (int dz = -4; dz <= 4; ++dz)
                        for (int dx = -4; dx <= 4; ++dx)
                            count += m_world.get_ground(x + dx, z + dz) == kind && m_walk.at(x + dx, z + dz) != WalkField::kFar;
                    if (count < 45 || lava_within(x, z, 12)) continue;
                    best = path;
                    best_x = x;
                    best_z = z;
                }
            if (best == std::numeric_limits<float>::max()) continue;
            put(Site::Ice, best_x, best_z);
            if (!place_beside(Site::Cargo, best_x, best_z, 14.0f, 28.0f, m_base_x, m_base_z, 10.0f))
                place(Site::Cargo, 20.0f, [&](const Candidate& c) { return c.path < 60.0f ? -1.0f : c.path; });
            return m_sites[(int)Site::Ice];
        }
        place(Site::Ice, 40.0f, [](const Candidate& c) { return c.path < 90.0f ? -1.0f : c.path; });
        place(Site::Cargo, 20.0f, [](const Candidate& c) { return c.path < 60.0f ? -1.0f : c.path; });
        return m_sites[(int)Site::Ice];
    }

    // Queda a uns 150 m da base, para o jogador ver para onde andar sem ja' ter chegado.
    void place_lander(SitePos ice) {
        place(Site::Lander, 45.0f, [&](const Candidate& c) {
            if (c.base < 120.0f || c.base > 175.0f || c.path > c.base * 1.5f + 20.0f) return -1.0f;
            const float from_ice = distance(c.x, c.z, ice.x, ice.z);
            return (float)c.rough * 4.0f + (from_ice < 90.0f ? 20.0f : 0.0f) + hash01(c.x, c.z, m_world.seed) * 8.0f;
        });
        const SitePos lander = m_sites[(int)Site::Lander];
        if (!place_beside(Site::Weapon, lander.x, lander.z, 16.0f, 26.0f, m_base_x, m_base_z, 12.0f))
            put(Site::Weapon, lander.x + 6, lander.z);
    }

    // Os destrocos que o gerador espalha nao ficam em lista nenhuma: reconhece-se pelo desenho deles.
    bool wreck_at(int x, int z) const {
        auto is = [&](int dx, int dz, Block b) { return m_world.get(x + dx, z + dz) == b; };
        switch (m_world.get(x, z)) {
            case Block::RocketNose: return is(1, 0, Block::RocketFin) && is(-1, 0, Block::RocketFin);
            case Block::Antenna:    return is(1, 0, Block::DomeFrame) && is(-1, 0, Block::DomeFrame);
            case Block::DomeGlass:  return is(1, 0, Block::LandingPad) && is(-1, 0, Block::LandingPad);
            case Block::RocketHull: return is(1, 0, Block::RocketHull) && is(-1, 0, Block::RocketHull) &&
                                           (is(0, 1, Block::RocketEngine) || is(0, -1, Block::RocketEngine));
            default: return false;
        }
    }

    void place_aurora() {
        float best = std::numeric_limits<float>::max();
        int best_x = -1, best_z = -1;
        for (int z = 8; z < m_world.h - 8; ++z)
            for (int x = 8; x < m_world.w - 8; ++x) {
                const Block b = m_world.tiles[(size_t)z * m_world.w + x];
                if (b != Block::RocketNose && b != Block::Antenna && b != Block::DomeGlass && b != Block::RocketHull) continue;
                if (!wreck_at(x, z) || distance(x, z, m_base_x, m_base_z) < 120.0f || reserved(x, z)) continue;
                uint16_t path = WalkField::kFar;
                for (int dz = -4; dz <= 4; ++dz)
                    for (int dx = -4; dx <= 4; ++dx) path = std::min(path, m_walk.at(x + dx, z + dz));
                if (path == WalkField::kFar || path >= best) continue;
                best = path;
                best_x = x;
                best_z = z;
            }
        if (best_x < 0 || !place_beside(Site::Aurora, best_x, best_z, 2.5f, 6.0f, m_base_x, m_base_z, 0.0f))
            place(Site::Aurora, 60.0f, [](const Candidate& c) { return c.path < 200.0f ? -1.0f : c.path; });
        // Do lado de quem chega: atras da caixa-preta fica o casco (campaign_props.cpp).
        const SitePos aurora = m_sites[(int)Site::Aurora];
        if (!place_beside(Site::AuroraCrate, aurora.x, aurora.z, 5.0f, 12.0f, m_base_x, m_base_z, 5.0f))
            put(Site::AuroraCrate, aurora.x, aurora.z);
    }

    // A maior mancha de lava: a caldeira do vulcao.
    bool find_volcano(int& out_x, int& out_z) const {
        int best = 0;
        for (int z = 0; z < m_lava_h; ++z)
            for (int x = 0; x < m_lava_w; ++x) {
                int sum = 0;
                for (int dz = -4; dz <= 4; ++dz)
                    for (int dx = -4; dx <= 4; ++dx)
                        if (x + dx >= 0 && z + dz >= 0 && x + dx < m_lava_w && z + dz < m_lava_h)
                            sum += m_lava[(size_t)(z + dz) * m_lava_w + x + dx];
                if (sum <= best) continue;
                best = sum;
                out_x = x * kLavaCell + kLavaCell / 2;
                out_z = z * kLavaCell + kLavaCell / 2;
            }
        return best > 0;
    }

    int ground_share(const Candidate& c, Block kind, int radius) const {
        int count = 0;
        for (int dz = -radius; dz <= radius; dz += 2)
            for (int dx = -radius; dx <= radius; dx += 2) count += m_world.get_ground(c.x + dx, c.z + dz) == kind;
        return count;
    }

    // Quanto o entorno a `radius` metros fica acima do lugar.
    float hollow(const Candidate& c, int radius) const {
        float ring = 0.0f;
        constexpr int kSamples = 16;
        for (int i = 0; i < kSamples; ++i) {
            const float a = 2.0f * kPi * (float)i / kSamples;
            const int x = std::clamp(c.x + (int)(std::cos(a) * radius), 0, m_world.w - 1);
            const int z = std::clamp(c.z + (int)(std::sin(a) * radius), 0, m_world.h - 1);
            ring += (float)m_world.height_at(x, z);
        }
        return ring / kSamples - (float)c.height;
    }

    void place_far() {
        int volcano_x = 0, volcano_z = 0;
        const bool volcano = find_volcano(volcano_x, volcano_z);
        auto from_volcano = [&](const Candidate& c) {
            return volcano ? distance(c.x, c.z, volcano_x, volcano_z) : 1000.0f;
        };
        const unsigned seed = m_world.seed;

        place(Site::Peak, 60.0f, [&](const Candidate& c) {
            // O mais alto, mas da regiao: cada 100 m de caminhada alem de 700 valem 7 m de altura.
            const float far = std::max(0.0f, c.path - 700.0f) * 0.28f;
            return from_volcano(c) < 320.0f || c.path < 150.0f ? -1.0f : (float)(kMaxTerrainUnits - c.height) + far;
        });
        place(Site::Volcano, 60.0f, [&](const Candidate& c) {
            return volcano ? from_volcano(c) : (float)(kMaxTerrainUnits - c.height);
        });
        for (int i = 0; i < 3; ++i) {
            place((Site)((int)Site::Fissure1 + i), 70.0f, [&](const Candidate& c) {
                const float d = from_volcano(c);
                return d < 110.0f || (volcano && d > 420.0f) ? -1.0f : std::fabs(d - 240.0f) + hash01(c.x, c.z, seed + 11u) * 60.0f;
            });
        }
        // O grande lago congelado: onde ha' mais gelo em volta, com o jogador na margem firme.
        place(Site::FrozenLake, 60.0f, [&](const Candidate& c) {
            const int ice = c.path < 180.0f ? 0 : ground_share(c, Block::Ice, 26);
            return ice < 60 ? -1.0f : 1000.0f - (float)ice;
        });
        place(Site::Nest, 90.0f, [&](const Candidate& c) {
            if (c.path < 220.0f || from_volcano(c) < 260.0f) return -1.0f;
            const float depth = hollow(c, 55);
            return depth < 14.0f ? -1.0f : 1000.0f - std::min(900.0f, depth);
        });
        place(Site::Ruins, 90.0f, [&](const Candidate& c) {
            if (c.path < 260.0f || from_volcano(c) < 260.0f) return -1.0f;
            const int sand = ground_share(c, Block::Sand, 12);
            return sand < 90 ? -1.0f : c.path + (float)c.rough * 20.0f;
        });
        place(Site::Vesper, 120.0f, [&](const Candidate& c) {
            return c.path < 380.0f || c.path > 800.0f || from_volcano(c) < 260.0f
                       ? -1.0f : (float)c.rough * 30.0f + hash01(c.x, c.z, seed + 23u) * 100.0f;
        });
        // Um farol em cada terco do mapa, para a rede fechar em volta do planeta.
        for (int i = 0; i < 3; ++i) {
            place((Site)((int)Site::Lighthouse1 + i), 260.0f, [&](const Candidate& c) {
                if (c.x * 3 / m_world.w != i || c.base < 380.0f) return -1.0f;
                return (float)c.rough * 30.0f + hash01(c.x, c.z, seed + 31u + (unsigned)i) * 200.0f;
            });
        }
        place(Site::Seeder, 140.0f, [&](const Candidate& c) {
            return c.path < 500.0f || from_volcano(c) < 260.0f
                       ? -1.0f : (float)c.rough * 40.0f + hash01(c.x, c.z, seed + 47u) * 100.0f;
        });
    }

    // Ponto a (right, front) metros de um lugar cuja frente da' para a base.
    std::pair<int, int> beside(SitePos at, float right, float front) const {
        const float length = std::max(1.0f, distance(at.x, at.z, m_base_x, m_base_z));
        const float s = (float)(m_base_x - at.x) / length, c = (float)(m_base_z - at.z) / length;
        return {at.x + (int)std::lround(right * c + front * s), at.z + (int)std::lround(-right * s + front * c)};
    }

    // Os tres obeliscos em volta das ruinas (dos lados e atras: na frente fica a entrada) e a bancada do posto.
    void place_companions() {
        const SitePos ruins = m_sites[(int)Site::Ruins], post = m_sites[(int)Site::Vesper];
        constexpr float kWay[3][2] = {{15.0f, -3.0f}, {-15.0f, -3.0f}, {2.0f, -17.0f}};
        for (int i = 0; i < 3; ++i) {
            const Site site = (Site)((int)Site::Obelisk1 + i);
            const auto [x, z] = beside(ruins, kWay[i][0], kWay[i][1]);
            if (!place_beside(site, ruins.x, ruins.z, 13.0f, 19.0f, x, z, 9.0f)) put(site, x, z);
        }
        const auto [x, z] = beside(post, -6.0f, 1.6f);
        if (!place_beside(Site::VesperLab, x, z, 0.0f, 2.5f, x, z, 3.5f)) put(Site::VesperLab, x, z);
        // A bancada dos farois: 'a vista da eclusa, fora das vagas de obra e da vaga do rover.
        const int bench_x = m_base_x + 15, bench_z = m_base_z + 43;
        if (!place_beside(Site::CoreStand, bench_x, bench_z, 0.0f, 3.0f, bench_x, bench_z, 6.0f)) put(Site::CoreStand, bench_x, bench_z);
    }

    const World& m_world;
    int m_base_x, m_base_z;
    WalkField m_walk;
    std::vector<int> m_lava;                  // colunas de lava por celula
    int m_lava_w = 0, m_lava_h = 0;
    std::vector<Candidate> m_candidates;
    std::vector<std::pair<int, int>> m_taken;
    Sites m_sites{};
};

}  // namespace

Sites compute_sites(const World& world, int base_x, int base_z, const Sites* known) { return SiteFinder(world, base_x, base_z).run(known); }

}  // namespace campaign
