// O grande degelo: rachaduras, gelo que vira agua coluna por coluna e o rio que se abre a partir do lago.
// A agua e o relevo vao no save com o mundo; daqui so' se guarda ha' quanto tempo o gelo cedeu e o tracado do rio.

#include "campaign/campaign_act3.h"

#include "audio.h"
#include "camera.h"
#include "campaign/campaign_act4.h"
#include "math_core.h"
#include "modules_building.h"
#include "player_physics.h"
#include "raymath.h"
#include "session_state.h"
#include "world.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <queue>

extern int g_base_x, g_base_y;
extern bool g_surface_dirty;

namespace campaign {
namespace {

constexpr float kLakeReach = 120.0f;       // alem disto sobra uma plataforma de gelo
constexpr float kFloeCell = 5.0f;
constexpr float kProbeLife = 150.0f;
constexpr float kBatch = 0.5f;             // cada lote refaz as malhas da frente de degelo

struct Melting { int16_t x, z; float at; };
struct Shore { int16_t x, z; int ice; float edge; };       // coluna seca a `edge` metros de cells[ice]
enum Zone : uint8_t { kOutside, kInLake, kOnShore };
struct Lake {
    bool known = false;
    int level = 0, left = 0, top = 0;
    std::vector<uint8_t> zone;             // janela quadrada em volta da sonda
    std::vector<Melting> cells;            // em ordem de derreter
    std::vector<Shore> shore;              // na ordem do gelo que as segura
    size_t done = 0, shore_done = 0;
    std::vector<Crack> cracks;
    std::vector<Floe> floes;
};
Lake s_lake;
SESSION_STATE(s_lake);
constexpr int kSide = 2 * (int)kLakeReach + 1;

struct RiverCell { int16_t x, z, node; float edge; };      // edge: metros alem da margem; negativo = agua
std::vector<RiverCell> s_river;
size_t s_river_done = 0;
bool s_river_known = false;
SESSION_STATE(s_river);
SESSION_STATE(s_river_done);
SESSION_STATE(s_river_known);

bool frozen_or_wet(Block b) { return b == Block::Ice || b == Block::Water; }

int cell_of(int x, int z) {
    const int dx = x - s_lake.left, dz = z - s_lake.top;
    return dx < 0 || dz < 0 || dx >= kSide || dz >= kSide ? -1 : dz * kSide + dx;
}
Zone zone_at(int x, int z) {
    const int cell = cell_of(x, z);
    return cell >= 0 && !s_lake.zone.empty() ? (Zone)s_lake.zone[(size_t)cell] : kOutside;
}
bool inside(int x, int z) { return zone_at(x, z) == kInLake; }

// Obra do jogador: nem o gelo nem o barranco debaixo dela cedem.
bool built_on(int x, int z) { return is_module(g_world->get(x, z)) || g_world->stack_height_at(x, z) > 0; }

// ============================================================================ margem

// Praia no nivel da agua e, depois dela, um barranco que se sobe andando. Sem a praia a margem sai em dente de
// serra: a linha d'agua so' e' alisada (terrain_surface.cpp) quando a primeira coluna seca tem a altura dela.
constexpr int kBankRise = 2;                       // alem da praia, pelo menos 0,5 m acima da agua
constexpr float kBeach = 1.6f, kBankSlope = 1.7f, kShoreReach = 4.5f;
constexpr float kLevee = 3.5f;                     // ate' aqui o vale mais baixo que o rio e' aterrado

int bank_top(int water, float edge) {
    return edge < kBeach ? water : water + kBankRise + (int)std::floor(kBankSlope * (edge - kBeach));
}

// ============================================================================ o lago

struct Plate { float x, z; int id; float near_by, second; };

// A placa de gelo a que o ponto pertence: a semente mais perto numa grade irregular.
Plate plate_at(float x, float z) {
    Plate best{0.0f, 0.0f, 0, 1e9f, 1e9f};
    const int cx = (int)std::floor(x / kFloeCell), cz = (int)std::floor(z / kFloeCell);
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx) {
            const int gx = cx + dx, gz = cz + dz;
            const float sx = ((float)gx + 0.15f + 0.7f * place_hash(gx, gz)) * kFloeCell, sz = ((float)gz + 0.15f + 0.7f * place_hash(gz, gx + 91)) * kFloeCell;
            const float d = std::hypot(sx - x, sz - z);
            if (d < best.near_by) best = {sx, sz, gz * 7919 + gx, d, best.near_by};
            else best.second = std::min(best.second, d);
        }
    return best;
}

float melt_time(const Plate& plate, SitePos probe, float far) {
    const float d = std::hypot(plate.x - (float)probe.x, plate.z - (float)probe.z) / far;
    return kMeltGrace + kMeltSpread * std::pow(std::min(d, 1.0f), 0.85f) + 5.0f * place_hash(plate.id, 3);
}

// Raios que saem da sonda, entortam e se dividem.
void grow_crack(float x, float z, float angle, float away, float width, int salt) {
    constexpr float kStep = 2.6f;
    for (int i = 0; i < 40 && width > 0.03f && s_lake.cracks.size() < 420; ++i) {
        angle += (place_hash(salt, i) - 0.5f) * 0.75f;
        const float nx = x + std::cos(angle) * kStep, nz = z + std::sin(angle) * kStep;
        if (!inside(world_to_tile(nx), world_to_tile(nz))) return;
        s_lake.cracks.push_back({x, z, nx, nz, width, away});
        away += kStep;
        width *= 0.965f;
        if (i > 1 && place_hash(salt + 5, i) < 0.24f) {
            const float side = place_hash(salt + 9, i) < 0.5f ? -1.0f : 1.0f;
            grow_crack(nx, nz, angle + side * (0.6f + 0.5f * place_hash(salt + 11, i)), away, 0.62f * width, salt * 31 + i + 1);
        }
        x = nx;
        z = nz;
    }
}

void flood_lake(SitePos probe) {
    const World& world = *g_world;
    int start_x = -1, start_z = -1, best = 15 * 15;
    for (int dz = -14; dz <= 14; ++dz)
        for (int dx = -14; dx <= 14; ++dx)
            if (dx * dx + dz * dz < best && frozen_or_wet(world.get_ground(probe.x + dx, probe.z + dz))) {
                best = dx * dx + dz * dz;
                start_x = probe.x + dx;
                start_z = probe.z + dz;
            }
    s_lake.left = probe.x - (int)kLakeReach;
    s_lake.top = probe.z - (int)kLakeReach;
    s_lake.zone.assign((size_t)kSide * kSide, kOutside);
    if (start_x < 0) return;
    s_lake.level = world.height_at(start_x, start_z);
    std::vector<std::pair<int, int>> open = {{start_x, start_z}};
    s_lake.zone[(size_t)cell_of(start_x, start_z)] = kInLake;
    while (!open.empty()) {
        const auto [x, z] = open.back();
        open.pop_back();
        for (const auto& [dx, dz] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
            const int nx = x + dx, nz = z + dz, cell = cell_of(nx, nz);
            if (cell < 0 || !world.in_bounds(nx, nz) || s_lake.zone[(size_t)cell] == kInLake || std::hypot((float)(nx - probe.x), (float)(nz - probe.z)) > kLakeReach) continue;
            if (!frozen_or_wet(world.get_ground(nx, nz)) || std::abs(world.height_at(nx, nz) - s_lake.level) > 1) continue;
            s_lake.zone[(size_t)cell] = kInLake;
            open.push_back({nx, nz});
        }
    }
}

void plan_melting(SitePos probe) {
    float far = 10.0f;
    for (int i = 0; i < kSide * kSide; ++i)
        if (s_lake.zone[(size_t)i] == kInLake) far = std::max(far, std::hypot((float)(i % kSide) - kLakeReach, (float)(i / kSide) - kLakeReach));
    for (int i = 0; i < kSide * kSide; ++i) {
        if (s_lake.zone[(size_t)i] != kInLake) continue;
        const int x = s_lake.left + i % kSide, z = s_lake.top + i / kSide;
        const Plate plate = plate_at((float)x, (float)z);
        const float at = melt_time(plate, probe, far);
        const bool seam = plate.second - plate.near_by < 1.1f;
        s_lake.cells.push_back({(int16_t)x, (int16_t)z, std::max(0.75f * kMeltGrace, at - (seam ? 3.5f : 0.0f))});
        // Uma placa em tres sobra boiando, no lugar em que estava.
        if (std::hypot((float)x - plate.x, (float)z - plate.z) < 0.71f && std::fabs((float)x - plate.x) <= 0.5f && std::fabs((float)z - plate.z) <= 0.5f && place_hash(plate.id, 17) < 0.42f)
            s_lake.floes.push_back({plate.x, plate.z, 0.9f + 0.9f * place_hash(plate.id, 19), 6.28f * place_hash(plate.id, 23), at});
    }
    std::sort(s_lake.cells.begin(), s_lake.cells.end(), [](const Melting& a, const Melting& b) {
        return a.at != b.at ? a.at < b.at : a.z != b.z ? a.z < b.z : a.x < b.x;
    });
}

// As colunas secas em volta do lago, cada uma presa ao gelo mais perto dela: ele derrete e a margem cede junto.
void plan_shore() {
    std::vector<int> nearest((size_t)kSide * kSide, -1);
    std::vector<float> edges((size_t)kSide * kSide, kShoreReach);
    constexpr int kAround = (int)kShoreReach + 1;
    for (int i = 0; i < (int)s_lake.cells.size(); ++i) {
        const Melting& ice = s_lake.cells[(size_t)i];
        if (inside(ice.x + 1, ice.z) && inside(ice.x - 1, ice.z) && inside(ice.x, ice.z + 1) && inside(ice.x, ice.z - 1)) continue;
        for (int dz = -kAround; dz <= kAround; ++dz)
            for (int dx = -kAround; dx <= kAround; ++dx) {
                const int cell = cell_of(ice.x + dx, ice.z + dz);
                const float edge = std::hypot((float)dx, (float)dz) - 0.5f;
                if (cell < 0 || s_lake.zone[(size_t)cell] == kInLake || edge >= edges[(size_t)cell]) continue;
                edges[(size_t)cell] = edge;
                nearest[(size_t)cell] = i;
            }
    }
    for (int cell = 0; cell < kSide * kSide; ++cell) {
        if (nearest[(size_t)cell] < 0) continue;
        s_lake.zone[(size_t)cell] = kOnShore;
        s_lake.shore.push_back({(int16_t)(s_lake.left + cell % kSide), (int16_t)(s_lake.top + cell / kSide), nearest[(size_t)cell], edges[(size_t)cell]});
    }
    std::stable_sort(s_lake.shore.begin(), s_lake.shore.end(), [](const Shore& a, const Shore& b) { return a.ice < b.ice; });
}

const Lake& lake() {
    const SitePos probe = site(Site::FrozenLake);
    if (s_lake.known || !g_world || !probe.valid()) return s_lake;
    s_lake = {};
    s_lake.known = true;
    flood_lake(probe);
    plan_melting(probe);
    plan_shore();
    for (int i = 0; i < 11; ++i)
        grow_crack((float)probe.x, (float)probe.z, 0.5712f * (float)i + 0.4f * place_hash(i, 41), 0.6f, 0.15f + 0.07f * place_hash(i, 43), i * 101 + 7);
    return s_lake;
}

// Uma coluna da margem do lago: o terreno so' desce, nunca sobe.
void wear_shore(const Shore& cell, int water) {
    World& world = *g_world;
    const Block ground = world.get_ground(cell.x, cell.z);
    if (!world.in_bounds(cell.x, cell.z) || built_on(cell.x, cell.z) || frozen_or_wet(ground) || ground == Block::Lava) return;
    const int height = world.height_at(cell.x, cell.z), target = std::min(height, bank_top(water, cell.edge));
    if (target != height) world.set_height(cell.x, cell.z, (int16_t)target);
}

// Verdadeiro so' na hora em que derrete: o que ja' era agua ao carregar nao mexe na margem de novo.
bool melt(const Melting& cell) {
    World& world = *g_world;
    if (world.get_ground(cell.x, cell.z) != Block::Ice || built_on(cell.x, cell.z)) return false;
    world.set_ground(cell.x, cell.z, Block::Water);
    if (get_block_height(world.get(cell.x, cell.z)) > 0.0f) world.set(cell.x, cell.z, Block::Air);
    return true;
}

void melt_until(float now) {
    lake();
    for (; s_lake.done < s_lake.cells.size() && s_lake.cells[s_lake.done].at <= now; ++s_lake.done) {
        const Melting& cell = s_lake.cells[s_lake.done];
        const bool melted = melt(cell);
        for (; s_lake.shore_done < s_lake.shore.size() && s_lake.shore[s_lake.shore_done].ice == (int)s_lake.done; ++s_lake.shore_done)
            if (melted) wear_shore(s_lake.shore[s_lake.shore_done], g_world->height_at(cell.x, cell.z));
        g_surface_dirty = g_surface_dirty || melted;
    }
}

// ============================================================================ o tracado do rio

constexpr int kGrid = 2, kReach = 300;             // procura numa grade de 2 m, ate' 300 m da sonda
constexpr float kHalfWidth = 3.2f, kPool = 8.5f, kValley = 13.0f;

// A busca inteira custa mais que um quadro: quem a usa manda avancar aos poucos (search_ahead).
class RiverFinder {
public:
    RiverFinder(const World& world, SitePos probe) : m_world(&world), m_probe(probe), m_nodes((size_t)kSize * kSize) { open_shore(); }

