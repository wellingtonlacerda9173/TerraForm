#include "physics/simulation.h"

#include "player_physics.h"
#include "session_state.h"
#include "terrain_surface.h"
#include "world.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace physics {
namespace {

constexpr int kBlockTiles = 8;                          // m por bloco de relevo: pequeno, para o quadro que o monta nao engasgar
constexpr int kBlockVerts = 2*kBlockTiles + 1;          // meia-grade
constexpr size_t kMostBlocks = 288;
constexpr float kPlayerRadius = 0.31f, kPlayerHeight = 1.80f;

using Key = std::pair<int, int>;
struct GroundBlock {
    std::vector<float> heights;
    std::vector<Box> boxes;
    Body ground = kNone, solids = kNone;
    uint64_t used = 0;                                  // ultimo passo em que alguem precisou dele
    bool dirty = false;                                 // esta' na fila para refazer
};

// So' vale para o mundo de `world`; prepare() descarta quando ele muda.
struct State {
    unsigned long long world = 0;
    std::map<Key, GroundBlock> blocks;
    std::vector<Key> dirty;                             // por ordem de chegada
    bool rushed = false;                                // o ultimo refeito furou a fila
    Body borders = kNone, pillars = kNone;
    uint64_t now = 0;
    bool player_present = true;
    Stats stats;
};
State s_state;

int block_of(float v) { return (int)std::floor(v/(float)kBlockTiles); }

bool same(const std::vector<Box>& a, const std::vector<Box>& b) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const Box& p, const Box& q) {
        return p.center.x == q.center.x && p.center.y == q.center.y && p.center.z == q.center.z &&
               p.half.x == q.half.x && p.half.y == q.half.y && p.half.z == q.half.z;
    });
}

// Uma caixa por retangulo de colunas com o mesmo topo: menos emendas para a roda tropecar.
std::vector<Box> column_boxes(const World& world, const Key& key, const std::vector<float>& heights) {
    constexpr int n = kBlockTiles;
    float top[n][n], base[n][n];
    bool taken[n][n] = {};
    for (int j = 0; j < n; ++j) {
        for (int i = 0; i < n; ++i) {
            const int tx = key.first*n + i, tz = key.second*n + j;
            const float above = world.in_bounds(tx, tz) ? get_block_height(object_block_at(world, tx, tz)) + (float)world.stack_height_at(tx, tz) : 0.0f;
            base[j][i] = heights[(size_t)(2*j*kBlockVerts + 2*i)];
            top[j][i] = above > 0.0f ? base[j][i] + above : -1e9f;
        }
    }
    std::vector<Box> out;
    for (int j = 0; j < n; ++j) {
        for (int i = 0; i < n; ++i) {
            if (taken[j][i] || top[j][i] < -1e8f) continue;
            const float height = top[j][i];
            int wide = 1, deep = 1;
            const auto fits = [&](int c, int r) { return !taken[r][c] && std::fabs(top[r][c] - height) < 1e-3f; };
            while (i + wide < n && fits(i + wide, j)) ++wide;
            for (bool grows = true; grows && j + deep < n;) {
                for (int c = i; c < i + wide; ++c) grows = grows && fits(c, j + deep);
                if (grows) ++deep;
            }
            float low = base[j][i];
            for (int r = j; r < j + deep; ++r) {
                for (int c = i; c < i + wide; ++c) {
                    taken[r][c] = true;
                    low = std::min(low, base[r][c]);
                }
            }
            low -= 1.0f;            // enterrada: a encosta em volta desce abaixo do centro da coluna
            const float x0 = (float)(key.first*n + i) - 0.5f, z0 = (float)(key.second*n + j) - 0.5f;
            out.push_back({{x0 + 0.5f*(float)wide, 0.5f*(low + height), z0 + 0.5f*(float)deep},
                           {0.5f*(float)wide, 0.5f*(height - low), 0.5f*(float)deep}});
        }
    }
    return out;
}

const std::vector<uint32_t>& block_triangles() {
    static const std::vector<uint32_t> triangles = [] {
        std::vector<uint32_t> out;
        for (int j = 0; j + 1 < kBlockVerts; ++j) {
            for (int i = 0; i + 1 < kBlockVerts; ++i) {
                const uint32_t a = (uint32_t)(j*kBlockVerts + i), b = a + 1, c = a + (uint32_t)kBlockVerts, d = c + 1;
                // As diagonais de terrain_surface.h. O bloco comeca em hx e hz pares.
                if ((i + j) % 2 == 0) out.insert(out.end(), {a, c, d, a, d, b});
                else out.insert(out.end(), {a, c, b, b, c, d});
            }
        }
        return out;
    }();
    return triangles;
}

