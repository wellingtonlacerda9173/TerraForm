#include "terrain/rocks.h"

#include "math_core.h"
#include "terrain_surface.h"

#include <algorithm>
#include <cmath>
#include <optional>

namespace terrain {
namespace {

constexpr int kSide = Region::kSide, kMargin = Region::kMargin;
constexpr int kPerTile = 4;                                 // vértice do afloramento a cada 0,25 m

uint32_t hash(int x, int z, uint32_t seed) {
    uint32_t h = (uint32_t)x*374761393u ^ (uint32_t)z*668265263u ^ seed*2246822519u;
    h = (h ^ h >> 13)*1274126177u;
    return h ^ h >> 16;
}
float hash01(int x, int z, uint32_t seed) { return (float)(hash(x, z, seed) & 0xFFFFFFu)/(float)0x1000000u; }

float lerp(float a, float b, float t) { return a + (b - a)*t; }

float noise(float x, float z, uint32_t seed) {
    const int x0 = (int)std::floor(x), z0 = (int)std::floor(z);
    const float u = smoothstep01(0.0f, 1.0f, x - (float)x0), v = smoothstep01(0.0f, 1.0f, z - (float)z0);
    const float a = lerp(hash01(x0, z0, seed), hash01(x0 + 1, z0, seed), u), b = lerp(hash01(x0, z0 + 1, seed), hash01(x0 + 1, z0 + 1, seed), u);
    return lerp(a, b, v);
}

std::optional<OreKind> ore_of(Block block) {
    switch (block) {
        case Block::Stone:   return OreKind::Stone;
        case Block::Coal:    return OreKind::Coal;
        case Block::Iron:    return OreKind::Iron;
        case Block::Copper:  return OreKind::Copper;
        case Block::Crystal: return OreKind::Crystal;
        case Block::Metal:   return OreKind::Metal;
        default:             return std::nullopt;
    }
}

int8_t to_snorm(float v) { return (int8_t)std::lround(std::clamp(v, -1.0f, 1.0f)*127.0f); }
uint8_t to_byte(float v) { return (uint8_t)std::lround(std::clamp(v, 0.0f, 1.0f)*255.0f); }

// Solo e colunas ocupadas em volta do bloco, em coordenadas da cópia.
struct Site {
    explicit Site(const Region& r) : region(r), columns(r.columns()) {
        for (int z = 0; z < kSide; ++z) {
            for (int x = 0; x < kSide; ++x) {
                const auto kind = ore_of(columns.get(x, z));
                ore[(size_t)(z*kSide + x)] = kind ? (int8_t)*kind : (int8_t)-1;
            }
        }
        // Pedra sozinha é um matacão solto, não um afloramento.
        const auto all = ore;
        for (int z = 1; z < kSide - 1; ++z) {
            for (int x = 1; x < kSide - 1; ++x) {
                if (all[(size_t)(z*kSide + x)] != (int8_t)OreKind::Stone) continue;
                bool alone = true;
                for (int dz = -1; dz <= 1; ++dz)
                    for (int dx = -1; dx <= 1; ++dx) alone &= (dx == 0 && dz == 0) || all[(size_t)((z + dz)*kSide + x + dx)] < 0;
                boulder[(size_t)(z*kSide + x)] = alone;
                if (alone) ore[(size_t)(z*kSide + x)] = -1;
            }
        }
    }
    int kind(int x, int z) const { return ore[(size_t)(z*kSide + x)]; }

    const Region& region;
    const World& columns;
    std::array<int8_t, (size_t)kSide*(size_t)kSide> ore{};
    std::array<bool, (size_t)kSide*(size_t)kSide> boulder{};
};

class OutcropMesh {
public:
    explicit OutcropMesh(const Region& region) : m_site(region), m_soil((size_t)kSoil*(size_t)kSoil) {
        terrain_grid_fill(region.columns(), 2*kMargin - kBorder, 2*kMargin - kBorder, kSoil, kSoil, m_soil.data());
    }
    Outcrops build();

private:
    static constexpr int kBorder = 6, kSoil = kFineCells + 1 + 2*kBorder;
    static constexpr int kGrid = kBlockTiles*kPerTile + 1;

