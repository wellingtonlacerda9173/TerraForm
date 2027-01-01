#include "aim_assist.h"

#include "aim_camera.h"
#include "creatures.h"
#include "creatures/rig.h"
#include "game_state.h"
#include "session_state.h"

#include <algorithm>
#include <cmath>
#include <optional>

extern GameSettings g_settings;

namespace {

constexpr float kDegrees = 180.0f/kPi;

struct Level { float friction, slow_within, pull_within, follow; };     // graus, a partir do corpo
constexpr Level kLevels[] = {{1.0f, 0.0f, 0.0f, 0.0f}, {0.60f, 3.0f, 6.0f, 0.0f}, {0.40f, 5.0f, 12.0f, 0.30f}};
const Level& level() { return kLevels[std::clamp(g_settings.pad_aim_assist, 0, 2)]; }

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

// Giro e inclinação de uma direção, na convenção da câmera.
struct Heading { float yaw, pitch; };
Heading heading_of(const Vec3& way) {
    return {std::atan2(-way.x, -way.z)*kDegrees, std::asin(std::clamp(-way.y/vec3_length(way), -1.0f, 1.0f))*kDegrees};
}

struct Target { uint32_t id; Vec3 at; };

// A criatura à vista mais perto do centro da tela, a no máximo `within` graus dele.
std::optional<Target> nearest(const Vec3& eye, const Vec3& view, float within) {
    constexpr float kNear = 1.5f, kFar = 40.0f;
    std::optional<Target> found;
    for (const Creature& c : g_creatures) {
        if (c.hp <= 0) continue;
        const Mark mark = mark_of(c);
        const Vec3 to = vec3_sub(mark.at, eye);
        const float away = vec3_length(to);
        if (away < kNear || away > kFar) continue;
        const float angle = std::acos(std::clamp(vec3_dot(to, view)/(away*vec3_length(view)), -1.0f, 1.0f));
        const float off = (angle - std::atan2(mark.radius, away))*kDegrees;
        if (off >= within || !in_sight(eye, mark.at)) continue;
        within = off;
        found = Target{c.id, mark.at};
    }
    return found;
}

std::optional<Target> s_followed;           // quem estava na mira no quadro anterior, e onde
SESSION_STATE(s_followed);

}  // namespace

AimAssist aim_assist(const Vec3& eye, const Vec3& view, bool aiming) {
    const Level& now = level();
    const std::optional<Target> before = s_followed;
    s_followed.reset();
    AimAssist help;
    if (g_settings.pad_aim_assist <= 0) return help;
    s_followed = nearest(eye, view, now.slow_within);
    if (!s_followed) return help;
    help.friction = now.friction;
    if (!aiming || now.follow <= 0.0f || !before || before->id != s_followed->id) return help;
    const Heading was = heading_of(vec3_sub(before->at, eye)), is = heading_of(vec3_sub(s_followed->at, eye));
    help.yaw = now.follow*std::remainder(is.yaw - was.yaw, 360.0f);
    help.pitch = now.follow*(is.pitch - was.pitch);
    return help;
}

bool aim_assist_pull(const Vec3& eye, const Vec3& view, Vec3& at) {
    // A distancia e' ate' o corpo: com a mira sobre ele ela fica negativa, e o alcance zero nao bastaria.
    if (g_settings.pad_aim_assist <= 0) return false;
    const std::optional<Target> target = nearest(eye, view, level().pull_within);
    if (target) at = target->at;
    return target.has_value();
}