void leave_queue(const Key& key, GroundBlock& block) {
    if (!block.dirty) return;
    block.dirty = false;
    s_state.dirty.erase(std::find(s_state.dirty.begin(), s_state.dirty.end(), key));
}

void build(const World& world, const Key& key, GroundBlock& block) {
    ++s_state.stats.blocks_built;
    leave_queue(key, block);
    std::vector<float> heights((size_t)(kBlockVerts*kBlockVerts));
    terrain_grid_fill(world, key.first*2*kBlockTiles, key.second*2*kBlockTiles, kBlockVerts, kBlockVerts, heights.data());
    std::vector<Box> boxes = column_boxes(world, key, heights);
    const Vec3 origin{(float)(key.first*kBlockTiles), 0.0f, (float)(key.second*kBlockTiles)};

    // O que mudou, para acordar so' quem estava apoiado ali.
    Vec3 low{1e9f, -2000.0f, 1e9f}, high{-1e9f, 2000.0f, -1e9f};
    const bool first = block.heights.empty();
    if (heights != block.heights) {
        std::vector<Vec3> vertices(heights.size());
        for (int j = 0; j < kBlockVerts; ++j) {
            for (int i = 0; i < kBlockVerts; ++i) {
                const size_t v = (size_t)(j*kBlockVerts + i);
                vertices[v] = {0.5f*(float)i, heights[v], 0.5f*(float)j};
                if (first || heights[v] == block.heights[v]) continue;
                low.x = std::min(low.x, origin.x + vertices[v].x - 1.0f);
                low.z = std::min(low.z, origin.z + vertices[v].z - 1.0f);
                high.x = std::max(high.x, origin.x + vertices[v].x + 1.0f);
                high.z = std::max(high.z, origin.z + vertices[v].z + 1.0f);
            }
        }
        destroy(block.ground);
        block.ground = create_mesh(origin, vertices, block_triangles());
        block.heights = std::move(heights);
    }
    if (!same(boxes, block.boxes)) {
        for (const std::vector<Box>* list : {&boxes, &block.boxes}) {
            for (const Box& box : *list) {
                low.x = std::min(low.x, box.center.x - box.half.x - 0.5f);
                low.z = std::min(low.z, box.center.z - box.half.z - 0.5f);
                high.x = std::max(high.x, box.center.x + box.half.x + 0.5f);
                high.z = std::max(high.z, box.center.z + box.half.z + 0.5f);
            }
        }
        destroy(block.solids);
        block.solids = create_boxes(boxes);
        block.boxes = std::move(boxes);
    }
    if (!first && low.x < high.x) wake_area(low, high);
}

bool in_world(const World& world, const Key& key) {
    return key.first >= 0 && key.second >= 0 && key.first*kBlockTiles < world.w && key.second*kBlockTiles < world.h;
}

// Bloco que falta e' montado ja'. O que so' mudou espera a vez, com a casca velha segurando quem esta' em cima;
// com `fresh`, tambem e' refeito ja'.
void require_blocks(const World& world, const Vec3& center, float reach, bool fresh) {
    for (int z = block_of(center.z - reach); z <= block_of(center.z + reach); ++z) {
        for (int x = block_of(center.x - reach); x <= block_of(center.x + reach); ++x) {
            const Key key{x, z};
            if (!in_world(world, key)) continue;
            GroundBlock& block = s_state.blocks[key];
            block.used = s_state.now;
            if (block.heights.empty() || (fresh && block.dirty)) build(world, key, block);
        }
    }
}

