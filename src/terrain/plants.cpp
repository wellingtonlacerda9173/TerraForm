#include "terrain/plants.h"

#include "math_core.h"
#include "terrain/rocks.h"
#include "terrain_surface.h"

#include <algorithm>
#include <cmath>

namespace terrain {
namespace {

constexpr int kSide = Region::kSide, kMargin = Region::kMargin;
constexpr float kPlainHeight = 92.0f;           // kPlainLevel de worldgen/terrain.h

constexpr PlantKind kPlants[kPlantCount] = {
    //                alcance  níveis        altura raio  broto  sombra
    {"grass_01",      46.0f,   7.0f, 17.0f,  0.40f, 0.40f, 0.22f, 0.0f,  false},
    {"grass_02",      50.0f,   7.0f, 17.0f,  0.80f, 0.45f, 0.22f, 0.0f,  false},
    {"grass_03",      38.0f,   6.0f, 14.0f,  0.20f, 0.35f, 0.20f, 0.0f,  false},
    {"reed_01",       90.0f,   17.0f, 34.0f, 1.30f, 0.55f, 0.25f, 0.0f,  false},
    {"reed_02",       70.0f,   10.0f, 24.0f, 0.80f, 0.42f, 0.25f, 0.0f,  false},
    {"moss_01",       36.0f,   7.0f, 16.0f,  0.05f, 0.45f, 0.16f, 0.0f,  true},
    {"moss_02",       30.0f,   6.0f, 14.0f,  0.03f, 0.34f, 0.16f, 0.0f,  true},
    {"fern_01",       80.0f,   10.0f, 26.0f, 0.50f, 0.56f, 0.25f, 24.0f, true},
    {"fern_02",       70.0f,   9.0f, 24.0f,  0.38f, 0.52f, 0.25f, 24.0f, true},
    {"shrub_01",      150.0f,  15.0f, 42.0f, 0.95f, 0.80f, 0.25f, 60.0f, true},
    {"shrub_02",      160.0f,  15.0f, 42.0f, 1.25f, 0.80f, 0.25f, 60.0f, true},
    {"tree_01",       300.0f,  26.0f, 70.0f, 4.20f, 1.60f, 0.24f, 110.0f, true},
    {"tree_02",       300.0f,  28.0f, 75.0f, 5.00f, 1.55f, 0.24f, 110.0f, true},
    {"tree_03",       240.0f,  20.0f, 55.0f, 3.00f, 1.25f, 0.24f, 110.0f, true},
    {"harvest_01",    170.0f,  15.0f, 42.0f, 1.00f, 0.75f, 0.0f,  60.0f, true},
    {"lily_01",       110.0f,  15.0f, 36.0f, 0.06f, 0.50f, 0.0f,  0.0f,  true},
    {"log_01",        220.0f,  14.0f, 40.0f, 1.02f, 0.55f, 0.0f,  110.0f, false},
};

uint32_t hash(int x, int z, uint32_t seed) {
    uint32_t h = (uint32_t)x*374761393u ^ (uint32_t)z*668265263u ^ seed*2246822519u;
    h = (h ^ h >> 13)*1274126177u;
    return h ^ h >> 16;
}
float hash01(int x, int z, uint32_t seed) { return (float)(hash(x, z, seed) & 0xFFFFFFu)/(float)0x1000000u; }

uint8_t to_byte(float v) { return (uint8_t)std::lround(std::clamp(v, 0.0f, 1.0f)*255.0f); }

// Distância até a coluna marcada mais perto, em colunas, no máximo `kFar`.
constexpr float kFar = 8.0f;
constexpr int kStoneBorder = 2;                 // colunas em volta em que ainda pode haver pedra que toque a planta
using Field = std::array<float, (size_t)kSide*(size_t)kSide>;
void spread(Field& field) {
    auto relax = [&](int x, int z, int dx, int dz, float step) {
        if (x + dx < 0 || z + dz < 0 || x + dx >= kSide || z + dz >= kSide) return;
        float& here = field[(size_t)(z*kSide + x)];
        here = std::min(here, field[(size_t)((z + dz)*kSide + x + dx)] + step);
    };
    for (int z = 0; z < kSide; ++z)
        for (int x = 0; x < kSide; ++x) { relax(x, z, -1, 0, 1.0f); relax(x, z, 0, -1, 1.0f); relax(x, z, -1, -1, 1.414f); relax(x, z, 1, -1, 1.414f); }
    for (int z = kSide - 1; z >= 0; --z)
        for (int x = kSide - 1; x >= 0; --x) { relax(x, z, 1, 0, 1.0f); relax(x, z, 0, 1, 1.0f); relax(x, z, 1, 1, 1.414f); relax(x, z, -1, 1, 1.414f); }
}

// Quanto o solo sustenta: 0 nada, 1 terra comum.
float richness(Block ground) {
    switch (ground) {
        case Block::Grass:  return 1.25f;
        case Block::Dirt:   return 1.0f;
        case Block::Sand:   return 0.25f;
        case Block::Stone:  return 0.22f;
        case Block::Basalt: return 0.15f;
        case Block::Snow:   return 0.10f;
        default:            return 0.0f;
    }
}

class Planting {
public:
    Planting(const Region& region, const Ground& ground, const std::vector<KeepClear>& keep_clear)
        : m_region(region), m_columns(region.columns()), m_ground(ground) {
        const float x0 = (float)region.world_x(kMargin), z0 = (float)region.world_z(kMargin), side = (float)kBlockTiles;
        for (const KeepClear& zone : keep_clear)
            if (zone.distance(x0 + 0.5f*side, z0 + 0.5f*side) < side) m_keep_clear.push_back(zone);
        survey();
    }
    Plants build(bool wild);

private:
    struct Place { float x, z, y, slope; Vec3 normal; int column; };

