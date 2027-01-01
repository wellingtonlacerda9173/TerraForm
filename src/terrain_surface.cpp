#include "terrain_surface.h"

#include "world.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

namespace {

// ============= Coluna =============

int floor_half(int half_steps) { return half_steps >> 1; }   // para baixo tambem nos negativos

// Fora do mapa repete a borda: height_at() responde 0 la' e abriria um abismo na beirada.
size_t column_index(const World& world, int tx, int tz) {
    return (size_t)std::clamp(tz, 0, world.h - 1) * (size_t)world.w + (size_t)std::clamp(tx, 0, world.w - 1);
}

// is_base_structure() e is_module() comparam nome a nome, e cada consulta de altura olha dezenas de
// colunas: a tabela e' o que mantem isto barato.
const std::array<bool, 256> kRigidBlock = [] {
    std::array<bool, 256> rigid{};
    for (int b = 0; b < kBlockTypeCount; ++b) rigid[(size_t)b] = is_base_structure((Block)b) || is_module((Block)b);
    return rigid;
}();

bool is_rigid(const World& world, size_t column) {
    return world.stack_height[column] > 0 || kRigidBlock[(size_t)world.ground[column]] ||
           kRigidBlock[(size_t)world.tiles[column]];
}

// ============= Altura no centro da coluna =============

// Media com as vizinhas da mesma natureza (solo com solo, agua com agua), pesada pela diferenca de
// altura d em unidades do mapa: max(0, 1 - (d/3)^2)^2. Os degraus de uma unidade das encostas suaves
// somem; a partir de 3 unidades (0,75 m) a vizinha nao conta, e por isso buraco cavado e penhasco saem
// intactos.
constexpr int kFilterRadius = 2;
constexpr int kEdgeUnits = 3;
constexpr float kFilterWeight[kEdgeUnits] = {1.0f, 64.0f / 81.0f, 25.0f / 81.0f};

struct FilteredColumn {
    float y;
    float wet;   // fracao de agua nas colunas em volta: 0,5 na linha d'agua, seja ela reta ou em escada
};

FilteredColumn filter_column(const World& world, int tx, int tz, bool water) {
    const int height = world.heightmap[column_index(world, tx, tz)];
    float total = 0.0f, weight = 0.0f;
    int wet = 0, level = std::numeric_limits<int>::min();
    for (int dz = -kFilterRadius; dz <= kFilterRadius; ++dz) {
        const size_t row = column_index(world, 0, tz + dz);
        for (int dx = -kFilterRadius; dx <= kFilterRadius; ++dx) {
            const size_t column = row + (size_t)std::clamp(tx + dx, 0, world.w - 1);
            const bool is_water = world.ground[column] == Block::Water;
            wet += is_water;
            const int difference = std::abs(world.heightmap[column] - height);
            if (difference >= kEdgeUnits || is_rigid(world, column)) continue;
            if (is_water != water) {
                if (std::max(std::abs(dx), std::abs(dz)) == 1) level = std::max(level, (int)world.heightmap[column]);
                continue;
            }
            total += kFilterWeight[difference] * (float)(world.heightmap[column] - height);
            weight += kFilterWeight[difference];
        }
    }
    constexpr int kColumns = (2 * kFilterRadius + 1) * (2 * kFilterRadius + 1);
    FilteredColumn result{(float)height + total / weight, (float)wet / (float)kColumns};
    // Margem que segura agua fica acima dela, senao a agua sobraria no ar; e um pouco mais alta quanto mais
    // terra tem em volta, para a linha d'agua passar entre as colunas em vez de contornar uma por uma.
    if (!water && level <= height) {
        result.y = std::max(result.y, (float)level + std::clamp(5.0f * (0.5f - result.wet), 0.1f, 0.8f));
    }
    result.y *= kHeightScale;
    return result;
}

// ============= Leito =============

constexpr int kShoreSearch = 5;

struct ShoreOffset {
    int dx, dz;
    float distance;
};

// Deslocamentos ate kShoreSearch colunas, do mais perto para o mais longe: a primeira margem encontrada
// e' a mais proxima.
const std::vector<ShoreOffset> kShoreOffsets = [] {
    std::vector<ShoreOffset> offsets;
    for (int dz = -kShoreSearch; dz <= kShoreSearch; ++dz) {
        for (int dx = -kShoreSearch; dx <= kShoreSearch; ++dx) {
            const float distance = std::hypot((float)dx, (float)dz);
            if (distance > 0.0f && distance < (float)kShoreSearch) offsets.push_back({dx, dz, distance});
        }
    }
    std::stable_sort(offsets.begin(), offsets.end(),
                     [](const ShoreOffset& a, const ShoreOffset& b) { return a.distance < b.distance; });
    return offsets;
}();

// Praia: 0,26 m na primeira coluna, 1,5 m na terceira, 3 m da quinta em diante. A coluna de margem mais
// proxima da' a distancia; a fracao molhada corrige os dentes que uma margem em escada deixaria.
float water_depth(const World& world, int tx, int tz, float wet) {
    constexpr size_t kInsideFilter = (2 * kFilterRadius + 1) * (2 * kFilterRadius + 1) - 1;   // os primeiros da lista
    const bool shore_nearby = wet < 1.0f;
    float distance = (float)kShoreSearch;
    for (size_t i = shore_nearby ? 0 : kInsideFilter; i < kShoreOffsets.size(); ++i) {
        const ShoreOffset& offset = kShoreOffsets[i];
        if (world.ground[column_index(world, tx + offset.dx, tz + offset.dz)] == Block::Water) continue;
        distance = offset.distance;
        break;
    }
    distance -= 0.5f;   // do centro da coluna ate' a linha d'agua
    if (shore_nearby) distance += std::clamp(5.0f * (wet - 0.5f) - distance, -0.3f, 0.3f);
    return 0.5f * distance + 0.0375f * distance * distance;
}

// ============= Vertices =============

struct ColumnTop {
    float y;
    bool rigid;
};

ColumnTop column_top(const World& world, int tx, int tz) {
    const size_t column = column_index(world, tx, tz);
    if (is_rigid(world, column)) return {(float)world.heightmap[column] * kHeightScale, true};
    if (world.ground[column] == Block::Water) {
        const FilteredColumn surface = filter_column(world, tx, tz, true);
        return {surface.y - water_depth(world, tx, tz, surface.wet), false};
    }
    return {filter_column(world, tx, tz, false).y, false};
}

// Um vertice tem um valor so', seja qual for a coluna de onde se olha: e' o que impede fresta. Coluna
// rigida manda nas proprias arestas e o relevo em volta se ajusta; entre duas rigidas vale a mais alta,
// senao sobraria um vao embaixo do bloco de cima.
template <class Columns>
float vertex_y(int hx, int hz, const Columns& columns) {
    float sum = 0.0f, rigid = -std::numeric_limits<float>::infinity();
    int count = 0;
    for (int tz = floor_half(hz); tz <= floor_half(hz + 1); ++tz) {
        for (int tx = floor_half(hx); tx <= floor_half(hx + 1); ++tx) {
            const ColumnTop& top = columns(tx, tz);
            if (top.rigid) rigid = std::max(rigid, top.y);
            sum += top.y;
            ++count;
        }
    }
    return std::isfinite(rigid) ? rigid : sum / (float)count;
}

// ============= Ponto qualquer =============

struct Facet {
    float y;
    float slope_x, slope_z;   // metros de subida por metro andado
};

Facet facet_at(const World& world, float x, float z) {
    const int hx = (int)std::floor(x * 2.0f), hz = (int)std::floor(z * 2.0f);
    const float u = x * 2.0f - (float)hx, v = z * 2.0f - (float)hz;

    const int tx = floor_half(hx), tz = floor_half(hz);
    const ColumnTop around[4] = {column_top(world, tx, tz), column_top(world, tx + 1, tz),
                                 column_top(world, tx, tz + 1), column_top(world, tx + 1, tz + 1)};
    const auto columns = [&](int cx, int cz) -> const ColumnTop& { return around[(cz - tz) * 2 + (cx - tx)]; };
    const float a = vertex_y(hx, hz, columns), b = vertex_y(hx + 1, hz, columns);
    const float c = vertex_y(hx, hz + 1, columns), d = vertex_y(hx + 1, hz + 1, columns);

    // a---b   Diagonal a-d com (hx + hz) par, b-c com impar (ver o cabecalho).
    // |   |
    // c---d
    float rise_u, rise_v, y;
    if (((hx + hz) & 1) == 0) {
        rise_u = u >= v ? b - a : d - c;
        rise_v = u >= v ? d - b : c - a;
        y = a + rise_u * u + rise_v * v;
    } else if (u + v <= 1.0f) {
        rise_u = b - a;
        rise_v = c - a;
        y = a + rise_u * u + rise_v * v;
    } else {
        rise_u = d - c;
        rise_v = d - b;
        y = d - rise_u * (1.0f - u) - rise_v * (1.0f - v);
    }
    return {y, rise_u * 2.0f, rise_v * 2.0f};
}

}  // namespace

