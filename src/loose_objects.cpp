#include "loose_objects.h"

#include "campaign/campaign.h"
#include "interiors.h"
#include "physics/simulation.h"
#include "player_physics.h"
#include "session_state.h"
#include "terrain_surface.h"
#include "vehicle/rover.h"
#include "world.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <set>
#include <tuple>

extern int g_base_x, g_base_y;

namespace loose {
namespace {

constexpr int kCell = 16;                       // m
constexpr float kAppear = 44.0f, kVanish = 62.0f;
constexpr int kSlots = 3;                       // lugares por celula
constexpr int kRockForms = 5;

using Place = std::tuple<int, int, int>;
struct State {
    std::vector<Object> objects;
    std::set<Place> used;                       // ja' nasceu aqui, e a celula ainda esta' por perto
    uint32_t generation = 0;
    int scan_x = 1 << 20, scan_z = 1 << 20;
    bool scanning = false;                      // ainda falta criar gente nesta volta
};
State s_state;
SESSION_STATE(s_state);

// Os corpos anotados podem ser de outro mundo, e o numero deles ja' pertence a outro corpo.
void forget_other_world() {
    if (s_state.generation == physics::generation()) return;
    s_state = State{};
    s_state.generation = physics::generation();
}

// Sorteio preso ao lugar: nao depende da ordem em que as celulas aparecem.
uint32_t hash(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    uint32_t h = 2166136261u;
    for (const uint32_t v : {a, b, c, d}) {
        h = (h ^ v)*16777619u;
        h ^= h >> 15;
        h *= 2246822519u;
        h ^= h >> 13;
    }
    return h;
}
float unit(uint32_t h, int part) { return (float)((h >> (8*part)) & 0xFFu)/255.0f; }

bool free_ground(const World& world, float x, float z) {
    const int tx = world_to_tile(x), tz = world_to_tile(z);
    if (tx < 3 || tz < 3 || tx >= world.w - 3 || tz >= world.h - 3) return false;
    if (get_block_height(object_block_at(world, tx, tz)) + (float)world.stack_height_at(tx, tz) > 0.0f) return false;
    if (world.get_ground(tx, tz) == Block::Lava) return false;
    float level = 0.0f;
    return !terrain_water_level(world, x, z, level) && terrain_surface_normal(world, x, z).y > 0.93f;
}

float near_site(campaign::Site site, float x, float z) {
    const campaign::SitePos at = campaign::site(site);
    return at.valid() ? std::hypot((float)at.x - x, (float)at.z - z) : 1e9f;
}

// Verdadeiro = criou um corpo.
bool populate(const World& world, const std::vector<campaign::Obstacle>& solids, int cx, int cz, int slot) {
    const Place place{cx, cz, slot};
    if (s_state.used.count(place)) return false;
    s_state.used.insert(place);
    const uint32_t h = hash(world.seed, (uint32_t)cx, (uint32_t)cz, (uint32_t)slot), g = hash(h, 77u, 3u, 9u);
    const float x = ((float)cx + unit(h, 0))*(float)kCell, z = ((float)cz + unit(h, 1))*(float)kCell;
    const float base = std::hypot(x - (float)g_base_x, z - (float)g_base_y);
    const float wreck = near_site(campaign::Site::Aurora, x, z), lander = near_site(campaign::Site::Lander, x, z);
    Kind kind = Kind::Rock;
    float chance = 0.34f, size = 0.11f + 0.13f*unit(g, 0)*unit(g, 1);
    if (wreck < 30.0f || lander < 18.0f) {
        kind = Kind::Debris;
        chance = 0.75f;
        size = 0.22f + 0.24f*unit(g, 0);
    } else if (base < 46.0f) {
        kind = Kind::Crate;
        chance = 0.30f;
        size = 0.26f + 0.10f*unit(g, 0);
    }
    // Fora da porta da base e do lugar exato das missoes, para nada barrar o caminho a pe'.
    constexpr float kDoorway = 5.0f;
    if (unit(h, 2) > chance || wreck < 6.0f || lander < 5.0f) return false;
    if (std::fabs(x - (float)g_base_x) < kDoorway && z > (float)g_base_y && base < 46.0f) return false;
    if (rover::state().placed && std::hypot(rover::state().pose.position.x - x, rover::state().pose.position.z - z) < 3.0f) return false;
    if (interior_at(x, z) >= 0 || !free_ground(world, x, z)) return false;
    const float reach = 1.2f*size;              // o destroco e' mais comprido que `size`
    for (const campaign::Obstacle& o : solids)
        if (std::hypot(o.x - x, o.z - z) < o.radius + reach) return false;
    const physics::Body body = spawn(kind, {x, terrain_surface_y(world, x, z), z}, size, 2.0f*kPi*unit(h, 3));
    if (body == physics::kNone) return false;
    Object& made = s_state.objects.back();
    made.look = g;
    made.cell_x = cx;
    made.cell_z = cz;
    made.slot = slot;
    return true;
}

}  // namespace

const std::vector<Vec3>& rock_points(uint32_t look) {
    static const std::array<std::vector<Vec3>, kRockForms> forms = [] {
        std::array<std::vector<Vec3>, kRockForms> out;
        for (int f = 0; f < kRockForms; ++f) {
            constexpr int kPoints = 16;
            for (int i = 0; i < kPoints; ++i) {
                // Espiral na esfera, amassada por sorteio fixo.
                const float y = 1.0f - 2.0f*((float)i + 0.5f)/(float)kPoints, r = std::sqrt(1.0f - y*y), a = 2.39996f*(float)i;
                const float dent = 0.72f + 0.28f*unit(hash((uint32_t)f, (uint32_t)i, 11u, 5u), 1);
                out[(size_t)f].push_back({dent*r*std::cos(a), dent*y, dent*r*std::sin(a)});
            }
        }
        return out;
    }();
    return forms[look % kRockForms];
}

physics::Body spawn(Kind kind, const Vec3& at, float size, float turn) {
    if (!g_world) return physics::kNone;
    physics::prepare(*g_world);
    forget_other_world();
    if ((int)s_state.objects.size() >= kMost) return physics::kNone;
    Object made;
    made.kind = kind;
    made.look = hash((uint32_t)std::lround(at.x*8.0f), (uint32_t)std::lround(at.z*8.0f), (uint32_t)kind, 1u);
    physics::BodyDef def;
    def.layer = physics::Layer::Small;
    if (kind == Kind::Rock) {
        made.half = {size, 0.72f*size, 0.88f*size};
        def.shape.kind = physics::Shape::Hull;
        for (const Vec3& p : rock_points(made.look)) def.shape.points.push_back({p.x*made.half.x, p.y*made.half.y, p.z*made.half.z});
        def.mass = std::max(1.0f, 4.2f*1500.0f*made.half.x*made.half.y*made.half.z*0.55f);
        def.float_factor = 0.3f;
        def.angular_damping = 0.5f;
    } else {
        made.half = kind == Kind::Crate ? Vec3{size, 0.8f*size, 0.8f*size} : Vec3{1.15f*size, 0.22f*size, 0.75f*size};
        def.shape.half = made.half;
        def.mass = 8.0f*made.half.x*made.half.y*made.half.z*(kind == Kind::Crate ? 190.0f : 700.0f);
        def.float_factor = kind == Kind::Crate ? 1.4f : 0.3f;
    }
    // Assentado na encosta e ja' dormindo: so' custa quando alguem encosta.
    const Vec3 up = terrain_surface_normal(*g_world, at.x, at.z), axis = vec3_cross({0.0f, 1.0f, 0.0f}, up);
    const float lean = std::acos(std::clamp(up.y, -1.0f, 1.0f));
    const physics::Quat flat = physics::turn({0.0f, 1.0f, 0.0f}, turn);
    def.pose.rotation = lean > 1e-3f ? physics::multiply(physics::turn(axis, lean), flat) : flat;
    def.pose.position = vec3_add(at, vec3_scale(up, (kind == Kind::Rock ? 0.80f : 1.0f)*made.half.y + 0.005f));
    def.asleep = true;
    made.body = physics::create(def);
    if (made.body == physics::kNone) return made.body;
    s_state.objects.push_back(made);
    return made.body;
}

void reset() { s_state = State{}; }

void clear_around(float x, float z, float radius) {
    forget_other_world();
    for (size_t i = s_state.objects.size(); i-- > 0;) {
        const Vec3 at = physics::pose(s_state.objects[i].body).position;
        if (std::hypot(at.x - x, at.z - z) >= radius) continue;
        physics::destroy(s_state.objects[i].body);
        s_state.objects.erase(s_state.objects.begin() + (std::ptrdiff_t)i);
    }
}
int count() { return (int)s_state.objects.size(); }
const std::vector<Object>& objects() { return s_state.objects; }

void update(World& world, float) {
    forget_other_world();
    const Vec2 middle = g_player.pos;
    std::vector<Object>& all = s_state.objects;
    for (size_t i = all.size(); i-- > 0;) {
        const Vec3 at = physics::pose(all[i].body).position;
        if (physics::alive(all[i].body) && std::hypot(at.x - middle.x, at.z - middle.y) < kVanish) continue;
        physics::destroy(all[i].body);
        all.erase(all.begin() + (std::ptrdiff_t)i);
    }
    const int cx = (int)std::floor(middle.x/(float)kCell), cz = (int)std::floor(middle.y/(float)kCell);
    const int reach = (int)(kAppear/(float)kCell);
    if (cx != s_state.scan_x || cz != s_state.scan_z) {
        s_state.scan_x = cx;
        s_state.scan_z = cz;
        s_state.scanning = true;
        // Celula que ficou para tras pode encher de novo quando o jogador voltar.
        for (auto it = s_state.used.begin(); it != s_state.used.end();) {
            const bool far = std::abs(std::get<0>(*it) - cx) > reach + 2 || std::abs(std::get<1>(*it) - cz) > reach + 2;
            it = far ? s_state.used.erase(it) : std::next(it);
        }
    }
    if (!s_state.scanning) return;
    int left = kMostBirths;
    const std::vector<campaign::Obstacle> solids = campaign::obstacles();
    for (int z = cz - reach; z <= cz + reach; ++z)
        for (int x = cx - reach; x <= cx + reach; ++x)
            for (int slot = 0; slot < kSlots; ++slot)
                if (populate(world, solids, x, z, slot) && --left == 0) return;     // o resto, nos proximos quadros
    s_state.scanning = false;
}

bool shoot(const Vec3& from, const Vec3& way, float& reach, float push) {
    forget_other_world();
    if (s_state.objects.empty()) return false;
    physics::RayHit hit;
    if (!physics::raycast(from, vec3_add(from, vec3_scale(way, reach)), hit)) return false;
    const auto found = std::find_if(s_state.objects.begin(), s_state.objects.end(), [&](const Object& o) { return o.body == hit.body; });
    if (found == s_state.objects.end()) return false;
    reach *= hit.fraction;
    constexpr float kFastest = 7.0f;            // m/s: pedrisco nao vira bala
    physics::wake(hit.body);
    physics::impulse(hit.body, vec3_scale(way, std::min(push, kFastest*physics::mass(hit.body))), hit.point);
    return true;
}

}  // namespace loose
