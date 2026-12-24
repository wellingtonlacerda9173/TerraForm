#include "aim_camera.h"

#include "anim/spring.h"
#include "camera.h"
#include "config_types.h"
#include "creatures.h"
#include "game_state.h"
#include "input.h"
#include "inventory_crafting.h"     // g_selected
#include "player_physics.h"
#include "raylib_platform.h"
#include "session_state.h"
#include "terrain_surface.h"
#include "ui_hud.h"                 // g_hud_pointer_over_button
#include "world.h"

extern bool g_show_build_menu;
extern MiniMapRuntime g_minimap;

namespace {

constexpr float kSide = 0.52f, kLift = 0.16f, kBack = 1.55f;    // do pescoço à câmera, em metros
constexpr float kPivotHeight = 1.48f;
constexpr float kFocusHeight = 1.10f;                           // o alvo da câmera comum (camera.cpp)
constexpr float kAimSensitivity = 0.55f;

struct AimCamera {
    bool active = false;
    float blend = 0.0f;                     // 0 câmera comum, 1 sobre o ombro
    float turn_yaw = 0.0f, turn_pitch = 0.0f;   // giro que falta para a transição terminar
    float pitch_before = 0.0f;
    float last_cooldown = 0.0f;
};
AimCamera s_aim;
SESSION_STATE(s_aim);

Vec3 forward_of(float yaw, float pitch) {
    const float y = yaw*DEG2RAD, p = pitch*DEG2RAD;
    return {-std::sin(y)*std::cos(p), -std::sin(p), -std::cos(y)*std::cos(p)};
}

Vec3 right_of(const Vec3& forward) { return vec3_normalize(vec3_cross(forward, {0.0f, 1.0f, 0.0f})); }

Vec3 shoulder(const Vec3& pivot, const Vec3& forward) {
    return vec3_add(vec3_add(pivot, vec3_scale(right_of(forward), kSide)), {0.0f, kLift, 0.0f});
}

// Verdadeiro se o ponto está a menos de `margin` do chão, da água ou de uma construção.
bool blocked(const Vec3& p, float margin) {
    const int tx = world_to_tile(p.x), tz = world_to_tile(p.z);
    if (!g_world->in_bounds(tx, tz)) return true;
    // O teto da coluna descarta quase todo o raio sem calcular a superfície.
    const float above = get_block_height(object_block_at(*g_world, tx, tz)) + (float)g_world->stack_height_at(tx, tz);
    if (p.y > terrain_ceiling_y(*g_world, tx, tz) + above + margin) return false;
    return p.y <= terrain_rest_y(*g_world, p.x, p.z) + margin;
}

// O mais longe que dá para ir de `from` em direção a `to` sem entrar no chão nem em construção.
Vec3 clear_way(const Vec3& from, const Vec3& to) {
    if (!g_world) return to;
    constexpr int kSamples = 12;
    constexpr float kMargin = 0.18f;
    for (int i = 1; i <= kSamples; ++i) {
        const Vec3 p = vec3_add(from, vec3_scale(vec3_sub(to, from), (float)i/(float)kSamples));
        if (blocked(p, kMargin))
            return vec3_add(from, vec3_scale(vec3_sub(to, from), (float)(i - 1)/(float)kSamples));
    }
    return to;
}

float heading_to(const Vec3& point) {
    const Vec2 body = get_player_render_pos();
    return std::atan2(point.x - body.x, point.z - body.y)*RAD2DEG;
}

void begin_aim() {
    // A vista gira para o que estava sob o cursor passar para o centro da tela.
    const Vec3 target = aim_point();
    const Vec2 body = get_player_render_pos();
    const Vec3 pivot{body.x, get_player_render_y() + kPivotHeight, body.y};
    Vec3 forward = forward_of(g_camera.yaw, g_camera.pitch);
    for (int i = 0; i < 4; ++i) forward = vec3_normalize(vec3_sub(target, shoulder(pivot, forward)));
    const float pitch = std::asin(std::clamp(-forward.y, -1.0f, 1.0f))*RAD2DEG;
    s_aim.pitch_before = g_camera.pitch;
    s_aim.turn_yaw = anim::angle_delta(g_camera.yaw, std::atan2(-forward.x, -forward.z)*RAD2DEG);
    s_aim.turn_pitch = std::clamp(pitch, g_camera.min_pitch, 60.0f) - g_camera.pitch;
    s_aim.active = true;
    input_capture_mouse(true);
}

void end_aim() {
    if (!s_aim.active) return;
    s_aim.active = false;
    s_aim.turn_yaw = 0.0f;
    s_aim.turn_pitch = s_aim.pitch_before - g_camera.pitch;
    input_capture_mouse(false);
}

}  // namespace