// O primeiro bloco que falta no caminho de quem se mexe.
bool build_ahead(const World& world) {
    constexpr float kLead = 1.6f, kStride = 4.0f, kMargin = 7.0f;       // s, m, m
    float soonest = 1e9f;
    Key next;
    const auto look = [&](const Vec3& from, float vx, float vz) {
        const float speed = std::hypot(vx, vz), far = speed*kLead;
        for (float run = 0.0f; run <= far; run += kStride) {
            const float when = speed > 0.1f ? run/speed : 0.0f, x = from.x + vx*when, z = from.z + vz*when;
            if (when >= soonest) return;
            for (int bz = block_of(z - kMargin); bz <= block_of(z + kMargin); ++bz) {
                for (int bx = block_of(x - kMargin); bx <= block_of(x + kMargin); ++bx) {
                    if (when >= soonest || !in_world(world, {bx, bz}) || s_state.blocks.count({bx, bz})) continue;
                    soonest = when;
                    next = {bx, bz};
                }
            }
        }
    };
    for (const Body body : active()) {
        const Vec3 v = velocity(body);
        look(pose(body).position, v.x, v.z);
    }
    if (s_state.player_present && g_player.hp > 0) look({g_player.pos.x, g_player.pos_y, g_player.pos.y}, g_player.vel.x, g_player.vel.y);
    if (soonest > 1e8f) return false;
    GroundBlock& block = s_state.blocks[next];
    block.used = s_state.now;
    build(world, next, block);
    return true;
}

// Um bloco por quadro. Os que tem alguem em cima passam na frente, mas so' um sim, um nao: a fila sempre anda.
void rebuild_one(const World& world) {
    if (s_state.dirty.empty()) return;
    auto chosen = s_state.dirty.begin();
    if (!s_state.rushed) {
        const auto pressed = std::find_if(s_state.dirty.begin(), s_state.dirty.end(), [](const Key& key) { return s_state.blocks[key].used == s_state.now; });
        if (pressed != s_state.dirty.end()) chosen = pressed;
    }
    s_state.rushed = chosen != s_state.dirty.begin();
    const Key key = *chosen;
    build(world, key, s_state.blocks[key]);
}

void evict_far_blocks() {
    std::map<Key, GroundBlock>& blocks = s_state.blocks;
    while (blocks.size() > kMostBlocks) {
        const auto oldest = std::min_element(blocks.begin(), blocks.end(), [](const auto& a, const auto& b) { return a.second.used < b.second.used; });
        if (oldest->second.used == s_state.now) return;
        destroy(oldest->second.ground);
        destroy(oldest->second.solids);
        leave_queue(oldest->first, oldest->second);
        blocks.erase(oldest);
    }
}

void make_borders(const World& world) {
    constexpr float kHigh = 1000.0f, kThick = 5.0f;
    const float x1 = (float)world.w - 1.5f, z1 = (float)world.h - 1.5f, mx = 0.5f*(float)world.w, mz = 0.5f*(float)world.h;
    s_state.borders = create_boxes({{{0.5f - kThick, 0.0f, mz}, {kThick, kHigh, mz + 10.0f}},
                                    {{x1 + kThick, 0.0f, mz}, {kThick, kHigh, mz + 10.0f}},
                                    {{mx, 0.0f, 0.5f - kThick}, {mx + 10.0f, kHigh, kThick}},
                                    {{mx, 0.0f, z1 + kThick}, {mx + 10.0f, kHigh, kThick}}});
}

// A malha do relevo e' uma casca: quem passar por ela numa pancada volta para cima dela.
void keep_above_ground(const World& world, Body body) {
    Pose at = pose(body);
    if (!std::isfinite(at.position.x + at.position.y + at.position.z)) {
        destroy(body);
        return;
    }
    const float ground = terrain_surface_y(world, at.position.x, at.position.z);
    constexpr float kBuried = 0.02f;
    if (at.position.y > ground - kBuried) return;
    at.position.y = ground + 0.05f;
    const Vec3 v = velocity(body);
    place(body, at);
    set_velocity(body, {0.5f*v.x, std::max(0.0f, v.y), 0.5f*v.z}, vec3_scale(spin(body), 0.5f));
}

// Corpo grande encostado no jogador: quem sai do caminho e' o jogador, se houver lugar.
void push_player_out(const World& world) {
    for (const Layer layer : {Layer::Vehicle, Layer::Solid}) {
        // Com os pes um pouco acima: pisar na beirada nao empurra.
        constexpr float kLift = 0.25f;
        for (const Overlap& hit : overlaps({g_player.pos.x, g_player.pos_y + kLift, g_player.pos.y}, kPlayerRadius, kPlayerHeight - kLift, layer)) {
            constexpr float kHeavy = 60.0f;             // kg: abaixo disso o proprio objeto cede
            if (layer == Layer::Solid && mass(hit.body) < kHeavy) continue;
            Vec2 out{hit.out.x, hit.out.z};
            const float depth = vec3_length(hit.out);
            if (vec2_length(out) < 0.2f*depth) {        // por cima ou por baixo: sai de lado, para longe do centro
                const Vec3 center = pose(hit.body).position;
                out = vec2_sub(g_player.pos, {center.x, center.z});
            }
            constexpr float kMost = 0.12f;              // m por passo: empurra, nao teleporta
            const Vec2 to = vec2_add(g_player.pos, vec2_scale(vec2_normalize(out), std::min(depth, kMost)));
            constexpr float kStepUp = 0.6f;
            if (to.x < 0.5f || to.y < 0.5f || to.x > (float)world.w - 1.5f || to.y > (float)world.h - 1.5f) continue;
            if (terrain_support_y(world, to.x, to.y) > g_player.pos_y + kStepUp) continue;
            g_player.pos = to;
        }
    }
}

}  // namespace

