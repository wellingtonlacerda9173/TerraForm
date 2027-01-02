#include "vehicle/rover_internal.h"

#include "camera.h"
#include "session_state.h"
#include "terrain_surface.h"
#include "world.h"

#include <algorithm>
#include <cmath>

namespace rover {
namespace {

constexpr float kClearance = 0.55f;         // do olho ao chao
constexpr float kNearest = 6.0f, kFarthest = 16.0f;
constexpr float kReturnDelay = 1.4f;        // s sem mexer no mouse ate' a camera voltar para tras do rover

struct Chase {
    bool on = false;
    Vec3 target;
    float yaw = 0.0f, pitch = 0.0f;         // os que esta camera deixou em g_camera
    float idle = 0.0f;
    float distance = 9.0f;
};
Chase s_chase;
SESSION_STATE(s_chase);

float floor_at(float x, float z) {
    float y = terrain_support_y(*g_world, x, z);
    if (float level; terrain_water_level(*g_world, x, z, level)) y = std::max(y, level);
    return y;
}

float ease(float rate, float dt) { return 1.0f - std::exp(-rate*dt); }

Vec3 behind(float yaw_degrees, float pitch_degrees) {
    const float yaw = yaw_degrees*kPi/180.0f, pitch = pitch_degrees*kPi/180.0f;
    return {std::sin(yaw)*std::cos(pitch), std::sin(pitch), std::cos(yaw)*std::cos(pitch)};
}

}  // namespace

bool camera_apply(float dt) {
    if (!driving() || !g_world) {
        s_chase.on = false;
        return false;
    }
    const physics::Pose at = render_pose();
    const Vec3 aim = vec3_add(at.position, {0.0f, 1.75f, 0.0f});
    const bool first = !s_chase.on;
    if (first) {
        s_chase = {};
        s_chase.on = true;
        s_chase.target = aim;
        s_chase.distance = std::clamp(g_camera.distance, kNearest, kFarthest);
        g_camera.yaw = heading() + 180.0f;
        g_camera.pitch = 17.0f;
    } else if (g_camera.yaw != s_chase.yaw || g_camera.pitch != s_chase.pitch) {
        s_chase.idle = 0.0f;
    } else {
        s_chase.idle += dt;
    }
    // Na altura, a camera filtra o sacolejo da suspensao; no plano, segue de perto.
    s_chase.target.x = aim.x;
    s_chase.target.z = aim.z;
    s_chase.target.y = aim.y - std::clamp((aim.y - s_chase.target.y)*(1.0f - ease(7.0f, dt)), -1.5f, 1.5f);

    if (s_chase.idle > kReturnDelay && std::fabs(speed()) > 1.2f) {
        const float want = heading() + (speed() > -0.5f ? 180.0f : 0.0f);
        // So' o giro acompanha as curvas: a inclinacao e' a que o jogador deixou.
        g_camera.yaw += std::remainder(want - g_camera.yaw, 360.0f)*ease(1.8f, dt);
    }
    g_camera.pitch = std::clamp(g_camera.pitch, g_camera.min_pitch, g_camera.max_pitch);
    // Olhando para o ceu, o olho para rente ao chao atras do rover e so' a vista continua subindo.
    constexpr float kLowest = 4.0f;
    const float elevation = g_camera.pitch > 0.0f ? g_camera.pitch : -kLowest*(1.0f - std::exp(g_camera.pitch/kLowest));
    const float want = std::clamp(g_camera.distance, kNearest, kFarthest);
    const Vec3 way = behind(g_camera.yaw, elevation);

    // Do rover para fora: o primeiro ponto que o relevo ou uma parede cobre encurta a distancia. Uma lombada
    // baixa so' levanta o olho.
    float reach = want;
    constexpr float kLift = 1.6f;
    for (float t = 2.6f; t <= want; t += 0.4f) {
        const Vec3 p = vec3_add(s_chase.target, vec3_scale(way, t));
        if (p.y + kLift*t/want > floor_at(p.x, p.z) + kClearance) continue;
        reach = std::max(2.6f, t - 0.4f);
        break;
    }
    s_chase.distance = reach < s_chase.distance ? reach : s_chase.distance + (reach - s_chase.distance)*ease(2.5f, dt);

    Vec3 eye = vec3_add(s_chase.target, vec3_scale(way, s_chase.distance));
    // Em volta do olho, para o plano proximo nao cortar a encosta.
    float low = floor_at(eye.x, eye.z);
    for (const Vec2 around : {Vec2{0.4f, 0.0f}, Vec2{-0.4f, 0.0f}, Vec2{0.0f, 0.4f}, Vec2{0.0f, -0.4f}})
        low = std::max(low, floor_at(eye.x + around.x, eye.z + around.y));
    eye.y = std::max(eye.y, low + kClearance);

    g_camera.position = eye;
    g_camera.target = vec3_sub(eye, vec3_scale(behind(g_camera.yaw, g_camera.pitch), s_chase.distance));
    g_camera.effective_distance = s_chase.distance;
    s_chase.yaw = g_camera.yaw;
    s_chase.pitch = g_camera.pitch;
    return true;
}

}  // namespace rover