    // Assenta ate' `budget` nos; true = ja' procurou tudo.
    bool advance(int budget) {
        for (; budget > 0 && !m_queue.empty(); --budget) {
            const auto [cost, cell] = m_queue.top();
            m_queue.pop();
            if (!m_nodes[(size_t)cell].settled) settle(cell, cost);
        }
        return m_queue.empty();
    }

    // Uma obra pode ter nascido no caminho achado enquanto a busca andava.
    bool still_free() const {
        for (int cell = m_best; cell >= 0; cell = m_nodes[(size_t)cell].parent)
            if (m_nodes[(size_t)cell].parent >= 0 && !allowed(x_of(cell), z_of(cell))) return false;
        return true;
    }

    // Vazio = nao ha' por onde. A altura da agua sai do chao de agora.
    std::vector<RiverNode> river() const { return m_best < 0 ? std::vector<RiverNode>{} : smooth(path_to(m_best)); }

private:
    static constexpr int kSize = 2 * kReach / kGrid + 1;
    enum class Answer : uint8_t { Unknown, No, Yes };
    struct Node {
        float cost = 1e9f, length = 0.0f;
        int parent = -1;
        int16_t surface = 0, low = 0, high = 0;
        bool settled = false, measured = false;
        Answer free = Answer::Unknown;              // o terreno de cada no' e' consultado uma vez so'
    };
    struct Point { float x, z; };