void forget_world() {
    reset();
    s_state = State{};
}

void prepare(const World& world) {
    if (s_state.world == world.identity.number) return;
    reset();
    const bool present = s_state.player_present;
    s_state = State{};
    s_state.world = world.identity.number;
    s_state.player_present = present;
    make_borders(world);
}

void ground_changed(int tile_x, int tile_z) {
    if (s_state.blocks.empty()) return;                 // mundo sendo criado: milhoes de chamadas
    const int x0 = block_of((float)(tile_x - kTerrainSurfaceReach)), x1 = block_of((float)(tile_x + kTerrainSurfaceReach));
    const int z0 = block_of((float)(tile_z - kTerrainSurfaceReach)), z1 = block_of((float)(tile_z + kTerrainSurfaceReach));
    for (int z = z0; z <= z1; ++z) {
        for (int x = x0; x <= x1; ++x) {
            const auto found = s_state.blocks.find({x, z});
            if (found == s_state.blocks.end() || found->second.dirty) continue;
            found->second.dirty = true;
            s_state.dirty.push_back(found->first);
        }
    }
}

void require_ground(const World& world, const Vec3& center, float reach) {
    prepare(world);
    require_blocks(world, center, reach, true);
}

void set_pillars(const std::vector<Pillar>& pillars) {
    destroy(s_state.pillars);
    std::vector<Shape> hulls;
    for (const Pillar& pillar : pillars) {
        Shape hull;
        hull.kind = Shape::Hull;
        constexpr int kSides = 10;
        for (int i = 0; i < kSides; ++i) {
            const float angle = 2.0f*kPi*(float)i/(float)kSides;
            for (const float y : {-1.0f, pillar.height})
                hull.points.push_back({pillar.foot.x + pillar.radius*std::cos(angle), pillar.foot.y + y, pillar.foot.z + pillar.radius*std::sin(angle)});
        }
        hulls.push_back(std::move(hull));
    }
    s_state.pillars = create_boxes({}, hulls);
}

void set_player_present(bool present) { s_state.player_present = present; }

void update(World& world, float frame_dt, const std::function<void(World&)>& before_step) {
    prepare(world);
    s_state.stats.blocks_built = 0;
    const int steps = advance(frame_dt);
    for (int i = 0; i < steps; ++i) {
        ++s_state.now;
        if (before_step) before_step(world);
        const std::vector<Body> moving = active();
        for (const Body body : moving) {
            const Vec3 at = pose(body).position;
            constexpr float kReach = 4.0f;
            require_blocks(world, at, kReach, false);
            if (float level; terrain_water_level(world, at.x, at.z, level) && at.y - 2.0f < level) buoyancy(body, level, 0.0f, 0.6f);
        }
        const bool present = s_state.player_present && g_player.hp > 0;
        if (present) require_blocks(world, {g_player.pos.x, g_player.pos_y, g_player.pos.y}, 2.0f, false);
        move_player(present, {g_player.pos.x, g_player.pos_y, g_player.pos.y}, kPlayerRadius, kPlayerHeight);
        tick();
        for (const Body body : active()) keep_above_ground(world, body);
        if (present) push_player_out(world);
    }
    // Montar um bloco custa milissegundos: no maximo um por quadro, fora o que faltou debaixo de alguem acima.
    if (s_state.stats.blocks_built == 0 && !build_ahead(world)) rebuild_one(world);
    if (steps > 0) evict_far_blocks();
    s_state.stats.ground_blocks = (int)s_state.blocks.size();
    s_state.stats.blocks_waiting = (int)s_state.dirty.size();
    s_state.stats.bodies_awake = (int)active().size();
}

Stats stats() { return s_state.stats; }

}  // namespace physics
