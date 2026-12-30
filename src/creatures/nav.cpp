#include "creatures/internal.h"

#include "config_types.h"
#include "interiors.h"
#include "modules_building.h"
#include "player_physics.h"
#include "session_state.h"
#include "terrain_surface.h"
#include "world.h"

#include <array>
#include <cstring>
#include <queue>

extern int g_base_x, g_base_y;
extern BaseConfig g_base_cfg;

// Por onde cada bicho passa e como chega la'. A regra dura mora em advance(): nenhum movimento, por passo,
// salto, investida ou empurrao, termina dentro de parede, lava, agua funda ou da base.
namespace creatures {
namespace {

float object_height(int tx, int tz) {
    return get_block_height(object_block_at(*g_world, tx, tz)) + (float)g_world->stack_height_at(tx, tz);
}

// Base e anexos em volta dela. A forma dos anexos custa caro por coluna, entao cada coluna e' respondida
// uma vez so' enquanto a base estiver no mesmo lugar.
struct BaseZone {
    static constexpr int kHalf = 60;
    int base_x = INT32_MIN, base_z = 0;
    float safe = 0.0f;
    std::array<int8_t, (2*kHalf + 1)*(2*kHalf + 1)> known;

    bool contains(int tx, int tz) {
        if (base_x != g_base_x || base_z != g_base_y || safe != g_base_cfg.safe_radius) {
            base_x = g_base_x;
            base_z = g_base_y;
            safe = g_base_cfg.safe_radius;
            known.fill(-1);
        }
        const int dx = tx - base_x, dz = tz - base_z;
        if (std::abs(dx) > kHalf || std::abs(dz) > kHalf) return false;
        int8_t& answer = known[(size_t)((dz + kHalf)*(2*kHalf + 1) + dx + kHalf)];
        if (answer < 0) {
            const float x = (float)dx, z = (float)dz, edge = safe + 1.0f;
            answer = x*x + z*z < edge*edge || base_annex_contains(x, z) ? 1 : 0;
        }
        return answer != 0;
    }
} s_base;

int s_route_budget = 0;
SESSION_STATE(s_route_budget);

// A pata apoiada pergunta pelos mesmos pontos a cada quadro, e filtrar o relevo custa caro. A resposta vale
// por poucos quadros: se o chao mudar debaixo dela, a pata percebe logo.
struct Foothold { float x, z, y; int until; };
std::array<Foothold, 1024> s_footholds{};
int s_foothold_time = 0;
SESSION_STATE(s_footholds);
SESSION_STATE(s_foothold_time);

// Quantos pontos do contorno do corpo caem onde nao se passa.
int blocked_edges(EnemyType type, float x, float z) {
    const Habits& habits = habits_of(type);
    const int cx = world_to_tile(x), cz = world_to_tile(z);
    const float floor = (float)g_world->height_at(cx, cz)*kHeightScale;
    int blocked = 0;
    const int rings = habits.radius > 1.2f ? 2 : 1;
    for (int ring = 1; ring <= rings; ++ring)
        for (int i = 0; i < 8; ++i) {
            const float a = (float)i*PI/4.0f, r = habits.radius*(float)ring/(float)rings;
            const int tx = world_to_tile(x + r*std::cos(a)), tz = world_to_tile(z + r*std::sin(a));
            if (tx == cx && tz == cz) continue;
            const bool wall = g_world->in_bounds(tx, tz) && (float)g_world->height_at(tx, tz)*kHeightScale - floor > habits.climb*(1.0f + r);
            if (wall || !tile_open(type, tx, tz)) ++blocked;
        }
    return blocked;
}

bool may_move(EnemyType type, float x0, float z0, float x1, float z1) {
    const int from_x = world_to_tile(x0), from_z = world_to_tile(z0), to_x = world_to_tile(x1), to_z = world_to_tile(z1);
    if ((from_x != to_x || from_z != to_z) && !can_step(type, from_x, from_z, to_x, to_z)) return false;
    const int after = blocked_edges(type, x1, z1);
    // Quem ja' estava encostado (obra nova, cratera) pode sair, nao entrar mais.
    return after == 0 || after <= blocked_edges(type, x0, z0);
}

// Caminho em volta de obstaculos, numa janela de colunas em torno da criatura. Se o destino nao for
// alcancavel, vai ate' o ponto mais perto dele.
void find_route(Creature& c, float x, float z) {
    constexpr int kSize = 56, kHalf = kSize/2, kMaxVisits = 1500;
    static std::array<float, kSize*kSize> cost;
    static std::array<int16_t, kSize*kSize> parent;
    static std::array<int8_t, kSize*kSize> open;
    cost.fill(1.0e9f);
    open.fill(-1);
    const int left = world_to_tile(c.x) - kHalf, top = world_to_tile(c.z) - kHalf;
    const int margin = (int)std::ceil(habits_of(c.type).radius - 0.5f);
    auto passable = [&](int cell) {
        if (open[(size_t)cell] < 0) {
            const int tx = left + cell%kSize, tz = top + cell/kSize;
            bool ok = tile_open(c.type, tx, tz);
            for (int d = 1; ok && d <= margin; ++d)
                ok = tile_open(c.type, tx + d, tz) && tile_open(c.type, tx - d, tz) && tile_open(c.type, tx, tz + d) && tile_open(c.type, tx, tz - d);
            open[(size_t)cell] = ok ? 1 : 0;
        }
        return open[(size_t)cell] != 0;
    };
    const int goal_x = std::clamp(world_to_tile(x) - left, 0, kSize - 1), goal_z = std::clamp(world_to_tile(z) - top, 0, kSize - 1);
    auto remaining = [&](int cell) { return std::hypot((float)(cell%kSize - goal_x), (float)(cell/kSize - goal_z)); };

    using Entry = std::pair<float, int>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> queue;
    const int start = kHalf*kSize + kHalf;
    cost[(size_t)start] = 0.0f;
    parent[(size_t)start] = -1;
    queue.push({remaining(start), start});
    int best = start, visits = 0;
    float nearest = remaining(start);
    while (!queue.empty() && visits < kMaxVisits) {
        const auto [estimate, cell] = queue.top();
        queue.pop();
        if (estimate > cost[(size_t)cell] + remaining(cell) + 0.001f) continue;
        ++visits;
        if (remaining(cell) < nearest) {
            nearest = remaining(cell);
            best = cell;
        }
        if (nearest < 1.0f) break;
        const int cx = cell%kSize, cz = cell/kSize;
        for (int i = 0; i < 8; ++i) {
            static const int kStepX[] = {1, -1, 0, 0, 1, 1, -1, -1}, kStepZ[] = {0, 0, 1, -1, 1, -1, 1, -1};
            const int nx = cx + kStepX[i], nz = cz + kStepZ[i];
            if (nx < 0 || nz < 0 || nx >= kSize || nz >= kSize) continue;
            const int next = nz*kSize + nx;
            const float total = cost[(size_t)cell] + (i < 4 ? 1.0f : 1.4142f);
            if (total >= cost[(size_t)next] || !passable(next)) continue;
            // Na diagonal nao se corta a quina.
            if (i >= 4 && (!passable(cz*kSize + nx) || !passable(nz*kSize + cx))) continue;
            if (!can_step(c.type, left + cx, top + cz, left + nx, top + nz)) continue;
            cost[(size_t)next] = total;
            parent[(size_t)next] = (int16_t)cell;
            queue.push({total + remaining(next), next});
        }
    }
    int length = 0;
    for (int cell = best; cell != start; cell = parent[(size_t)cell]) ++length;
    Mind& mind = c.mind;
    mind.route_at = 0;
    mind.route_count = std::min((length + 1)/2, Mind::kSteps);
    // De duas em duas colunas, do comeco para o fim.
    int cell = best;
    for (int i = length; i >= 1; --i, cell = parent[(size_t)cell]) {
        const int slot = (i + 1)/2 - 1;
        if ((i%2 == 0 || i == length) && slot < Mind::kSteps) {
            mind.route_x[slot] = (int16_t)(left + cell%kSize);
            mind.route_z[slot] = (int16_t)(top + cell/kSize);
        }
    }
}

}  // namespace

float ground_height(float x, float z) { return g_world ? terrain_support_y(*g_world, x, z) : 0.0f; }

float foothold_height(float x, float z) {
    uint32_t a, b;
    std::memcpy(&a, &x, sizeof a);
    std::memcpy(&b, &z, sizeof b);
    const uint32_t mixed = (a*2654435761u) ^ (b*2246822519u);
    Foothold& known = s_footholds[(mixed ^ mixed >> 15) & 1023u];
    if (known.x != x || known.z != z || known.until <= s_foothold_time) known = {x, z, ground_height(x, z), s_foothold_time + 8};
    return known.y;
}

bool in_base_zone(float x, float z) {
    if (s_base.contains(world_to_tile(x), world_to_tile(z))) return true;
    int cx = 0, cz = 0;
    interior_district_center(cx, cz);
    return std::fabs(x - (float)cx) < 80.0f && std::fabs(z - (float)cz) < 80.0f && interior_at(x, z) >= 0;
}

bool tile_open(EnemyType type, int tx, int tz) {
    if (!g_world || !g_world->in_bounds(tx, tz)) return false;
    const Habits& habits = habits_of(type);
    const Block ground = g_world->get_ground(tx, tz);
    if (ground == Block::Lava) return false;
    if (ground == Block::Water) {
        const float x = tile_center(tx), z = tile_center(tz);
        float level = 0.0f;
        if (terrain_water_level(*g_world, x, z, level) && level - terrain_surface_y(*g_world, x, z) > habits.wade) return false;
    }
    const Block object = object_block_at(*g_world, tx, tz);
    if (is_base_structure(object) || is_module(object) || object_height(tx, tz) > habits.step) return false;
    return !in_base_zone(tile_center(tx), tile_center(tz));
}

bool can_step(EnemyType type, int from_x, int from_z, int to_x, int to_z) {
    if (!tile_open(type, to_x, to_z)) return false;
    const Habits& habits = habits_of(type);
    const float reach = std::max(1.0f, std::hypot((float)(to_x - from_x), (float)(to_z - from_z)));
    const float rise = (float)(g_world->height_at(to_x, to_z) - g_world->height_at(from_x, from_z))*kHeightScale;
    return rise <= habits.climb*reach && rise >= -habits.fall*reach;
}

int crowding(EnemyType type, float x, float z) {
    return tile_open(type, world_to_tile(x), world_to_tile(z)) ? blocked_edges(type, x, z) : -1;
}

bool place_free(EnemyType type, float x, float z) { return crowding(type, x, z) == 0; }

bool path_clear(EnemyType type, float x0, float z0, float x1, float z1) {
    const float dx = x1 - x0, dz = z1 - z0, length = std::hypot(dx, dz);
    if (length < 0.4f) return true;
    const float ux = dx/length, uz = dz/length, side = 0.85f*habits_of(type).radius;
    int tx = world_to_tile(x0), tz = world_to_tile(z0);
    for (float d = 0.5f; d < length + 0.49f; d += 0.5f) {
        const float t = std::min(d, length), x = x0 + ux*t, z = z0 + uz*t;
        const int nx = world_to_tile(x), nz = world_to_tile(z);
        if ((nx != tx || nz != tz) && !can_step(type, tx, tz, nx, nz)) return false;
        if (!tile_open(type, world_to_tile(x - uz*side), world_to_tile(z + ux*side))) return false;
        if (!tile_open(type, world_to_tile(x + uz*side), world_to_tile(z - ux*side))) return false;
        tx = nx;
        tz = nz;
    }
    return true;
}

bool sight_clear(Vector3 from, Vector3 to) {
    if (!g_world) return true;
    const Vector3 way = {to.x - from.x, to.y - from.y, to.z - from.z};
    const float length = std::sqrt(way.x*way.x + way.y*way.y + way.z*way.z);
    for (float d = 0.6f; d < length - 0.5f; d += 0.5f) {
        const float t = d/length, x = from.x + way.x*t, y = from.y + way.y*t, z = from.z + way.z*t;
        const int tx = world_to_tile(x), tz = world_to_tile(z);
        if (!g_world->in_bounds(tx, tz)) return false;
        if (y > terrain_ceiling_y(*g_world, tx, tz) + object_height(tx, tz)) continue;
        if (y < terrain_support_y(*g_world, x, z)) return false;
    }
    return true;
}

void nav_begin_frame() {
    s_route_budget = 1;
    ++s_foothold_time;
}

void nav_reset() {
    s_footholds.fill({});
    s_foothold_time = 0;
}

bool advance(Creature& c, float want_x, float want_z, float dt, bool own_inertia) {
    if (own_inertia) {
        const float grip = std::min(1.0f, enemy_archetype(c.type).accel*dt);
        c.vel_x += (want_x - c.vel_x)*grip;
        c.vel_z += (want_z - c.vel_z)*grip;
    } else {
        c.vel_x = want_x;
        c.vel_z = want_z;
    }
    const float distance = std::hypot(c.vel_x, c.vel_z)*dt;
    if (distance < 1.0e-5f) return true;
    const int steps = std::max(1, (int)std::ceil(distance/0.3f));
    const float part = dt/(float)steps;
    bool free = true;
    for (int i = 0; i < steps; ++i) {
        const float x = c.x + c.vel_x*part, z = c.z + c.vel_z*part;
        if (may_move(c.type, c.x, c.z, x, z)) {
            c.x = x;
            c.z = z;
            continue;
        }
        free = false;
        // Desliza ao longo da parede em vez de grudar nela.
        if (may_move(c.type, c.x, c.z, x, c.z)) { c.x = x; c.vel_z = 0.0f; }
        else if (may_move(c.type, c.x, c.z, c.x, z)) { c.z = z; c.vel_x = 0.0f; }
        else { c.vel_x = c.vel_z = 0.0f; break; }
    }
    return free;
}

void turn_to(Creature& c, float yaw, float rate, float dt) {
    c.yaw = wrap_angle(c.yaw + std::clamp(wrap_angle(yaw - c.yaw), -rate*dt, rate*dt));
}

// O pe' segue o solo exatamente: atrasar a altura inteira faria a criatura afundar na subida e flutuar na
// descida. So' o que ha' em cima do solo (pedra, bloco) e' degrau, e so' ele e' suavizado.
void settle_height(Creature& c, float dt) {
    const float soil = terrain_surface_y(*g_world, c.x, c.z);
    const float lift = terrain_support_y(*g_world, c.x, c.z) - soil;
    c.lift += (lift - c.lift)*std::min(1.0f, (lift > c.lift ? 14.0f : 8.0f)*dt);
    c.y = soil + c.lift;
}

bool steer_to(Creature& c, float x, float z, float speed, float dt) {
    Mind& mind = c.mind;
    const Habits& habits = habits_of(c.type);
    const float distance = distance_to(c, x, z);
    mind.route_wait -= dt;
    mind.line_wait -= dt;
    if (distance < 0.30f) {
        advance(c, 0.0f, 0.0f, dt);
        return false;
    }
    if (mind.pause > 0.0f) {
        mind.pause -= dt;
        advance(c, 0.0f, 0.0f, dt);
        return true;
    }
    if (mind.line_wait <= 0.0f || std::hypot(x - mind.line_x, z - mind.line_z) > 2.0f) {
        mind.line_wait = 0.30f;
        mind.line_x = x;
        mind.line_z = z;
        mind.line_open = path_clear(c.type, c.x, c.z, x, z);
        if (mind.line_open) mind.route_count = 0;
    }
    float to_x = x, to_z = z;
    if (!mind.line_open) {
        if (mind.route_wait <= 0.0f && s_route_budget > 0) {
            --s_route_budget;
            find_route(c, x, z);
            mind.route_wait = 1.6f;
        }
        while (mind.route_at < mind.route_count) {
            to_x = tile_center(mind.route_x[mind.route_at]);
            to_z = tile_center(mind.route_z[mind.route_at]);
            if (distance_to(c, to_x, to_z) > 0.55f + 0.4f*habits.radius) break;
            ++mind.route_at;
            to_x = x;
            to_z = z;
        }
    }

    float ux = to_x - c.x, uz = to_z - c.z;
    const float length = std::max(std::hypot(ux, uz), 0.01f);
    ux /= length;
    uz /= length;
    // Ninguem anda por dentro do vizinho.
    for (const Creature& other : g_creatures) {
        if (&other == &c) continue;
        const float dx = c.x - other.x, dz = c.z - other.z, near_to = habits.radius + habits_of(other.type).radius + 0.5f;
        const float d2 = dx*dx + dz*dz;
        if (d2 > near_to*near_to || d2 < 1.0e-4f) continue;
        const float d = std::sqrt(d2), push = 1.3f*(1.0f - d/near_to);
        ux += push*dx/d;
        uz += push*dz/d;
    }
    // Olha adiante; se estiver fechado, abre o angulo aos poucos, primeiro para o lado de sempre.
    const float base = std::atan2(uz, ux), ahead = std::min(habits.radius + 0.5f + 0.22f*speed, length + habits.radius);
    static const float kFan[] = {0.0f, 0.35f, -0.35f, 0.75f, -0.75f, 1.2f, -1.2f, 1.7f, -1.7f};
    float way = base;
    bool found = false;
    for (float offset : kFan) {
        way = base + offset*mind.side;
        const float cx = std::cos(way), cz = std::sin(way);
        if (may_move(c.type, c.x, c.z, c.x + 0.5f*ahead*cx, c.z + 0.5f*ahead*cz) &&
            can_step(c.type, world_to_tile(c.x + 0.5f*ahead*cx), world_to_tile(c.z + 0.5f*ahead*cz),
                     world_to_tile(c.x + ahead*cx), world_to_tile(c.z + ahead*cz))) {
            found = true;
            if (offset < 0.0f) mind.side = -mind.side;      // continua contornando pelo lado que abriu
            break;
        }
    }
    if (!found) speed *= 0.4f;
    mind.way = way;

    // Corpo comprido anda para onde olha: de lado e de costas, devagar.
    const float align = std::cos(wrap_angle(way - c.yaw));
    speed *= std::max(habits.side_step, std::clamp(0.15f + 0.95f*align, 0.0f, 1.0f));
    speed *= std::clamp(distance/std::max(0.3f*speed, 0.4f), 0.25f, 1.0f);
    const float before_x = c.x, before_z = c.z;
    advance(c, speed*std::cos(way), speed*std::sin(way), dt);
    const bool moving = std::hypot(c.x - before_x, c.z - before_z) > 0.15f*speed*dt;
    if (!moving) mind.stuck += dt;
    // Tremer contra um paredao nao e' andar: conta o que avancou perto do que queria ter andado.
    if (mind.tried <= 0.0f) {
        mind.from_x = before_x;
        mind.from_z = before_z;
        mind.tried_time = 0.0f;
    }
    mind.tried += speed*dt;
    mind.tried_time += dt;
    if (mind.tried > 0.30f) {
        const bool advanced = distance_to(c, mind.from_x, mind.from_z) > 0.35f*mind.tried;
        mind.stuck = advanced ? std::max(0.0f, mind.stuck - mind.tried_time) : mind.stuck + mind.tried_time;
        mind.tried = 0.0f;
    }
    if (!mind.line_open && mind.stuck > 1.6f) {
        mind.stuck = 0.0f;
        mind.pause = 1.2f;
    }
    return true;
}

}  // namespace creatures