    int x_of(int cell) const { return m_probe.x + (cell % kSize) * kGrid - kReach; }
    int z_of(int cell) const { return m_probe.z + (cell / kSize) * kGrid - kReach; }
    float from_probe(int cell) const { return std::hypot((float)(x_of(cell) - m_probe.x), (float)(z_of(cell) - m_probe.z)); }

    // O chao mais baixo e o mais alto a `radius` do ponto, sem contar o proprio lago.
    std::pair<int, int> ground_band(float x, float z, float radius) const {
        int low = 1 << 20, high = -(1 << 20);
        for (int ring = 0; ring <= 2; ++ring)
            for (int i = 0; i < (ring ? 8 : 1); ++i) {
                const float a = (float)i * kPi / 4.0f, r = radius * 0.5f * (float)ring;
                const int px = world_to_tile(x + r * std::cos(a)), pz = world_to_tile(z + r * std::sin(a));
                if (inside(px, pz)) continue;
                low = std::min(low, (int)m_world->height_at(px, pz));
                high = std::max(high, (int)m_world->height_at(px, pz));
            }
        return {low, high};
    }

    // Base, obras, outros lugares da historia, lava e outras aguas: o rio passa longe.
    bool allowed(int x, int z) const {
        if (x < 40 || z < 40 || x >= m_world->w - 40 || z >= m_world->h - 40) return false;
        if (std::hypot((float)(x - g_base_x), (float)(z - g_base_y)) < 95.0f) return false;
        for (int i = 1; i < kSiteCount; ++i) {
            const SitePos at = site((Site)i);
            if ((Site)i != Site::FrozenLake && at.valid() && std::hypot((float)(x - at.x), (float)(z - at.z)) < 30.0f) return false;
        }
        if (has(kAct4Ready) && std::hypot((float)x - m_arena.x, (float)z - m_arena.y) < kArenaFlat + 15.0f) return false;
        for (int dz = -8; dz <= 8; dz += 4)
            for (int dx = -8; dx <= 8; dx += 4) {
                const int px = x + dx, pz = z + dz;
                if (inside(px, pz)) continue;
                const Block ground = m_world->get_ground(px, pz);
                if (ground == Block::Lava || frozen_or_wet(ground) || is_module(m_world->get(px, pz)) || m_world->stack_height_at(px, pz) > 0) return false;
            }
        return true;
    }