    void survey();
    Place at(float x, float z) const;           // em metros do mundo
    bool free(const Place& p, float built, float rock, float foot) const;
    float open(const Place& p, float built) const;
    void add(const Place& p, Plant plant, float size, float born, uint32_t roll, float rank);
    void wild_column(int x, int z);
    void shore_column(int x, int z);
    void world_blocks();

    const Region& m_region;
    const World& m_columns;
    const Ground& m_ground;
    std::vector<KeepClear> m_keep_clear;
    std::array<std::vector<Stone>, (size_t)kSide*(size_t)kSide> m_stones;       // por coluna
    Field m_built, m_rock, m_water, m_land, m_bush;
    std::vector<PlantSpot> m_carpet[(size_t)(kCellsPerSide*kCellsPerSide)][kCarpetPlants];
    Plants m_out;
};

void Planting::survey() {
    for (int z = 0; z < kSide; ++z) {
        for (int x = 0; x < kSide; ++x) {
            const size_t i = (size_t)(z*kSide + x);
            const Block ground = m_columns.get_ground(x, z), object = m_columns.get(x, z);
            const bool water = ground == Block::Water, own = object == Block::Leaves || object == Block::Wood;
            const bool ore = object == Block::Stone || object == Block::Coal || object == Block::Iron || object == Block::Copper ||
                             object == Block::Crystal || object == Block::Metal;
            const bool bare = object == Block::Air || object == ground || is_ground_like(object);
            const bool built = is_base_structure(ground) || is_base_structure(object) || m_columns.stack_height[i] > 0 || ground == Block::Lava ||
                               object == Block::Lava || terrain_tile_is_rigid(m_columns, x, z) || (!bare && !own && !ore && !water);
            m_built[i] = built ? 0.0f : kFar;
            m_rock[i] = ore ? 0.0f : kFar;
            m_water[i] = water ? 0.0f : kFar;
            m_land[i] = water ? kFar : 0.0f;
            m_bush[i] = own ? 0.0f : kFar;
        }
    }
    for (Field* field : {&m_built, &m_rock, &m_water, &m_land, &m_bush}) spread(*field);
}

// O mesmo triângulo que terrain_surface.h daria, tirado da malha que já está pronta.
Planting::Place Planting::at(float x, float z) const {
    const float u = std::clamp(2.0f*(x - (float)m_region.world_x(kMargin)), 0.0f, (float)kFineCells - 0.001f);
    const float v = std::clamp(2.0f*(z - (float)m_region.world_z(kMargin)), 0.0f, (float)kFineCells - 0.001f);
    const int gx = (int)u, gz = (int)v;
    const float fx = u - (float)gx, fz = v - (float)gz;
    auto y = [&](int dx, int dz) { return m_ground.vertices[(size_t)((gz + dz)*(kFineCells + 1) + gx + dx)].y; };
    const float a = y(0, 0), b = y(1, 0), c = y(0, 1), d = y(1, 1);
    float ddx, ddz, height;
    if ((gx + gz) % 2 == 0) {                   // diagonal de (0, 0) a (1, 1)
        if (fx > fz) { ddx = b - a; ddz = d - b; } else { ddx = d - c; ddz = c - a; }
        height = a + ddx*fx + ddz*fz;
    } else {                                    // de (1, 0) a (0, 1)
        if (fx + fz < 1.0f) { ddx = b - a; ddz = c - a; height = a + ddx*fx + ddz*fz; }
        else { ddx = d - c; ddz = d - b; height = d - ddx*(1.0f - fx) - ddz*(1.0f - fz); }
    }
    Place out{x, z, height, 2.0f*std::hypot(ddx, ddz), vec3_normalize({-2.0f*ddx, 1.0f, -2.0f*ddz}), 0};
    out.column = (int)std::floor(z - (float)m_region.world_z(0) + 0.5f)*kSide + (int)std::floor(x - (float)m_region.world_x(0) + 0.5f);
    return out;
}

// `built` e `rock`: colunas livres exigidas até construção (ou lava) e até afloramento de minério. `foot`: raio do pé
// da planta, que não atravessa pedra solta.
bool Planting::free(const Place& p, float built, float rock, float foot) const {
    const size_t i = (size_t)p.column;
    if (m_built[i] < built || m_rock[i] < rock || richness(m_columns.ground[i]) <= 0.0f) return false;
    for (const KeepClear& zone : m_keep_clear)
        if (zone.distance(p.x, p.z) < built) return false;
    for (int dz = -kStoneBorder; dz <= kStoneBorder; ++dz)
        for (int dx = -kStoneBorder; dx <= kStoneBorder; ++dx)
            for (const Stone& stone : m_stones[(size_t)(p.column + dz*kSide + dx)])
                if (std::hypot(stone.x - p.x, stone.z - p.z) < 0.85f*stone_radius(stone) + foot) return false;
    // A água avança sobre a margem até onde a praia aflora.
    if (m_water[i] > 2.5f) return true;
    float level = 0.0f;
    return !terrain_water_level(m_columns, p.x - (float)m_region.world_x(0), p.z - (float)m_region.world_z(0), level) || p.y > level + 0.02f;
}

// Rareia na beira do que tem de ficar livre, em vez de acabar numa linha.
float Planting::open(const Place& p, float built) const {
    float away = 1e9f;
    for (const KeepClear& zone : m_keep_clear) away = std::min(away, zone.distance(p.x, p.z));
    return 0.15f + 0.85f*smoothstep01(built, built + 9.0f, away);
}

void Planting::add(const Place& p, Plant plant, float size, float born, uint32_t roll, float rank) {
    PlantSpot spot{};
    spot.plant = plant;
    spot.x = p.x;
    spot.z = p.z;
    // Quem tem caule afunda um pouco na encosta, para o pé do lado de baixo não ficar no ar.
    const bool rooted = plant >= Plant::Fern;
    spot.y = p.y - (rooted ? (plant >= Plant::Tree ? 0.16f : 0.06f)*std::min(p.slope, 0.8f) : 0.0f);
    spot.yaw = (uint8_t)(roll & 255);
    spot.tone = (uint8_t)(roll >> 8 & 255);
    spot.size = (uint8_t)std::clamp((int)std::lround(size*64.0f), 1, 255);
    spot.born = (uint8_t)std::clamp((int)std::lround(born*255.0f), 1, 255);
    spot.rank = to_byte(rank);
    const float lean = plant <= Plant::GrassLow ? 0.6f : plant == Plant::Moss || plant == Plant::Lichen ? 1.0f : plant <= Plant::Lichen ? 0.0f :
                       plant <= Plant::FernOpen ? 0.6f : 0.0f;
    spot.lean_x = (int8_t)std::lround(127.0f*lean*p.normal.x);
    spot.lean_z = (int8_t)std::lround(127.0f*lean*p.normal.z);
    if ((int)plant < kCarpetPlants) {
        const int cx = std::clamp((int)(p.x - (float)m_region.world_x(kMargin))/kCellTiles, 0, kCellsPerSide - 1);
        const int cz = std::clamp((int)(p.z - (float)m_region.world_z(kMargin))/kCellTiles, 0, kCellsPerSide - 1);
        m_carpet[(size_t)(cz*kCellsPerSide + cx)][(size_t)plant].push_back(spot);
    } else {
        m_out.loose.push_back(spot);
    }
}

// Uma coluna de terra seca: o que ela sustenta, do musgo à árvore. Cada pé tem um sorteio próprio, que não muda
// quando a vizinhança muda.
void Planting::wild_column(int x, int z) {
    const int wx = m_region.world_x(x), wz = m_region.world_z(z);
    const size_t column = (size_t)(z*kSide + x);
    const float rich = richness(m_columns.ground[column]);
    if (rich <= 0.0f || m_built[column] <= 0.0f) return;
    uint32_t salt = m_columns.seed*31u + 200u;
    auto roll = [&] { return hash01(wx, wz, salt++); };
    auto bits = [&] { return hash(wx, wz, salt++); };

    // Perto da água é sempre úmido; no alto falta ar e água.
    const float shore = smoothstep01(7.5f, 1.0f, m_water[column]);
    const float moisture = std::min(1.0f, ground_moisture((float)wx, (float)wz) + 0.42f*shore);
    const float above = (float)m_columns.heightmap[column]*kHeightScale - kPlainHeight;
    const float air = 1.0f - 0.94f*smoothstep01(14.0f, 75.0f, above);
    const float lush = smoothstep01(0.30f, 0.62f, moisture), life = std::min(rich, 1.25f)*air;
    const float clump = smoothstep01(0.30f, 0.70f, hash01(wx >> 1, wz >> 1, 77u)*0.45f + moisture*0.75f);

    auto spot = [&] { const float dx = roll(), dz = roll(); return at((float)wx + dx, (float)wz + dz); };
    // Quem nasce primeiro é o do lugar mais úmido.
    auto born = [&](float first, float last) { return first + (last - first)*std::clamp(0.65f*(1.0f - moisture) + 0.45f*roll(), 0.0f, 1.0f); };

    // Capim: de tufo ralo a tapete.
    const float grass = life*(0.10f + 0.90f*lush)*(0.35f + 0.75f*clump);
    constexpr int kTufts = 6;
    for (int i = 0; i < kTufts; ++i) {
        const float chance = roll(), pick = roll(), size = roll(), rank = roll();
        const uint32_t look = bits();
        const Place p = spot();
        const float birth = born(0.14f, 0.52f);
        const float steep = smoothstep01(0.85f, 0.45f, p.slope);
        if (chance >= grass*steep*open(p, 1.6f) || !free(p, 1.6f, 1.6f, 0.05f)) continue;
        // Alto no úmido, baixo no seco e no pé da rocha; em manchas da mesma espécie.
        const float height = moisture + 0.55f*(pick - 0.5f) - 0.40f*smoothstep01(4.0f, 2.0f, m_rock[(size_t)p.column]);
        const Plant plant = height > 0.70f ? Plant::GrassTall : height > 0.44f ? Plant::GrassFine : Plant::GrassLow;
        add(p, plant, (0.65f + 0.60f*size)*(0.78f + 0.40f*lush), birth, look, rank);
    }
    // Musgo no úmido, líquen na pedra e no seco.
    {
        const float chance = roll(), size = roll(), kind = roll(), rank = roll();
        const uint32_t look = bits();
        const Place p = spot();
        const float birth = born(0.01f, 0.24f);
        const bool barren = rich < 0.5f || moisture < 0.42f;
        const float amount = barren ? 0.12f*air + 0.04f : 0.20f*air*lush;
        if (chance < amount*smoothstep01(1.0f, 0.6f, p.slope) && free(p, 1.6f, 1.6f, 0.16f))
            add(p, barren && kind < 0.75f ? Plant::Lichen : Plant::Moss, 0.55f + 0.95f*size*size, birth, look, rank);
    }
    {
        const float chance = roll(), size = roll(), kind = roll(), rank = roll();
        const uint32_t look = bits();
        const Place p = spot();
        const float birth = born(0.32f, 0.64f);
        if (chance < 0.16f*life*lush*lush*smoothstep01(0.75f, 0.4f, p.slope)*open(p, 2.2f) && free(p, 2.2f, 1.7f, 0.12f) && m_bush[column] > 0.9f)
            add(p, kind < 0.6f ? Plant::Fern : Plant::FernOpen, 0.60f + 0.75f*size, birth, look, rank);
    }
    {
        const float chance = roll(), size = roll(), kind = roll(), rank = roll();
        const uint32_t look = bits();
        const Place p = spot();
        const float birth = born(0.46f, 0.74f);
        if (chance < 0.045f*life*smoothstep01(0.36f, 0.60f, moisture)*smoothstep01(0.65f, 0.35f, p.slope)*open(p, 2.6f) && free(p, 2.6f, 2.3f, 0.20f) && m_bush[column] > 1.9f)
            add(p, kind < 0.55f ? Plant::Shrub : Plant::ShrubSlim, 0.60f + 0.85f*size, birth, look, rank);
    }
    // Uma árvore por quadra de 5 m, no máximo, em bosques.
    const int gx = (int)std::floor((float)wx/5.0f), gz = (int)std::floor((float)wz/5.0f);
    const uint32_t chosen = hash(gx, gz, m_columns.seed*31u + 190u);
    if (wx - gx*5 != (int)(chosen % 5) || wz - gz*5 != (int)(chosen/5 % 5)) return;
    const float grove = smoothstep01(0.48f, 0.66f, ground_moisture((float)wx*0.8f + 911.0f, (float)wz*0.8f - 377.0f));
    const float chance = roll(), size = roll(), kind = roll();
    const uint32_t look = bits();
    const Place p = spot();
    const float birth = born(0.56f, 0.75f);
    if (chance >= life*(0.05f + 0.60f*grove)*smoothstep01(0.34f, 0.58f, moisture)*smoothstep01(0.50f, 0.25f, p.slope) || rich < 0.5f) return;
    if (!free(p, 5.0f, 2.6f, 0.25f) || m_bush[column] < 2.9f) return;
    add(p, kind < 0.40f ? Plant::Tree : kind < 0.72f ? Plant::TreeSlim : Plant::TreeSmall, 0.62f + 0.62f*size, birth, look, 1.0f);
}

// Taboa e junco: com o pé na água rasa ou logo acima dela.
void Planting::shore_column(int x, int z) {
    const size_t column = (size_t)(z*kSide + x);
    if (m_water[column] > 2.2f || m_land[column] > 2.0f || m_built[column] <= 2.0f) return;
    const int wx = m_region.world_x(x), wz = m_region.world_z(z);
    // Em touceiras: há trechos de margem limpos.
    const float stand = smoothstep01(0.42f, 0.60f, 0.55f*ground_moisture((float)wx*5.0f, (float)wz*5.0f) + 0.45f*ground_moisture((float)wx*1.7f + 300.0f, (float)wz*1.7f));
    if (stand <= 0.0f) return;
    uint32_t salt = m_columns.seed*31u + 400u;
    auto roll = [&] { return hash01(wx, wz, salt++); };
    for (int i = 0; i < 3; ++i) {
        const float chance = roll(), dx = roll(), dz = roll(), size = roll(), kind = roll(), rank = roll(), early = roll();
        const uint32_t look = hash(wx, wz, salt++);
        if (chance >= 0.85f*stand) continue;
        const Place p = at((float)wx + dx, (float)wz + dz);
        float level = 0.0f;
        if (p.slope > 0.9f || !terrain_water_level(m_columns, p.x - (float)m_region.world_x(0), p.z - (float)m_region.world_z(0), level)) continue;
        const float depth = level - p.y;
        if (depth > 0.34f || depth < -0.30f || m_built[(size_t)p.column] < 2.0f || m_columns.ground[(size_t)p.column] == Block::Ice) continue;
        bool clear = true;
        for (const KeepClear& zone : m_keep_clear) clear &= zone.distance(p.x, p.z) > 2.0f;
        if (!clear) continue;
        const float patch = ground_moisture((float)wx*3.0f - 700.0f, (float)wz*3.0f);
        add(p, patch + 0.3f*(kind - 0.5f) > 0.5f ? Plant::Cattail : Plant::Rush, 0.65f + 0.55f*size, 0.34f + 0.30f*early, look, rank);
    }
}

void Planting::world_blocks() {
    for (int z = kMargin; z < kMargin + kBlockTiles; ++z) {
        for (int x = kMargin; x < kMargin + kBlockTiles; ++x) {
            const Block object = m_columns.get(x, z), ground = m_columns.get_ground(x, z);
            if (object == ground || (object != Block::Leaves && object != Block::Wood)) continue;
            const int wx = m_region.world_x(x), wz = m_region.world_z(z);
            const uint32_t look = hash(wx, wz, 91u);
            const Place p = at((float)wx, (float)wz);
            PlantSpot spot{p.x, p.y, p.z, (uint8_t)(look & 255), 64, (uint8_t)(look >> 8 & 255), 0, 0, 0, 255, Plant::Harvest};
            float size = hash01(wx, wz, 92u);
            if (object == Block::Leaves) {
                float level = 0.0f;
                if (terrain_water_level(m_columns, (float)x, (float)z, level) && level > p.y) {
                    // O bloco é da grade; a folha, não: sai do centro da coluna e varia de tamanho em grupos, maiores
                    // junto da margem e miúdas para dentro do lago.
                    spot.plant = Plant::Lily;
                    spot.x += 0.76f*(hash01(wx, wz, 93u) - 0.5f);
                    spot.z += 0.76f*(hash01(wx, wz, 94u) - 0.5f);
                    spot.y = level + 0.02f*hash01(wx, wz, 95u);      // as que se encostam não disputam o mesmo plano
                    const float shore = smoothstep01(6.0f, 1.0f, m_land[(size_t)(z*kSide + x)]);
                    size = 0.45f*size*size + 0.30f*shore + 0.25f*smoothstep01(0.35f, 0.65f, ground_moisture((float)wx*6.0f, (float)wz*6.0f));
                    spot.size = (uint8_t)(24.0f + 50.0f*size);
                } else {
                    spot.size = (uint8_t)(50.0f + 16.0f*size);
                }
            } else {
                // Árvore só enquanto há folhagem em volta: madeira que o jogador pôs, ou que sobrou da colheita, é tora.
                int leaves = 0;
                for (int dz = -2; dz <= 2; ++dz)
                    for (int dx = -2; dx <= 2; ++dx) leaves += m_columns.get(x + dx, z + dz) == Block::Leaves;
                const bool tree = leaves >= 3 && m_columns.stack_height_at(x, z) == 0;
                spot.plant = !tree ? Plant::Log : (look >> 16) % 3 ? Plant::Tree : Plant::TreeSlim;
                if (tree) spot.size = (uint8_t)(62.0f + 24.0f*size);
            }
            m_out.blocks.push_back(spot);
        }
    }
}

Plants Planting::build(bool wild) {
    world_blocks();
    if (!wild) return std::move(m_out);
    for (const Stone& stone : build_stones(m_region, kStoneBorder)) {
        const int x = (int)std::floor(stone.x + 0.5f) - m_region.world_x(0), z = (int)std::floor(stone.z + 0.5f) - m_region.world_z(0);
        m_stones[(size_t)(std::clamp(z, 0, kSide - 1)*kSide + std::clamp(x, 0, kSide - 1))].push_back(stone);
    }
    for (int z = kMargin; z < kMargin + kBlockTiles; ++z) {
        for (int x = kMargin; x < kMargin + kBlockTiles; ++x) {
            wild_column(x, z);
            shore_column(x, z);
        }
    }
    for (size_t cell = 0; cell < m_out.cells.size(); ++cell) {
        for (size_t plant = 0; plant < (size_t)kCarpetPlants; ++plant) {
            std::vector<PlantSpot>& spots = m_carpet[cell][plant];
            std::stable_sort(spots.begin(), spots.end(), [](const PlantSpot& a, const PlantSpot& b) { return a.rank > b.rank; });
            m_out.cells[cell][plant] = {(uint32_t)m_out.carpet.size(), (uint32_t)spots.size()};
            m_out.carpet.insert(m_out.carpet.end(), spots.begin(), spots.end());
        }
    }
    return std::move(m_out);
}

// ============= Ruído dividido com os shaders =============

uint32_t mix(uint32_t x, uint32_t y, uint32_t seed) { return hash((int)x, (int)y, seed); }
float unit(uint32_t h) { return (float)(h & 0xFFFFFFu)/(float)0x1000000u; }

// Ruído de valor em oitavas que emenda nas bordas. `cells`: células por lado na primeira oitava.
std::vector<float> octaves(int cells, int count, uint32_t seed) {
    std::vector<float> out((size_t)(kNoiseSize*kNoiseSize), 0.0f);
    float gain = 1.0f;
    for (int octave = 0; octave < count; ++octave, cells *= 2, gain *= 0.55f) {
        for (int y = 0; y < kNoiseSize; ++y) {
            const float v = (float)(y*cells)/(float)kNoiseSize;
            const int y0 = (int)v;
            const float fy = smoothstep01(0.0f, 1.0f, v - (float)y0);
            for (int x = 0; x < kNoiseSize; ++x) {
                const float u = (float)(x*cells)/(float)kNoiseSize;
                const int x0 = (int)u;
                const float fx = smoothstep01(0.0f, 1.0f, u - (float)x0);
                auto at = [&](int dx, int dy) { return unit(mix((uint32_t)((x0 + dx)%cells), (uint32_t)((y0 + dy)%cells), seed + (uint32_t)octave)); };
                const float low = at(0, 0)*(1.0f - fx) + at(1, 0)*fx, high = at(0, 1)*(1.0f - fx) + at(1, 1)*fx;
                out[(size_t)(y*kNoiseSize + x)] += gain*(low*(1.0f - fy) + high*fy);
            }
        }
    }
    // Média 0,5 e desvio 0,2: os limiares dos shaders contam com isso.
    double sum = 0.0, squares = 0.0;
    for (const float v : out) { sum += v; squares += (double)v*v; }
    const float mean = (float)(sum/(double)out.size()), deviation = (float)std::sqrt(squares/(double)out.size() - (double)mean*mean);
    for (float& v : out) v = std::clamp(0.5f + 0.2f*(v - mean)/deviation, 0.0f, 1.0f);
    return out;
}

// Distância até a divisa entre placas irregulares: rachadura de gelo e de crosta de lava.
std::vector<float> plates(int cells, uint32_t seed) {
    std::vector<float> out((size_t)(kNoiseSize*kNoiseSize));
    for (int y = 0; y < kNoiseSize; ++y) {
        for (int x = 0; x < kNoiseSize; ++x) {
            const float u = (float)(x*cells)/(float)kNoiseSize, v = (float)(y*cells)/(float)kNoiseSize;
            float first = 9.0f, second = 9.0f;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    const int cx = (int)u + dx, cy = (int)v + dy;
                    const uint32_t wx = (uint32_t)((cx + cells)%cells), wy = (uint32_t)((cy + cells)%cells);
                    const float away = std::hypot((float)cx + unit(mix(wx, wy, seed)) - u, (float)cy + unit(mix(wx, wy, seed + 1)) - v);
                    if (away < first) { second = first; first = away; }
                    else if (away < second) second = away;
                }
            }
            out[(size_t)(y*kNoiseSize + x)] = std::min(second - first, 1.0f);
        }
    }
    return out;
}