    struct Point { float rise = 0.0f, inside = 0.0f; int kind = -1; };
    Point at(float x, float z) const;                       // em coordenadas da cópia
    float soil(float x, float z) const;
    void crystals(int tx, int tz);

    Site m_site;
    std::vector<float> m_soil;
    Outcrops m_out;
};

float OutcropMesh::soil(float x, float z) const {
    const float u = 2.0f*(x - (float)kMargin) + (float)kBorder, v = 2.0f*(z - (float)kMargin) + (float)kBorder;
    const int x0 = std::clamp((int)u, 0, kSoil - 2), z0 = std::clamp((int)v, 0, kSoil - 2);
    const float fx = u - (float)x0, fz = v - (float)z0;
    auto y = [&](int dx, int dz) { return m_soil[(size_t)((z0 + dz)*kSoil + x0 + dx)]; };
    return lerp(lerp(y(0, 0), y(1, 0), fx), lerp(y(0, 1), y(1, 1), fx), fz);
}

// Quanto a rocha sobe do chão. A ocupação das colunas, interpolada, vira uma mancha só; o ruído quebra a
// borda, e lascas inclinadas dão as faces.
OutcropMesh::Point OutcropMesh::at(float x, float z) const {
    const float wx = x + (float)m_site.region.world_x(0), wz = z + (float)m_site.region.world_z(0);
    const float px = x + 0.42f*(noise(wx*1.1f, wz*1.1f, 5) - 0.5f), pz = z + 0.42f*(noise(wx*1.1f, wz*1.1f, 6) - 0.5f);
    Point out;
    float cover = 0.0f, around = 0.0f, nearest = 9.0f;
    const int cx = (int)std::floor(px + 0.5f), cz = (int)std::floor(pz + 0.5f);
    for (int tz = cz - 2; tz <= cz + 2; ++tz) {
        for (int tx = cx - 2; tx <= cx + 2; ++tx) {
            const int kind = m_site.kind(tx, tz);
            if (kind < 0) continue;
            const float dx = std::fabs(px - (float)tx), dz = std::fabs(pz - (float)tz);
            cover += std::max(0.0f, 1.0f - dx)*std::max(0.0f, 1.0f - dz);
            around += std::max(0.0f, 1.0f - dx/2.5f)*std::max(0.0f, 1.0f - dz/2.5f);
            if (dx + dz < nearest) { nearest = dx + dz; out.kind = kind; }
        }
    }
    out.inside = cover;
    if (cover < 0.03f) return out;

    // Lasca: plano inclinado do centro mais próximo de uma malha irregular de 0,8 m.
    const float u = wx/0.8f, v = wz/0.8f;
    float best = 9.0f, second = 9.0f, facet = 0.0f;
    for (int gz = (int)std::floor(v) - 1; gz <= (int)std::floor(v) + 1; ++gz) {
        for (int gx = (int)std::floor(u) - 1; gx <= (int)std::floor(u) + 1; ++gx) {
            const float dx = u - ((float)gx + hash01(gx, gz, 21)), dz = v - ((float)gz + hash01(gx, gz, 22)), d = dx*dx + dz*dz;
            if (d < best) {
                second = best;
                best = d;
                facet = 0.26f*(hash01(gx, gz, 23) - 0.5f) + 0.34f*dx*(hash01(gx, gz, 24) - 0.5f) + 0.34f*dz*(hash01(gx, gz, 25) - 0.5f);
            } else second = std::min(second, d);
        }
    }
    const float crack = 0.10f*(1.0f - smoothstep01(0.0f, 0.12f, std::sqrt(second) - std::sqrt(best)));
    const float body = smoothstep01(0.16f, 0.56f, cover + 0.22f*(noise(wx*2.3f, wz*2.3f, 7) - 0.5f));
    const float top = 0.86f + 0.16f*std::min(around*0.32f, 1.0f) + facet + 0.12f*(noise(wx*3.7f, wz*3.7f, 8) - 0.5f) - crack;
    out.rise = body*std::clamp(top, 0.55f, 1.25f) - 0.16f*(1.0f - body);      // a barra enterra-se no solo
    return out;
}

// Pontas de cristal que saem da rocha, em leque.
void OutcropMesh::crystals(int tx, int tz) {
    const int wx = m_site.region.world_x(tx), wz = m_site.region.world_z(tz);
    const int count = 3 + (int)(hash(wx, wz, 40) % 3);
    for (int i = 0; i < count; ++i) {
        auto roll = [&](uint32_t salt) { return hash01(wx*8 + i, wz, 41 + salt); };
        const float bx = (float)tx + 0.62f*(roll(0) - 0.5f), bz = (float)tz + 0.62f*(roll(1) - 0.5f);
        const float turn = 2.0f*kPi*roll(2), lean = 0.10f + 0.42f*roll(3), length = 0.45f + 0.70f*roll(4)*(i == 0 ? 1.0f : 0.7f), radius = 0.07f + 0.09f*roll(5);
        const Vec3 up = vec3_normalize({std::cos(turn)*lean, 1.0f, std::sin(turn)*lean});
        const Vec3 side = vec3_normalize({up.y, -up.x, 0.0f});
        const Vec3 other{up.y*side.z - up.z*side.y, up.z*side.x - up.x*side.z, up.x*side.y - up.y*side.x};
        const Vec3 base{bx + (float)m_site.region.world_x(0), soil(bx, bz) + std::max(at(bx, bz).rise, 0.3f) - 0.15f, bz + (float)m_site.region.world_z(0)};
        auto corner = [&](int k, float height, float r) {
            const float a = (float)k*kPi/3.0f + turn, c = std::cos(a)*r, s = std::sin(a)*r;
            return Vec3{base.x + up.x*height + side.x*c + other.x*s, base.y + up.y*height + side.y*c + other.y*s, base.z + up.z*height + side.z*c + other.z*s};
        };
        auto face = [&](std::initializer_list<Vec3> points, float low, float high) {
            const Vec3 *p = points.begin();
            const Vec3 e{p[1].x - p[0].x, p[1].y - p[0].y, p[1].z - p[0].z}, f{p[2].x - p[0].x, p[2].y - p[0].y, p[2].z - p[0].z};
            const Vec3 n = vec3_normalize({f.y*e.z - f.z*e.y, f.z*e.x - f.x*e.z, f.x*e.y - f.y*e.x});
            const uint32_t first = (uint32_t)m_out.vertices.size();
            int k = 0;
            for (const Vec3& q : points) {
                m_out.vertices.push_back({q.x, q.y, q.z, {to_snorm(n.x), to_snorm(n.y), to_snorm(n.z), 127}, (uint8_t)OreKind::Crystal, 255, 255,
                                          to_byte(k < 2 ? low : high)});
                ++k;
            }
            for (uint32_t t = 2; t < points.size(); ++t) m_out.indices.insert(m_out.indices.end(), {first, first + t, first + t - 1});
        };
        const float neck = 0.72f*length;
        const Vec3 tip = corner(0, length, 0.0f);
        for (int k = 0; k < 6; ++k) {
            face({corner(k, 0.0f, radius), corner(k + 1, 0.0f, radius), corner(k + 1, neck, 0.86f*radius), corner(k, neck, 0.86f*radius)}, 0.0f, 0.7f);
            face({corner(k, neck, 0.86f*radius), corner(k + 1, neck, 0.86f*radius), tip}, 0.7f, 1.0f);
        }
    }
}

Outcrops OutcropMesh::build() {
    // Só os pontos perto de uma coluna ocupada são avaliados.
    std::vector<bool> near_ore((size_t)kBlockTiles*(size_t)kBlockTiles);
    bool any = false;
    for (int z = 0; z < kBlockTiles; ++z) {
        for (int x = 0; x < kBlockTiles; ++x) {
            bool found = false;
            // A célula (x, z) vai do centro desta coluna ao da seguinte.
            for (int dz = -1; dz <= 2 && !found; ++dz)
                for (int dx = -1; dx <= 2 && !found; ++dx) found = m_site.kind(x + dx + kMargin, z + dz + kMargin) >= 0;
            near_ore[(size_t)(z*kBlockTiles + x)] = found;
            any |= found;
        }
    }
    if (!any) return {};

    constexpr float kStep = 1.0f/(float)kPerTile;
    std::vector<int> index((size_t)kGrid*(size_t)kGrid, -1);
    auto vertex = [&](int gx, int gz) {
        int& slot = index[(size_t)(gz*kGrid + gx)];
        if (slot >= 0) return (uint32_t)slot;
        const float x = (float)kMargin + (float)gx*kStep, z = (float)kMargin + (float)gz*kStep;
        const Point p = at(x, z);
        auto y = [&](float dx, float dz) { return soil(x + dx, z + dz) + at(x + dx, z + dz).rise; };
        constexpr float kReach = 0.11f;
        const Vec3 n = vec3_normalize({y(-kReach, 0.0f) - y(kReach, 0.0f), 2.0f*kReach, y(0.0f, -kReach) - y(0.0f, kReach)});
        slot = (int)m_out.vertices.size();
        // Junto do chão a rocha recebe menos céu.
        m_out.vertices.push_back({x + (float)m_site.region.world_x(0), soil(x, z) + p.rise, z + (float)m_site.region.world_z(0),
                                  {to_snorm(n.x), to_snorm(n.y), to_snorm(n.z), to_snorm(0.55f + 0.45f*smoothstep01(0.0f, 0.7f, p.rise))},
                                  (uint8_t)std::max(p.kind, 0), to_byte(smoothstep01(0.25f, 0.75f, p.inside)), 0, to_byte(p.rise)});
        return (uint32_t)slot;
    };
    for (int gz = 0; gz < kGrid - 1; ++gz) {
        for (int gx = 0; gx < kGrid - 1; ++gx) {
            if (!near_ore[(size_t)(gz/kPerTile*kBlockTiles + gx/kPerTile)]) continue;
            const uint32_t a = vertex(gx, gz), b = vertex(gx + 1, gz), c = vertex(gx, gz + 1), d = vertex(gx + 1, gz + 1);
            auto rise = [&](uint32_t i) { return (int)m_out.vertices[i].depth; };
            if (rise(a) + rise(b) + rise(c) + rise(d) == 0) continue;           // toda enterrada
            // Diagonal pelo lado de menor desnível: a crista da lasca não vira serrote.
            const bool ad = std::fabs(m_out.vertices[a].y - m_out.vertices[d].y) < std::fabs(m_out.vertices[b].y - m_out.vertices[c].y);
            if (ad) m_out.indices.insert(m_out.indices.end(), {a, d, b, a, c, d});
            else m_out.indices.insert(m_out.indices.end(), {a, c, b, b, c, d});
        }
    }
    for (int z = kMargin; z < kMargin + kBlockTiles; ++z)
        for (int x = kMargin; x < kMargin + kBlockTiles; ++x)
            if (m_site.kind(x, z) == (int)OreKind::Crystal) crystals(x, z);
    return std::move(m_out);
}

bool natural(Block ground) {
    return ground == Block::Dirt || ground == Block::Sand || ground == Block::Stone || ground == Block::Basalt || ground == Block::Snow || ground == Block::Grass;
}

}  // namespace

Outcrops build_outcrops(const Region& region) { return OutcropMesh(region).build(); }

float stone_radius(const Stone& stone) { return (stone.model < kPebbleModels ? 0.28f : 2.1f)*stone.size; }

std::vector<Stone> build_stones(const Region& region, int border) {
    const World& columns = region.columns();
    const Site site(region);
    std::vector<Stone> stones;
    for (int z = kMargin - border; z < kMargin + kBlockTiles + border; ++z) {
        for (int x = kMargin - border; x < kMargin + kBlockTiles + border; ++x) {
            const int wx = region.world_x(x), wz = region.world_z(z);
            auto roll = [&](uint32_t salt) { return hash01(wx, wz, 60 + salt); };
            auto place = [&](float dx, float dz, float size, int model, uint32_t salt) {
                const float px = (float)x + dx, pz = (float)z + dz;
                // Pousa no ponto mais baixo em volta, para a beirada não ficar no ar numa encosta.
                const float reach = 0.10f*size;
                float y = terrain_surface_y(columns, px, pz);
                for (const auto& [ox, oz] : {std::pair{reach, 0.0f}, {-reach, 0.0f}, {0.0f, reach}, {0.0f, -reach}})
                    y = std::min(y, terrain_surface_y(columns, px + ox, pz + oz));
                stones.push_back({(float)region.world_x(0) + px, y - 0.02f*size, (float)region.world_z(0) + pz, 2.0f*kPi*roll(salt), size, (uint8_t)model,
                                  (uint8_t)(hash(wx, wz, 90 + salt) & 255)});
            };
            if (site.boulder[(size_t)(z*kSide + x)]) {
                // Colisão é a coluna inteira, 1 m de lado e de altura.
                place(0.0f, 0.0f, 0.44f + 0.10f*roll(0), kPebbleModels + (int)(hash(wx, wz, 59) % kBoulderModels), 1);
                continue;
            }
            // Chão natural e livre: nada sobre água, piso, objeto ou pilha, nem encostado neles.
            const Block ground = columns.get_ground(x, z);
            if (!natural(ground)) continue;
            bool open = true;
            for (int dz = -1; dz <= 1 && open; ++dz) {
                for (int dx = -1; dx <= 1 && open; ++dx) {
                    const Block near_ground = columns.get_ground(x + dx, z + dz), top = columns.get(x + dx, z + dz);
                    open = near_ground != Block::Water && near_ground != Block::Lava && !terrain_tile_is_rigid(columns, x + dx, z + dz) &&
                           columns.stack_height_at(x + dx, z + dz) == 0 && (top == near_ground || top == Block::Air || ore_of(top));
                }
            }
            if (!open || (columns.get(x, z) != ground && columns.get(x, z) != Block::Air)) continue;

            const float slope = std::hypot((float)(columns.height_at(x + 1, z) - columns.height_at(x - 1, z)),
                                           (float)(columns.height_at(x, z + 1) - columns.height_at(x, z - 1)))*0.5f*kHeightScale;
            if (slope > 1.1f) continue;                     // em paredão não para pedra
            // Campos de pedra em manchas, mais fortes no pé das encostas; areia, neve e grama quase limpas.
            const float field = smoothstep01(0.42f, 0.78f, 0.65f*noise((float)wx/34.0f, (float)wz/34.0f, 70) + 0.35f*noise((float)wx/9.0f, (float)wz/9.0f, 71));
            float density = 0.05f + 0.55f*field + 0.5f*smoothstep01(0.15f, 0.6f, slope);
            if (ground == Block::Sand) density *= 0.18f;
            if (ground == Block::Snow || ground == Block::Grass) density *= 0.25f;

            for (int i = 0; i < 3; ++i) {
                if (roll(2 + (uint32_t)i*5) >= density) continue;
                const float big = roll(3 + (uint32_t)i*5);
                place(roll(4 + (uint32_t)i*5) - 0.5f, roll(5 + (uint32_t)i*5) - 0.5f, 0.22f + 1.15f*big*big*big, (int)(hash(wx, wz, 58 + (uint32_t)i) % kPebbleModels),
                      6 + (uint32_t)i*5);
            }
            // De vez em quando, uma pedra até o joelho.
            if (roll(30) < 0.012f*density + 0.0006f) place(roll(31) - 0.5f, roll(32) - 0.5f, 0.16f + 0.20f*roll(33), kPebbleModels + (int)(hash(wx, wz, 57) % kBoulderModels), 34);
        }
    }
    return stones;
}

}  // namespace terrain