    void open_shore() {
        for (int cell = 0; cell < kSize * kSize; ++cell) {
            const int x = x_of(cell), z = z_of(cell);
            if (!inside(x, z) || (inside(x + 2, z) && inside(x - 2, z) && inside(x, z + 2) && inside(x, z - 2))) continue;
            m_nodes[(size_t)cell].cost = 0.35f * from_probe(cell);      // de preferencia onde o jogador esta' olhando
            m_nodes[(size_t)cell].surface = (int16_t)lake().level;
            m_queue.push({m_nodes[(size_t)cell].cost, cell});
        }
    }

    void measure(int cell, Node& node) const {
        if (node.measured) return;
        const auto [low, high] = ground_band((float)x_of(cell), (float)z_of(cell), 3.6f);
        node.measured = true;
        node.low = (int16_t)std::min(low, 32000);
        node.high = (int16_t)std::max(high, -32000);
    }
    bool free(int cell, Node& node) const {
        if (node.free == Answer::Unknown) node.free = allowed(x_of(cell), z_of(cell)) ? Answer::Yes : Answer::No;
        return node.free == Answer::Yes;
    }

    void relax(int cell, int dx, int dz) {
        const int cx = cell % kSize + dx, cz = cell / kSize + dz;
        if (cx < 0 || cz < 0 || cx >= kSize || cz >= kSize) return;
        const int next = cz * kSize + cx;
        Node& to = m_nodes[(size_t)next];
        if (to.settled || inside(x_of(next), z_of(next)) || from_probe(next) > (float)kReach) return;
        const Node& from = m_nodes[(size_t)cell];
        measure(next, to);
        if (to.low > to.high) return;
        const int surface = std::min<int>(from.surface, to.low - kBankRise), cut = to.high - surface, fall = from.surface - surface;
        if (cut > 30 || surface < 2) return;
        const float length = (float)kGrid * std::hypot((float)dx, (float)dz);
        const float cost = from.cost + length * (1.0f + 0.10f * (float)std::max(0, cut - 4) + 0.9f * place_hash(cx / 4, cz / 4)) + 0.8f * (float)std::max(0, fall - 2);
        if (cost >= to.cost || !free(next, to)) return;
        to.cost = cost;
        to.length = from.length + length;
        to.parent = cell;
        to.surface = (int16_t)surface;
        m_queue.push({cost, next});
    }