// O canal verde do ruído, como a placa o leria no nível 0.
float sample_noise(float u, float v) {
    const std::vector<uint8_t>& pixels = noise_pixels();
    const float x = u*(float)kNoiseSize - 0.5f, y = v*(float)kNoiseSize - 0.5f;
    const float x0 = std::floor(x), y0 = std::floor(y), fx = x - x0, fy = y - y0;
    auto at = [&](int dx, int dy) {
        const int ix = ((int)x0 + dx) & (kNoiseSize - 1), iy = ((int)y0 + dy) & (kNoiseSize - 1);
        return (float)pixels[(size_t)(iy*kNoiseSize + ix)*4 + 1]/255.0f;
    };
    return (at(0, 0)*(1.0f - fx) + at(1, 0)*fx)*(1.0f - fy) + (at(0, 1)*(1.0f - fx) + at(1, 1)*fx)*fy;
}

}  // namespace

const PlantKind& plant_kind(Plant plant) { return kPlants[(size_t)plant]; }

float KeepClear::distance(float x, float z) const {
    const float dx = std::max({x0 - x, x - x1, 0.0f}), dz = std::max({z0 - z, z - z1, 0.0f});
    return std::hypot(dx, dz) - round;
}

const std::vector<uint8_t>& noise_pixels() {
    static const std::vector<uint8_t> pixels = [] {
        const std::vector<float> channels[4] = {octaves(4, 6, 11), octaves(4, 6, 29), octaves(16, 5, 47), plates(9, 71)};
        std::vector<uint8_t> out((size_t)(kNoiseSize*kNoiseSize)*4);
        for (size_t i = 0; i < out.size(); ++i) out[i] = (uint8_t)std::lround(channels[i%4][i/4]*255.0f);
        return out;
    }();
    return pixels;
}

// As mesmas leituras de terrain.fs: `broad` e `grain`.
float ground_moisture(float x, float z) {
    return 0.6f*sample_noise(x/190.0f + 0.21f, z/190.0f + 0.21f) + 0.4f*sample_noise(x/23.0f, z/23.0f);
}

Plants build_plants(const Region& region, const Ground& ground, const std::vector<KeepClear>& keep_clear, bool wild) {
    return Planting(region, ground, keep_clear).build(wild);
}

}  // namespace terrain