using namespace creatures;

// A mesma regra de passo de find_route(), do destino para fora: cada coluna alcancada puxa as vizinhas de
// onde se pode pisar nela.
CreatureReach::CreatureReach(EnemyType type, float x, float z)
    : m_left(world_to_tile(x) - kHalf), m_top(world_to_tile(z) - kHalf), m_reached((size_t)kSize*kSize, 0) {
    const Habits& habits = habits_of(type);
    const int margin = (int)std::ceil(habits.radius - 0.5f);
    std::vector<uint8_t> free((size_t)kSize*kSize, 0), open((size_t)kSize*kSize, 0);
    for (int i = 0; i < kSize*kSize; ++i) free[(size_t)i] = tile_open(type, m_left + i%kSize, m_top + i/kSize) ? 1 : 0;
    auto is_free = [&](int cx, int cz) { return cx >= 0 && cz >= 0 && cx < kSize && cz < kSize && free[(size_t)(cz*kSize + cx)]; };
    int start = -1, nearest = INT32_MAX;
    for (int cz = 0; cz < kSize; ++cz)
        for (int cx = 0; cx < kSize; ++cx) {
            bool ok = is_free(cx, cz);
            for (int d = 1; ok && d <= margin; ++d) ok = is_free(cx + d, cz) && is_free(cx - d, cz) && is_free(cx, cz + d) && is_free(cx, cz - d);
            open[(size_t)(cz*kSize + cx)] = ok ? 1 : 0;
            const int away = (cx - kHalf)*(cx - kHalf) + (cz - kHalf)*(cz - kHalf);
            if (!ok || away >= nearest) continue;       // o jogador pode estar em cima de pedra, ou na base
            nearest = away;
            start = cz*kSize + cx;
        }
    if (start < 0) return;
    std::vector<int> frontier{start};
    m_reached[(size_t)start] = 1;
    while (!frontier.empty()) {
        const int cell = frontier.back();
        frontier.pop_back();
        ++m_count;
        const int cx = cell%kSize, cz = cell/kSize, floor = g_world->height_at(m_left + cx, m_top + cz);
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx) {
                const int nx = cx + dx, nz = cz + dz;
                if (nx < 0 || nz < 0 || nx >= kSize || nz >= kSize) continue;
                const size_t next = (size_t)(nz*kSize + nx);
                if (m_reached[next] || !open[next]) continue;
                const bool diagonal = dx != 0 && dz != 0;
                if (diagonal && (!open[(size_t)(cz*kSize + nx)] || !open[(size_t)(nz*kSize + cx)])) continue;
                const float step = diagonal ? 1.4142f : 1.0f, rise = (float)(floor - g_world->height_at(m_left + nx, m_top + nz))*kHeightScale;
                if (rise > habits.climb*step || rise < -habits.fall*step) continue;
                m_reached[next] = 1;
                frontier.push_back((int)next);
            }
    }
}

bool CreatureReach::from(float x, float z) const {
    // O jogador num pico em que ninguem sobe: nenhum lugar e' melhor que outro.
    constexpr int kTooSmall = 60;
    const int cx = world_to_tile(x) - m_left, cz = world_to_tile(z) - m_top;
    if (m_count < kTooSmall || cx < 0 || cz < 0 || cx >= kSize || cz >= kSize) return true;
    return m_reached[(size_t)(cz*kSize + cx)] != 0;
}