bool aim_camera_active() { return s_aim.active; }

Vec3 aim_point() {
    constexpr float kRange = 40.0f, kStep = 0.25f, kCreatureRadius = 0.8f;
    const Vec2 cursor = mouse_position();
    const Vec3 eye = g_camera.position;
    const Vec3 ray = get_mouse_ray_direction((int)cursor.x, (int)cursor.y, GetScreenWidth(), GetScreenHeight());
    float reach = kRange;
    for (const Creature& c : g_creatures) {
        const Vec3 to = vec3_sub({c.x, c.y + 0.45f, c.z}, eye);
        const float along = vec3_dot(to, ray);
        if (along > 0.5f && along < reach && vec3_length(vec3_sub(to, vec3_scale(ray, along))) < kCreatureRadius) reach = along;
    }
    for (float t = kStep; g_world && t < reach; t += kStep) {
        const Vec3 p = vec3_add(eye, vec3_scale(ray, t));
        if (blocked(p, 0.0f)) reach = t;
    }
    return vec3_add(eye, vec3_scale(ray, reach));
}

void aim_camera_update(float dt) {
    const bool armed = g_state == GameState::Playing && g_player.hp > 0 && g_selected == Block::LaserPistol;
    const bool busy = g_show_build_menu || g_minimap.world_map_open;
    const bool wanted = armed && !busy && mouse_button_down(MOUSE_BUTTON_RIGHT) &&
                        (s_aim.active || !g_hud_pointer_over_button);
    if (wanted && !s_aim.active) begin_aim();
    if (!wanted) end_aim();
    s_aim.blend = anim::approach_value(s_aim.blend, s_aim.active ? 1.0f : 0.0f, 0.065f, dt);

    const float turn = anim::ease_rate(0.05f, dt);
    g_camera.yaw += s_aim.turn_yaw*turn;
    g_camera.pitch += s_aim.turn_pitch*turn;
    s_aim.turn_yaw -= s_aim.turn_yaw*turn;
    s_aim.turn_pitch -= s_aim.turn_pitch*turn;
    if (s_aim.active) {
        const Vec2 moved = mouse_delta();
        const float scale = g_camera.sensitivity*kAimSensitivity;
        g_camera.yaw -= moved.x*scale;
        g_camera.pitch = std::clamp(g_camera.pitch + moved.y*scale, g_camera.min_pitch, 60.0f);
    }
    g_camera.yaw -= 360.0f*std::floor(g_camera.yaw/360.0f);

    // Parado, o corpo fica virado para onde se mirou ou atirou, também depois de baixar a arma.
    const float cooldown = laser_cooldown_fraction();
    const bool fired = armed && cooldown > s_aim.last_cooldown + 0.05f;
    s_aim.last_cooldown = cooldown;
    if ((s_aim.active || fired) && !g_player.is_moving) {
        const float heading = heading_to(aim_point());
        g_player.target_rotation = heading < 0.0f ? heading + 360.0f : heading;
    }
}

void aim_camera_apply() {
    if (g_state != GameState::Playing) end_aim();
    if (s_aim.blend < 0.001f) return;
    const float t = s_aim.blend*s_aim.blend*(3.0f - 2.0f*s_aim.blend);
    const Vec2 body = get_player_render_pos();
    // A altura do alvo já vem suavizada nos degraus.
    const Vec3 pivot{body.x, g_camera.target.y + kPivotHeight - kFocusHeight, body.y};
    const Vec3 forward = forward_of(g_camera.yaw, g_camera.pitch);
    const Vec3 side = clear_way(pivot, shoulder(pivot, forward));
    const Vec3 eye = clear_way(side, vec3_sub(side, vec3_scale(forward, kBack)));

    const Vec3 before = vec3_normalize(vec3_sub(g_camera.target, g_camera.position));
    g_camera.position = vec3_add(vec3_scale(g_camera.position, 1.0f - t), vec3_scale(eye, t));
    const Vec3 look = vec3_normalize(vec3_add(vec3_scale(before, 1.0f - t), vec3_scale(forward, t)));
    g_camera.target = vec3_add(g_camera.position, vec3_scale(look, kBack));
}