    // Assenta um no' e ve' se o rio podia terminar nele: mais baixo que o lago, onde caiba uma lagoa.
    void settle(int cell, float cost) {
        Node& node = m_nodes[(size_t)cell];
        node.settled = true;
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx)
                if (dx || dz) relax(cell, dx, dz);
        if (node.length < 120.0f || node.length > 240.0f || from_probe(cell) > 280.0f) return;
        const float score = 3.0f * (float)std::min(40, lake().level - node.surface) + 0.35f * from_probe(cell) - 0.30f * cost;
        if (score <= m_best_score) return;
        const auto [low, high] = ground_band((float)x_of(cell), (float)z_of(cell), kPool + 2.0f);
        if (low - kBankRise < node.surface - 6 || high - node.surface > 22) return;
        m_best_score = score;
        m_best = cell;
    }

    std::vector<Point> path_to(int end) const {
        std::vector<Point> path;
        for (int cell = end; cell >= 0; cell = m_nodes[(size_t)cell].parent) path.push_back({(float)x_of(cell), (float)z_of(cell)});
        std::reverse(path.begin(), path.end());
        return path;
    }

    // Arredonda as quinas da grade, reparte de metro em metro e recalcula a altura: a agua nunca sobe.
    std::vector<RiverNode> smooth(std::vector<Point> path) const {
        for (int pass = 0; pass < 6; ++pass) {
            const std::vector<Point> old = path;
            for (size_t i = 1; i + 1 < path.size(); ++i) path[i] = {0.25f * old[i - 1].x + 0.5f * old[i].x + 0.25f * old[i + 1].x, 0.25f * old[i - 1].z + 0.5f * old[i].z + 0.25f * old[i + 1].z};
        }
        std::vector<RiverNode> nodes;
        int surface = lake().level;
        float carry = 0.0f;
        for (size_t i = 0; i + 1 < path.size(); ++i) {
            const Point a = path[i], b = path[i + 1];
            const float length = std::max(0.01f, std::hypot(b.x - a.x, b.z - a.z));
            for (; carry < length; carry += 1.0f) {
                const float x = a.x + (b.x - a.x) * carry / length, z = a.z + (b.z - a.z) * carry / length;
                const auto [low, high] = ground_band(x, z, 3.6f);
                if (low <= high) surface = std::min(surface, low - kBankRise);
                nodes.push_back({(int16_t)std::lround(x), (int16_t)std::lround(z), (int16_t)surface});
            }
            carry -= length;
        }
        const auto [low, high] = ground_band(path.back().x, path.back().z, kPool);
        for (size_t i = nodes.size() - std::min<size_t>(nodes.size(), 8); i < nodes.size(); ++i) nodes[i].level = (int16_t)std::min<int>(nodes[i].level, low <= high ? low - kBankRise : nodes[i].level);
        return nodes;
    }

