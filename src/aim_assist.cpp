#include "aim_assist.h"

#include "aim_camera.h"
#include "creatures.h"
#include "creatures/rig.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr float kDegrees = 180.0f/kPi;

struct Mark { Vec3 at; float radius; };

Mark mark_of(const Creature& c) {
    const creatures::Rig* rig = c.body.rig();
    if (!c.body.ready() || !rig->hit) return {{c.x, c.y + 0.5f*enemy_archetype(c.type).scale, c.z}, 0.4f*enemy_archetype(c.type).scale};
    // Com o núcleo do Guardião aberto, é nele que se atira.
    const bool core = c.type == EnemyType::Guardian && rig->core && boss_state().core_open;
    const Vector3 at = c.body.at(core ? rig->core : rig->hit).position;
    return {{at.x, at.y, at.z}, core ? rig->core_radius : rig->hit_radius};
}

bool in_sight(const Vec3& from, const Vec3& to) {
    const Vec3 way = vec3_sub(to, from);
    const float length = vec3_length(way);
    for (float t = 0.8f; t < length - 0.6f; t += 0.5f)
        if (aim_blocked(vec3_add(from, vec3_scale(way, t/length)), 0.0f)) return false;
    return true;
}

}  // namespace

AimAssist aim_assist(const Vec3& eye, float yaw, float pitch, bool steering, float dt) {
    constexpr float kReach = 42.0f, kMargin = 2.4f, kFall = 2.4f;   // m; graus além do corpo; quantas vezes isso até sumir
    float best = 0.0f, turn = 0.0f, tilt = 0.0f;
    for (const Creature& c : g_creatures) {
        if (c.hp <= 0) continue;
        const Mark mark = mark_of(c);
        const Vec3 to = vec3_sub(mark.at, eye);
        const float away = vec3_length(to);
        if (away < 1.5f || away > kReach) continue;
        const float side = std::remainder(std::atan2(-to.x, -to.z)*kDegrees - yaw, 360.0f);
        const float drop = std::asin(std::clamp(-to.y/away, -1.0f, 1.0f))*kDegrees - pitch;
        const float size = std::atan2(mark.radius, away)*kDegrees + kMargin;
        const float near_by = 1.0f - std::hypot(side*std::cos(pitch/kDegrees), drop)/(size*kFall);
        if (near_by <= best || !in_sight(eye, mark.at)) continue;
        best = near_by;
        turn = side;
        tilt = drop;
    }
    AimAssist help;
    if (best <= 0.0f) return help;
    help.friction = 1.0f - 0.42f*std::min(1.0f, 1.6f*best);
    if (!steering) return help;
    constexpr float kPull = 1.5f, kFastest = 16.0f;                 // por segundo; graus por segundo
    const float share = kPull*best*dt, most = kFastest*dt;
    help.yaw = std::clamp(turn*share, -most, most);
    help.pitch = std::clamp(tilt*share, -most, most);
    return help;
}
