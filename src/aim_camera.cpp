#include "aim_camera.h"

#include "actions.h"
#include "aim_assist.h"
#include "anim/spring.h"
#include "camera.h"
#include "config_types.h"
#include "creatures.h"
#include "game_state.h"
#include "input.h"
#include "inventory_crafting.h"     // g_selected
#include "noise.h"                  // lerp
#include "player_physics.h"
#include "raylib_platform.h"
#include "session_state.h"
#include "terrain_surface.h"
#include "ui/action_wheel.h"
#include "ui_hud.h"                 // g_hud_pointer_over_button
#include "vehicle/rover.h"
#include "world.h"

extern bool g_show_build_menu;
extern MiniMapRuntime g_minimap;
extern GameSettings g_settings;

namespace {

constexpr float kSide = 0.52f, kLift = 0.16f, kBack = 1.55f;    // do pescoço à câmera, em metros
constexpr float kPivotHeight = 1.48f;
constexpr float kFocusHeight = 1.10f;                           // o alvo da câmera comum (camera.cpp)
constexpr float kAimSensitivity = 0.55f;
constexpr float kAimMaxPitch = 60.0f;

struct AimCamera {
    bool active = false;
    float blend = 0.0f;                     // 0 câmera comum, 1 sobre o ombro
    float aside = 0.0f;                     // 0 centrada no jogador, 1 ao lado dele (controle)
    float full_tilt = 0.0f;                 // há quantos segundos o analógico está no fim do curso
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

// O mais longe que dá para ir de `from` em direção a `to` sem entrar no chão nem em construção.
Vec3 clear_way(const Vec3& from, const Vec3& to) {
    if (!g_world) return to;
    constexpr int kSamples = 12;
    constexpr float kMargin = 0.18f;
    for (int i = 1; i <= kSamples; ++i) {
        const Vec3 p = vec3_add(from, vec3_scale(vec3_sub(to, from), (float)i/(float)kSamples));
        if (aim_blocked(p, kMargin))
            return vec3_add(from, vec3_scale(vec3_sub(to, from), (float)(i - 1)/(float)kSamples));
    }
    return to;
}

float heading_to(const Vec3& point) {
    const Vec2 body = get_player_render_pos();
    return std::atan2(point.x - body.x, point.z - body.y)*RAD2DEG;
}

void begin_aim() {
    // A vista gira para o que estava sob o cursor passar para o centro da tela; no controle, para a criatura ali perto.
    Vec3 target = aim_point();
    if (uses_pad()) aim_assist_pull(g_camera.position, vec3_sub(g_camera.target, g_camera.position), target);
    const Vec2 body = get_player_render_pos();
    const Vec3 pivot{body.x, get_player_render_y() + kPivotHeight, body.y};
    Vec3 forward = forward_of(g_camera.yaw, g_camera.pitch);
    for (int i = 0; i < 4; ++i) forward = vec3_normalize(vec3_sub(target, shoulder(pivot, forward)));
    const float pitch = std::asin(std::clamp(-forward.y, -1.0f, 1.0f))*RAD2DEG;
    s_aim.pitch_before = g_camera.pitch;
    s_aim.turn_yaw = anim::angle_delta(g_camera.yaw, std::atan2(-forward.x, -forward.z)*RAD2DEG);
    s_aim.turn_pitch = std::clamp(pitch, g_camera.min_pitch, kAimMaxPitch) - g_camera.pitch;
    s_aim.active = true;
    if (!uses_pad()) input_capture_mouse(true);
}

void end_aim() {
    if (!s_aim.active) return;
    s_aim.active = false;
    s_aim.turn_yaw = 0.0f;
    s_aim.turn_pitch = s_aim.pitch_before - g_camera.pitch;
    input_capture_mouse(false);
}

// Com controle mira-se pelo centro da tela, bem onde fica o corpo do jogador: a câmera comum chega para a direita e, vista
// de cima, também para a frente, para a mira não cair no próprio pé.
void step_aside() {
    if (s_aim.aside <= 0.0f) return;
    constexpr float kAside = 0.65f, kAhead = 1.2f, kFromPitch = 35.0f, kToPitch = 75.0f;
    const float t = smoothstep01(0.0f, 1.0f, s_aim.aside);
    const Vec3 shift = vec3_add(vec3_scale(right_of(vec3_sub(g_camera.target, g_camera.position)), kAside*t),
                                vec3_scale(forward_of(g_camera.yaw, 0.0f), kAhead*t*smoothstep01(kFromPitch, kToPitch, g_camera.pitch)));
    const Vec3 target = clear_way(g_camera.target, vec3_add(g_camera.target, shift));
    const Vec3 eye = clear_way(g_camera.position, vec3_add(g_camera.position, vec3_sub(target, g_camera.target)));
    g_camera.target = vec3_add(g_camera.target, vec3_sub(eye, g_camera.position));
    g_camera.position = eye;
}

}  // namespace

bool aim_camera_active() { return s_aim.active; }

bool aim_blocked(const Vec3& p, float margin) {
    const int tx = world_to_tile(p.x), tz = world_to_tile(p.z);
    if (!g_world->in_bounds(tx, tz)) return true;
    // O teto da coluna descarta quase todo o raio sem calcular a superfície.
    const float above = get_block_height(object_block_at(*g_world, tx, tz)) + (float)g_world->stack_height_at(tx, tz);
    if (p.y > terrain_ceiling_y(*g_world, tx, tz) + above + margin) return false;
    return p.y <= terrain_rest_y(*g_world, p.x, p.z) + margin;
}

Vec3 aim_ray() {
    if (uses_pad()) return vec3_normalize(vec3_sub(g_camera.target, g_camera.position));
    const Vec2 cursor = mouse_position();
    return get_mouse_ray_direction((int)cursor.x, (int)cursor.y, GetScreenWidth(), GetScreenHeight());
}

Vec3 aim_point() {
    constexpr float kRange = 40.0f, kStep = 0.25f;
    const Vec3 eye = g_camera.position;
    const Vec3 ray = aim_ray();
    float reach = creatures_ray_distance(eye, ray, kRange);     // a mesma conta do tiro
    for (float t = kStep; g_world && t < reach; t += kStep) {
        const Vec3 p = vec3_add(eye, vec3_scale(ray, t));
        if (aim_blocked(p, 0.0f)) reach = t;
    }
    return vec3_add(eye, vec3_scale(ray, reach));
}

void pad_camera_update(float dt) {
    if (!uses_pad()) return;
    constexpr float kTurn = 150.0f, kFastTurn = 220.0f, kTilt = 100.0f;     // graus por segundo no fim do curso
    constexpr float kFull = 0.99f, kHurry = 0.25f;                          // segurar no fim do curso acelera o giro
    const Vec2 look = ui::roda_prende_a_vista() ? Vec2{} : act_look();
    s_aim.full_tilt = vec2_length(look) >= kFull && !s_aim.active ? s_aim.full_tilt + dt : 0.0f;
    AimAssist help;
    if (g_selected == Block::LaserPistol && !rover::driving())
        help = aim_assist(g_camera.position, vec3_sub(g_camera.target, g_camera.position), s_aim.active);
    const float turn = lerp(kTurn, kFastTurn, clamp01(s_aim.full_tilt/kHurry - 1.0f));
    const float rate = g_settings.pad_sensitivity*help.friction*(s_aim.active ? kAimSensitivity*g_settings.pad_aim_sensitivity : 1.0f)*dt;
    const float up = g_settings.pad_invert_y ? -look.y : look.y;
    g_camera.yaw += help.yaw - look.x*turn*rate;
    g_camera.pitch = std::clamp(g_camera.pitch + help.pitch - up*kTilt*rate, g_camera.min_pitch,
                                s_aim.active ? kAimMaxPitch : g_camera.max_pitch);
}

void aim_camera_update(float dt) {
    const bool armed = g_state == GameState::Playing && g_player.hp > 0 && g_selected == Block::LaserPistol && !rover::driving();
    const bool busy = g_show_build_menu || g_minimap.world_map_open;
    const bool wanted = armed && !busy && act_down(Act::Aim) && (s_aim.active || !g_hud_pointer_over_button);
    if (wanted && !s_aim.active) begin_aim();
    if (!wanted) end_aim();
    s_aim.blend = anim::approach_value(s_aim.blend, s_aim.active ? 1.0f : 0.0f, 0.065f, dt);
    constexpr float kAsideSeconds = 0.25f;
    if (!rover::driving()) s_aim.aside = clamp01(s_aim.aside + (uses_pad() ? dt : -dt)/kAsideSeconds);

    const float turn = anim::ease_rate(uses_pad() ? 0.035f : 0.05f, dt);
    g_camera.yaw += s_aim.turn_yaw*turn;
    g_camera.pitch += s_aim.turn_pitch*turn;
    s_aim.turn_yaw -= s_aim.turn_yaw*turn;
    s_aim.turn_pitch -= s_aim.turn_pitch*turn;
    if (s_aim.active && !uses_pad()) {
        const Vec2 moved = mouse_delta();
        const float scale = g_camera.sensitivity*kAimSensitivity;
        g_camera.yaw -= moved.x*scale;
        g_camera.pitch = std::clamp(g_camera.pitch + moved.y*scale, g_camera.min_pitch, kAimMaxPitch);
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
    step_aside();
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