    const World* m_world;
    Vec2 m_arena = arena_center();         // o campo da luta do Ato IV, longe do pe' da Sementeira
    SitePos m_probe;
    std::vector<Node> m_nodes;
    using Entry = std::pair<float, int>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> m_queue;
    int m_best = -1;
    float m_best_score = -1e9f;
};

constexpr int kWholeSearch = 1 << 30;
constexpr float kSearchPerSecond = 3000.0f;        // nos: a grade toda sai em meio minuto, dos 80 s que a sonda leva
std::shared_ptr<RiverFinder> s_search;
SESSION_STATE(s_search);

RiverFinder& search_from(SitePos probe) {
    lake();
    if (!s_search) s_search = std::make_shared<RiverFinder>(*g_world, probe);
    return *s_search;
}

// Enquanto a sonda fura, um pouco por quadro: quando o gelo cede, o tracado ja' esta' pronto.
void search_ahead(float dt) {
    const Step* step = current_step();
    if (step && step->kind == StepKind::Protect && step->effect == Effect::Thaw)
        search_from(site(Site::FrozenLake)).advance((int)std::ceil(kSearchPerSecond * dt));
}

// ============================================================================ a agua abre caminho

float half_width(int node, int count) {
    const float pool = smoothstep01((float)(count - 14), (float)(count - 4), (float)node);
    return Lerp(kHalfWidth + 0.7f * std::sin(0.11f * (float)node) + 1.4f * (1.0f - smoothstep01(0.0f, 9.0f, (float)node)), kPool, pool);
}

