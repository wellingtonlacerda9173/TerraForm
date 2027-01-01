#include "campaign/helena.h"

#include "anim/biped.h"
#include "camera.h"
#include "campaign/campaign_state.h"
#include "game_clock.h"
#include "game_state.h"
#include "gfx/model.h"
#include "player_gear.h"
#include "player_physics.h"
#include "player_visual.h"
#include "raymath.h"
#include "session_state.h"
#include "terrain_surface.h"
#include "vehicle/rover.h"
#include "world.h"

#include <algorithm>
#include <cmath>
#include <deque>

extern int g_base_x, g_base_y;

namespace campaign {
namespace {

constexpr float kCrumb = 0.6f;              // metros entre as marcas do rastro
constexpr float kBehind = 2.6f;             // a que distancia ela para
constexpr float kLost = 45.0f;              // mais longe que isto, reaparece perto do jogador
constexpr float kBoard = 14.0f;
constexpr float kTopSpeed = 9.5f;
constexpr float kDetailDistance = 9.0f;

gfx::Model s_model;                         // recurso da placa: nao e' estado de sessao

struct Crumb { Vec3 at; bool airborne; };

struct Friend {
    bool placed = false, aboard = false, airborne = false;
    Vec3 at{};
    float yaw = 0.0f;                       // graus, como Player::rotation
    std::deque<Crumb> trail;
    // Na base: vai de um ponto a outro e para para olhar.
    Vec2 goal{};
    float idle = 0.0f;
    int walks = 0;
    // Corpo.
    anim::Biped body;
    double drawn = -1.0;
};
Friend s_her;
SESSION_STATE(s_her);

float ground_height(float x, float z) {
    return g_world && g_world->in_bounds(world_to_tile(x), world_to_tile(z)) ? terrain_support_y(*g_world, x, z) : 0.0f;
}

using Obstacles = std::vector<Obstacle>;

bool free_spot(const Obstacles& solids, float x, float z) {
    if (!walkable(*g_world, world_to_tile(x), world_to_tile(z))) return false;
    for (const Obstacle& o : solids)
        if (std::hypot(o.x - x, o.z - z) < o.radius + 0.5f) return false;
    return true;
}

bool free_line(const Obstacles& solids, Vec2 from, Vec2 to) {
    const float length = std::hypot(to.x - from.x, to.y - from.y);
    const int parts = std::max(1, (int)(length / 0.5f));
    float last = ground_height(from.x, from.y);
    for (int i = 1; i <= parts; ++i) {
        const float t = (float)i / (float)parts, x = Lerp(from.x, to.x, t), z = Lerp(from.y, to.y, t), y = ground_height(x, z);
        if (!free_spot(solids, x, z) || std::fabs(y - last) > 0.7f) return false;
        last = y;
    }
    return true;
}

void stand_at(float x, float z, float yaw) {
    s_her.at = {x, ground_height(x, z), z};
    s_her.yaw = yaw;
    s_her.placed = true;
    s_her.airborne = false;
    s_her.trail.clear();
}

// Ao lado do jogador, primeiro atras dele: fora do enquadramento da camera quase sempre.
void stand_near_player(float away) {
    const float back = g_player.rotation * (kPi / 180.0f) + kPi;
    const Obstacles solids = obstacles();
    for (const float turn : {0.0f, 0.6f, -0.6f, 1.2f, -1.2f, 1.9f, -1.9f, kPi}) {
        const float x = g_player.pos.x + std::sin(back + turn) * away, z = g_player.pos.y + std::cos(back + turn) * away;
        if (free_spot(solids, x, z)) return stand_at(x, z, g_player.rotation);
    }
    stand_at(g_player.pos.x, g_player.pos.y, g_player.rotation);
}

void turn_to(float x, float z, float dt) {
    const float want = std::atan2(x - s_her.at.x, z - s_her.at.z) * (180.0f / kPi);
    const float turn = std::remainder(want - s_her.yaw, 360.0f);
    s_her.yaw = std::remainder(s_her.yaw + turn * (1.0f - std::exp(-7.0f * dt)), 360.0f);
}

void walk_to(Vec3 to, float speed, float dt) {
    const float dx = to.x - s_her.at.x, dz = to.z - s_her.at.z, d = std::hypot(dx, dz), step = std::min(d, speed * dt);
    if (d > 0.02f) {
        turn_to(to.x, to.z, dt);
        s_her.at.x += dx / d * step;
        s_her.at.z += dz / d * step;
    }
    const float floor = ground_height(s_her.at.x, s_her.at.z);
    // No ar ela sobe e desce junto com a marca; no chao, pisa nele.
    const float want = s_her.airborne ? std::max(to.y, floor) : floor;
    s_her.at.y = s_her.airborne ? Lerp(s_her.at.y, want, 1.0f - std::exp(-6.0f * dt)) : want;
}

void drop_crumb() {
    const Vec3 player{g_player.pos.x, g_player.pos_y, g_player.pos.y};
    const Vec3 last = s_her.trail.empty() ? s_her.at : s_her.trail.back().at;
    if (std::hypot(player.x - last.x, player.z - last.z) < kCrumb && std::fabs(player.y - last.y) < 1.2f) return;
    s_her.trail.push_back({player, player.y > ground_height(player.x, player.z) + 0.6f});
}

void follow(float dt) {
    const float away = std::hypot(g_player.pos.x - s_her.at.x, g_player.pos.y - s_her.at.z);
    if (rover::driving() && (away < kBoard || away > kLost)) {
        s_her.aboard = true;
        s_her.trail.clear();
        return;
    }
    if (away > kLost) return stand_near_player(9.0f);
    if (away < kBehind && std::fabs(g_player.pos_y - s_her.at.y) < 1.5f) {
        s_her.trail.clear();
        s_her.airborne = false;
        s_her.at.y = ground_height(s_her.at.x, s_her.at.z);
        turn_to(g_player.pos.x, g_player.pos.y, dt);
        return;
    }
    drop_crumb();
    // Quem ficou parado longe dela deixa uma marca so': ai' vale a distancia ate' ele.
    const float left = std::max((float)s_her.trail.size() * kCrumb, away);
    float reach = std::clamp(3.0f + 1.5f * (left - kBehind), 0.0f, kTopSpeed) * dt;
    while (!s_her.trail.empty() && reach > 0.0f) {
        const Crumb next = s_her.trail.front();
        const float d = std::hypot(next.at.x - s_her.at.x, next.at.z - s_her.at.z);
        s_her.airborne = next.airborne;
        walk_to(next.at, reach / dt, dt);
        if (d > reach) break;
        reach -= std::max(d, 0.02f);
        s_her.trail.pop_front();
    }
}

// Entre a eclusa e as caixas, do lado de fora.
Vec2 home() { return {(float)g_base_x - 1.0f, (float)g_base_y + 42.0f}; }

float hash01(int n) {
    const float h = std::sin((float)n * 12.9898f) * 43758.5453f;
    return h - std::floor(h);
}

void live_at_base(float dt) {
    const Vec2 center = home(), here{s_her.at.x, s_her.at.z};
    const Obstacles solids = obstacles();
    if (std::hypot(here.x - center.x, here.y - center.y) > 12.0f) {
        // Ainda chegando: anda com o jogador ate' ver o caminho livre.
        if (free_line(solids, here, center)) {
            s_her.trail.clear();
            s_her.airborne = false;
            return walk_to({center.x, 0.0f, center.y}, 3.4f, dt);
        }
        const float player_home = std::hypot(g_player.pos.x - center.x, g_player.pos.y - center.y);
        if (player_home < 30.0f) return follow(dt);
        return stand_at(center.x, center.y, 180.0f);
    }
    const float to_player = std::hypot(g_player.pos.x - here.x, g_player.pos.y - here.y);
    if (to_player < 5.0f && !rover::driving()) return turn_to(g_player.pos.x, g_player.pos.y, dt);
    if (s_her.idle > 0.0f) {
        s_her.idle -= dt;
        if (s_her.idle > 0.0f) return;
        ++s_her.walks;
        s_her.goal = here;
        for (int i = 0; i < 6; ++i) {
            const int n = s_her.walks * 7 + i;
            const float a = 2.0f * kPi * hash01(n), d = 2.0f + 7.0f * hash01(n + 100);
            const Vec2 to{center.x + std::cos(a) * d, center.y + std::sin(a) * d * 0.6f};
            if (!free_line(solids, here, to)) continue;
            s_her.goal = to;
            break;
        }
    }
    if (std::hypot(s_her.goal.x - here.x, s_her.goal.y - here.y) < 0.15f || !free_spot(solids, s_her.goal.x, s_her.goal.y)) {
        s_her.idle = 5.0f + 9.0f * hash01(s_her.walks + 31);
        return;
    }
    walk_to({s_her.goal.x, 0.0f, s_her.goal.y}, 1.5f, dt);
}

bool fighting() {
    const Step* step = current_step();
    return step && step->kind == StepKind::Kill;
}

void update_body(float dt, bool first) {
    anim::BipedInput in;
    in.position = {s_her.at.x, s_her.at.y, s_her.at.z};
    in.yaw = s_her.yaw;
    in.grounded = !s_her.airborne;
    in.flying = s_her.airborne;
    in.ground = ground_height;
    if (first) s_her.body.reset();
    s_her.body.update(dt, in);
}

}  // namespace

bool helena_visible() { return has(kHelenaMet) && s_her.placed; }
bool helena_aboard() { return has(kHelenaMet) && s_her.aboard; }
Vec3 helena_position() { return s_her.at; }

void helena_update(float dt) {
    if (!has(kHelenaMet) || !g_world) {
        s_her.placed = s_her.aboard = false;
        return;
    }
    if (s_her.aboard) {
        s_her.at = {g_player.pos.x, g_player.pos_y, g_player.pos.y};
        if (rover::driving()) return;
        s_her.aboard = false;               // desce do outro lado
        const float side = rover::heading() * (kPi / 180.0f);
        const float x = rover::state().pose.position.x - std::cos(side) * 2.3f, z = rover::state().pose.position.z + std::sin(side) * 2.3f;
        if (free_spot(obstacles(), x, z)) stand_at(x, z, rover::heading());
        else stand_near_player(2.4f);
        return;
    }
    if (!s_her.placed) {
        const SitePos post = site(Site::Vesper);
        const bool at_post = !has(kHelenaHome) && std::hypot(post.x - g_player.pos.x, post.z - g_player.pos.y) < kLost;
        if (at_post) {                      // acabou de sair pela porta
            const float yaw = std::atan2((float)(g_base_x - post.x), (float)(g_base_y - post.z));
            stand_at((float)post.x, (float)post.z, yaw * (180.0f / kPi));
        } else if (has(kHelenaHome)) {
            stand_at(home().x, home().y, 0.0f);
        } else {
            stand_near_player(3.0f);
        }
    }
    if (has(kHelenaHome)) return live_at_base(dt);
    if (fighting()) return turn_to(g_player.pos.x, g_player.pos.y, dt);       // encostada na porta ate' acabar
    follow(dt);
}

void helena_load() {
    if (s_model.load("characters/helena") && !anim::Biped{}.setup(s_model.skeleton())) s_model.unload();
}
void helena_unload() { s_model.unload(); }

void helena_draw(gfx::Pass pass) {
    if (!helena_visible() || s_her.aboard || !s_model.ready()) return;
    const Vector3 at{s_her.at.x, s_her.at.y, s_her.at.z}, eye{g_camera.position.x, g_camera.position.y, g_camera.position.z};
    const float away = Vector3Distance(at, eye);
    if (away > 220.0f) return;
    // Uma vez por quadro, no primeiro passe que chegar.
    const double now = game_time();
    if (now != s_her.drawn) {
        const bool first = s_her.drawn < 0.0 || now < s_her.drawn;
        if (first) s_her.body.setup(s_model.skeleton());
        const float dt = first || g_state != GameState::Playing ? 0.0f : std::min((float)(now - s_her.drawn), 0.1f);
        s_her.drawn = now;
        update_body(dt, first);
    }
    if (!gfx::visible({at.x, at.y + 0.9f, at.z}, 1.6f)) return;
    if (pass == gfx::Pass::Transparent) {
        const auto lamp = [](const char* name) { return s_her.body.socket(name); };
        if (s_her.airborne)
            for (const char* nozzle : {"socket_nozzle_l", "socket_nozzle_r"}) draw_flame(lamp(nozzle), (float)animation_cycle(9.0), false);
        gfx::begin_glow();
        draw_headlamp_glow(lamp("socket_headlamp_l"), 0.8f);
        draw_headlamp_glow(lamp("socket_headlamp_r"), 0.8f);
        gfx::end_glow();
        return;
    }
    gfx::ModelLook look;
    look.dust = has(kHelenaHome) ? 0.12f : 0.35f;
    s_model.draw(pass, s_her.body.origin(), s_her.body.bones(), look, away < kDetailDistance && pass == gfx::Pass::Opaque ? 0 : 1);
}

void helena_draw_seated(gfx::Pass pass, const anim::Joint& seat) {
    gfx::ModelLook look;
    look.dust = 0.30f;
    draw_seated_astronaut(pass, s_model, look, seat, false);
}

}  // namespace campaign