bool terrain_tile_is_rigid(const World& world, int tx, int tz) {
    return is_rigid(world, column_index(world, tx, tz));
}

float terrain_surface_y(const World& world, float x, float z) { return facet_at(world, x, z).y; }

Vec3 terrain_surface_normal(const World& world, float x, float z) {
    const Facet facet = facet_at(world, x, z);
    return vec3_normalize({-facet.slope_x, 1.0f, -facet.slope_z});
}

float terrain_grid_y(const World& world, int hx, int hz) {
    return vertex_y(hx, hz, [&](int tx, int tz) { return column_top(world, tx, tz); });
}

void terrain_grid_fill(const World& world, int hx0, int hz0, int nx, int nz, float* out_y) {
    const int tx0 = floor_half(hx0), tz0 = floor_half(hz0);
    const int columns_x = floor_half(hx0 + nx) - tx0 + 1, columns_z = floor_half(hz0 + nz) - tz0 + 1;
    std::vector<ColumnTop> tops((size_t)columns_x * (size_t)columns_z);
    for (int z = 0; z < columns_z; ++z) {
        for (int x = 0; x < columns_x; ++x) {
            tops[(size_t)z * (size_t)columns_x + (size_t)x] = column_top(world, tx0 + x, tz0 + z);
        }
    }
    const auto columns = [&](int tx, int tz) -> const ColumnTop& {
        return tops[(size_t)(tz - tz0) * (size_t)columns_x + (size_t)(tx - tx0)];
    };
    for (int z = 0; z < nz; ++z) {
        for (int x = 0; x < nx; ++x) *out_y++ = vertex_y(hx0 + x, hz0 + z, columns);
    }
}