// Cada coluna do vale fica com o trecho de rio cuja margem esta' mais perto.
void plan_river() {
    s_river.clear();
    s_river_done = 0;
    s_river_known = true;
    const std::vector<RiverNode>& nodes = g_progress.river;
    if (nodes.empty()) return;
    int left = 1 << 20, top = 1 << 20, right = 0, bottom = 0;
    const int reach = (int)std::ceil(kPool + kValley);
    for (const RiverNode& n : nodes) {
        left = std::min(left, n.x - reach);
        top = std::min(top, n.z - reach);
        right = std::max(right, n.x + reach);
        bottom = std::max(bottom, n.z + reach);
    }
    const int width = right - left + 1;
    struct Nearest { float edge = 1e9f; int node = -1; };
    std::vector<Nearest> map((size_t)width * (bottom - top + 1));
    for (int i = 0; i < (int)nodes.size(); ++i) {
        const float half = half_width(i, (int)nodes.size());
        const int around = std::min(reach, (int)std::ceil(half + kValley));
        for (int dz = -around; dz <= around; ++dz)
            for (int dx = -around; dx <= around; ++dx) {
                const float edge = std::hypot((float)dx, (float)dz) - half;
                Nearest& n = map[(size_t)(nodes[(size_t)i].z + dz - top) * width + (nodes[(size_t)i].x + dx - left)];
                if (edge < kValley && edge < n.edge) n = {edge, i};
            }
    }
    for (size_t i = 0; i < map.size(); ++i)
        if (map[i].node >= 0) s_river.push_back({(int16_t)(left + (int)(i % width)), (int16_t)(top + (int)(i / width)), (int16_t)map[i].node, map[i].edge});
    std::stable_sort(s_river.begin(), s_river.end(), [](const RiverCell& a, const RiverCell& b) { return a.node < b.node; });
}

// Refazer o mesmo trecho nao muda nada: ao carregar no meio, recomeca do inicio.
void carve(const RiverCell& cell) {
    World& world = *g_world;
    if (!world.in_bounds(cell.x, cell.z) || inside(cell.x, cell.z) || built_on(cell.x, cell.z)) return;
    const int water = g_progress.river[(size_t)cell.node].level, height = world.height_at(cell.x, cell.z);
    const Block ground = world.get_ground(cell.x, cell.z);
    if (ground == Block::Lava) return;
    int target = height;
    if (cell.edge < 0.0f) {
        target = water;
        if (ground != Block::Water) world.set_ground(cell.x, cell.z, Block::Water);
    } else if (ground != Block::Water) {
        const bool lake_side = zone_at(cell.x, cell.z) == kOnShore;        // ali o lago nao pode vazar para o vale
        target = std::min(height, std::max(bank_top(water, cell.edge), lake_side ? s_lake.level : 0));
        if (!lake_side && cell.edge < kLevee) target = std::max(target, bank_top(water, std::min(cell.edge, kBeach)));
    }
    if (target != height) world.set_height(cell.x, cell.z, (int16_t)target);
    if (cell.edge < 1.0f && get_block_height(world.get(cell.x, cell.z)) > 0.0f) world.set(cell.x, cell.z, Block::Air);
}

