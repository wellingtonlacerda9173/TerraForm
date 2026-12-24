#include "terrain/block.h"

#include "terrain_surface.h"

#include <algorithm>
#include <cmath>

namespace terrain {
namespace {

constexpr float kDeep = 2.6f;               // daqui para baixo a cor já não muda (terrain_water.glsl)
constexpr float kDry = -1e9f;

class WaterMesh {
public:
    explicit WaterMesh(const Region& region);
    void node(int tx, int tz, int size);
    std::vector<GroundVertex> triangles;

private:
    static constexpr int kSide = Region::kSide, kMargin = Region::kMargin, kGrid = kFineCells + 1;

    float level(int tx, int tz) const { return m_level[(size_t)((tz + kMargin)*kSide + tx + kMargin)]; }
    const GroundVertex& vertex(int gx, int gz) const { return m_vertices[(size_t)(gz*kGrid + gx)]; }
    void triangle(const GroundVertex& a, const GroundVertex& b, const GroundVertex& c) { triangles.insert(triangles.end(), {a, b, c}); }
    bool deep(int tx, int tz, int size) const;
    void column(int tx, int tz);

    const Region& m_region;
    std::array<float, (size_t)kSide*(size_t)kSide> m_level;     // superfície de cada coluna com água
    std::array<GroundVertex, (size_t)kGrid*(size_t)kGrid> m_vertices;
};

WaterMesh::WaterMesh(const Region& region) : m_region(region) {
    const World& columns = region.columns();
    m_level.fill(kDry);
    for (int z = 0; z < kSide; ++z) {
        for (int x = 0; x < kSide; ++x) {
            float y = 0.0f;
            if (columns.get_ground(x, z) == Block::Water && terrain_water_level(columns, (float)x, (float)z, y))
                m_level[(size_t)(z*kSide + x)] = y;
        }
    }
    std::vector<float> bed(m_vertices.size());
    terrain_grid_fill(columns, 2*kMargin, 2*kMargin, kGrid, kGrid, bed.data());
    for (int gz = 0; gz < kGrid; ++gz) {
        for (int gx = 0; gx < kGrid; ++gx) {
            // Média das colunas com água que tocam o vértice; no centro de uma coluna de margem, das vizinhas.
            float sum = 0.0f;
            int count = 0;
            auto gather = [&](int reach) {
                for (int tz = (gz - reach) >> 1; tz <= (gz + reach + 1) >> 1; ++tz)
                    for (int tx = (gx - reach) >> 1; tx <= (gx + reach + 1) >> 1; ++tx)
                        if (level(tx, tz) != kDry) { sum += level(tx, tz); ++count; }
            };
            gather(0);
            if (!count) gather(1);
            GroundVertex& v = m_vertices[(size_t)(gz*kGrid + gx)];
            v = {};
            v.y = count ? sum/(float)count : kDry;
            v.coarse_y = v.y - bed[(size_t)(gz*kGrid + gx)];        // fundura
            v.normal[1] = 127;
            v.gx = (uint8_t)gx;
            v.gz = (uint8_t)gz;
            v.bx = (uint8_t)region.bx();
            v.bz = (uint8_t)region.bz();
        }
    }
}

// Tudo fundo e no mesmo nível: não precisa de um vértice a cada meio metro por dentro.
bool WaterMesh::deep(int tx, int tz, int size) const {
    const float y = vertex(2*tx, 2*tz).y;
    for (int gz = 2*tz; gz <= 2*(tz + size); ++gz)
        for (int gx = 2*tx; gx <= 2*(tx + size); ++gx)
            if (vertex(gx, gz).coarse_y < kDeep || std::fabs(vertex(gx, gz).y - y) > 0.002f) return false;
    for (int z = tz; z <= tz + size; ++z)
        for (int x = tx; x <= tx + size; ++x)
            if (level(x, z) == kDry) return false;
    return true;
}

// As quatro células de meia-grade com canto no centro da coluna (tx, tz) e que ficam do lado de dentro.
void WaterMesh::column(int tx, int tz) {
    for (int half_z = 0; half_z < 2; ++half_z) {
        for (int half_x = 0; half_x < 2; ++half_x) {
            const int gx = 2*tx + half_x, gz = 2*tz + half_z;
            // Coluna dona desta célula, e as que ela toca.
            const int own_x = tx + half_x, own_z = tz + half_z, side_x = tx + 1 - half_x, side_z = tz + 1 - half_z;
            if (level(own_x, own_z) == kDry) {
                const float near_level = std::max({level(side_x, own_z), level(own_x, side_z), level(side_x, side_z)});
                // Margem seca abaixo do nível não está alagada: é parede que represa, ou água ainda a caminho.
                const World& columns = m_region.columns();
                if (near_level == kDry || (float)columns.height_at(own_x + kMargin, own_z + kMargin)*kHeightScale < near_level - 0.01f) continue;
            }
            const GroundVertex &a = vertex(gx, gz), &b = vertex(gx + 1, gz), &c = vertex(gx, gz + 1), &d = vertex(gx + 1, gz + 1);
            if (std::min({a.y, b.y, c.y, d.y}) == kDry) continue;
            if (std::max({a.coarse_y, b.coarse_y, c.coarse_y, d.coarse_y}) <= 0.0f) continue;       // toda aflorada
            if (((gx + gz) & 1) == 0) { triangle(a, d, b); triangle(a, c, d); }
            else { triangle(a, c, b); triangle(b, c, d); }
        }
    }
}

void WaterMesh::node(int tx, int tz, int size) {
    if (size == 1) return column(tx, tz);
    if (!deep(tx, tz, size)) {
        const int half = size/2;
        for (const auto& [dx, dz] : {std::pair{0, 0}, {half, 0}, {0, half}, {half, half}}) node(tx + dx, tz + dz, half);
        return;
    }
    // Leque com todos os vértices da borda: casa com qualquer vizinho sem deixar fresta.
    const int x0 = 2*tx, z0 = 2*tz, side = 2*size;
    const GroundVertex& center = vertex(x0 + size, z0 + size);
    for (int i = 0; i < side; ++i) {
        triangle(center, vertex(x0 + i + 1, z0), vertex(x0 + i, z0));
        triangle(center, vertex(x0 + i, z0 + side), vertex(x0 + i + 1, z0 + side));
        triangle(center, vertex(x0, z0 + i), vertex(x0, z0 + i + 1));
        triangle(center, vertex(x0 + side, z0 + i + 1), vertex(x0 + side, z0 + i));
    }
}

}  // namespace

std::vector<GroundVertex> build_water(const Region& region) {
    const World& columns = region.columns();
    if (std::find(columns.ground.begin(), columns.ground.end(), Block::Water) == columns.ground.end()) return {};
    WaterMesh mesh(region);
    mesh.node(0, 0, kBlockTiles);
    return std::move(mesh.triangles);
}

}  // namespace terrain