bool terrain_water_level(const World& world, float x, float z, float& out_y) {
    // Coluna seca abaixo do nivel nao esta alagada (parede que represa, ou agua ainda a caminho).
    const int nearest_x = world_to_tile(x), nearest_z = world_to_tile(z);
    const size_t nearest = column_index(world, nearest_x, nearest_z);

    const int tx = (int)std::floor(x), tz = (int)std::floor(z);
    const float u = x - (float)tx, v = z - (float)tz;
    float total = 0.0f, weight = 0.0f;
    for (int cz = 0; cz <= 1; ++cz) {
        for (int cx = 0; cx <= 1; ++cx) {
            const size_t column = column_index(world, tx + cx, tz + cz);
            if (world.ground[column] != Block::Water || is_rigid(world, column)) continue;
            const float w = (cx ? u : 1.0f - u) * (cz ? v : 1.0f - v);
            total += w * filter_column(world, tx + cx, tz + cz, true).y;
            weight += w;
        }
    }
    if (weight <= 0.0f) return false;
    const float level = total / weight;
    constexpr float kRounding = 0.01f;   // a media dos niveis passa do nivel por um fio e cortaria a margem rasa
    if (world.ground[nearest] != Block::Water && (float)world.heightmap[nearest] * kHeightScale < level - kRounding) return false;
    if (terrain_surface_y(world, x, z) >= level) return false;
    out_y = level;
    return true;
}

float terrain_ceiling_y(const World& world, int tx, int tz) {
    int highest = std::numeric_limits<int>::min();
    for (int dz = -1; dz <= 1; ++dz) {
        for (int dx = -1; dx <= 1; ++dx) highest = std::max(highest, (int)world.heightmap[column_index(world, tx + dx, tz + dz)]);
    }
    return (float)(highest + kEdgeUnits) * kHeightScale;   // o filtro so' sobe por vizinhas a menos de kEdgeUnits
}

float terrain_support_y(const World& world, float x, float z) {
    const int tx = world_to_tile(x), tz = world_to_tile(z);
    const float above_soil = get_block_height(object_block_at(world, tx, tz)) + (float)world.stack_height_at(tx, tz);
    if (above_soil <= 0.0f || !world.in_bounds(tx, tz)) return terrain_surface_y(world, x, z);
    return terrain_grid_y(world, 2 * tx, 2 * tz) + above_soil;
}

float terrain_rest_y(const World& world, float x, float z) {
    const float support = terrain_support_y(world, x, z);
    float level = 0.0f;
    return terrain_water_level(world, x, z, level) ? std::max(support, level) : support;
}