void run_river() {
    lake();
    if (!s_river_known) plan_river();
    const int front = river_front();
    const size_t before = s_river_done;
    for (; s_river_done < s_river.size() && s_river[s_river_done].node <= front; ++s_river_done) carve(s_river[s_river_done]);
    if (s_river_done != before) g_surface_dirty = true;
}

void thaw_sounds(float before, float now) {
    const SitePos probe = site(Site::FrozenLake);
    const float close = std::clamp(1.0f - std::hypot(probe.x - g_player.pos.x, probe.z - g_player.pos.y) / 160.0f, 0.0f, 1.0f);
    if (close <= 0.0f) return;
    constexpr float kEvery = 3.7f;
    if (now < kMeltGrace + kMeltSpread && std::floor(before / kEvery) != std::floor(now / kEvery)) {
        sound_from(Site::FrozenLake, WorldSound::IceCrack, 0.8f * close);
        camera_shake_add(0.22f * close);
    }
    if (before <= 0.0f || (before < kRiverFrom && now >= kRiverFrom)) {
        sound_from(Site::FrozenLake, WorldSound::Explosion);
        camera_shake_add(0.7f * close);
    }
}

}  // namespace

float place_hash(int a, int b) {
    uint32_t h = (uint32_t)a * 374761393u + (uint32_t)b * 668265263u + 1274126177u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xffffu) / 65536.0f;
}

void forget_lake() {
    s_lake = {};
    s_search.reset();
    s_river.clear();
    s_river_done = 0;
    s_river_known = false;
}

bool on_lake(float x, float z) { return lake().known && inside(world_to_tile(x), world_to_tile(z)); }
bool lake_solid(float x, float z) { return on_lake(x, z) && g_world->get_ground(world_to_tile(x), world_to_tile(z)) == Block::Ice; }
float lake_height() { return (float)lake().level * kHeightScale; }
const std::vector<Crack>& lake_cracks() { return lake().cracks; }
const std::vector<Floe>& lake_floes() { return lake().floes; }

std::vector<RiverNode> trace_river(SitePos probe) {
    RiverFinder* search = &search_from(probe);
    search->advance(kWholeSearch);
    if (!search->still_free()) {
        s_search.reset();
        search = &search_from(probe);
        search->advance(kWholeSearch);
    }
    std::vector<RiverNode> river = search->river();
    s_search.reset();
    return river;
}

int river_front() {
    if (!has(kLakeThawed) || g_progress.river.empty()) return -1;
    const float t = std::clamp((g_progress.thaw - kRiverFrom) / kRiverSeconds, 0.0f, 1.0f);
    return g_progress.thaw < kRiverFrom ? -1 : (int)(t * (float)(g_progress.river.size() - 1));
}

void probe_hit(int damage) { g_run.object_life -= (float)scaled_damage(damage) / kProbeLife; }

void start_thaw() {
    if (has(kLakeThawed)) return;
    g_progress.river = trace_river(site(Site::FrozenLake));
    g_progress.flags |= kLakeThawed;
    g_progress.thaw = 0.0f;
    s_river_known = false;
}

void update_thaw(float dt) {
    if (!has(kLakeThawed)) return search_ahead(dt);
    if (g_progress.thaw >= kFloeSeconds) return;
    const float before = g_progress.thaw, now = before + dt;
    g_progress.thaw = now;
    if (before >= kThawSeconds) return;
    // Lote por lote; o primeiro depois de carregar refaz o que ja' tinha acontecido.
    if (std::floor(before / kBatch) != std::floor(now / kBatch) || s_lake.done == 0) {
        melt_until(now);
        run_river();
    }
    thaw_sounds(before, now);
}

}  // namespace campaign
