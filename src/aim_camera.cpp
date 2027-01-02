#include "aim_camera.h"

#include "actions.h"
#include "anim/spring.h"
#include "camera.h"
#include "config_types.h"
#include "creatures.h"
#include "game_state.h"
#include "input.h"
#include "interiors.h"              // interior_ceiling_at
#include "inventory_crafting.h"     // g_selected
#include "noise.h"                  // lerp
#include "player_physics.h"
#include "raylib_platform.h"
#include "session_state.h"
#include "target_focus.h"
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
constexpr float kAimSensitivity = 0.55f;
constexpr float kAimMaxPitch = GameCamera::max_pitch;

struct AimCamera {
    bool active = false;
    float blend = 0.0f;                     // 0 câmera comum, 1 sobre o ombro
    float aside = 0.0f;                     // 0 centrada no jogador, 1 ao lado dele (controle)
    float full_tilt = 0.0f;                 // há quantos segundos o analógico está no fim do curso
    float turn_yaw = 0.0f, turn_pitch = 0.0f;   // giro que falta para a transição terminar
    float pitch_before = 0.0f;
    float last_cooldown = 0.0f;
    Vec2 sweep;                             // giro pedido há pouco pelo mouse, em graus: vai esquecendo
    bool stick_back = true;                 // o analógico voltou ao meio desde o último movimento forte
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

float highest_lens_y(const Vec3& p) {
    constexpr float kCeilingGap = 0.26f;        // a folga da lente em camera.cpp, e um dedo
    return interior_ceiling_at(p.x, p.z) - kCeilingGap;
}

// O mais longe que dá para ir de `from` em direção a `to` sem entrar no chão, em construção nem no teto de uma sala. Quem
// já parte acima do teto só não sobe mais.
Vec3 clear_way(const Vec3& from, const Vec3& to) {
    if (!g_world) return to;
    constexpr int kSamples = 12;
    constexpr float kMargin = 0.18f;
    for (int i = 1; i <= kSamples; ++i) {
        const Vec3 p = vec3_add(from, vec3_scale(vec3_sub(to, from), (float)i/(float)kSamples));
        if (aim_blocked(p, kMargin) || p.y > std::max(from.y, highest_lens_y(p)))
            return vec3_add(from, vec3_scale(vec3_sub(to, from), (float)(i - 1)/(float)kSamples));
    }
    return to;
}

float heading_to(const Vec3& point) {
    const Vec2 body = get_player_render_pos();
    return std::atan2(point.x - body.x, point.z - body.y)*RAD2DEG;
}

void begin_aim() {
    // A vista gira para a criatura ali perto ou, sem nenhuma, para o que estava sob o cursor passar para o centro da tela.
    const Vec3 target = target_focus_begin(g_camera.position, aim_ray()).value_or(aim_point());
    const Vec2 body = get_player_render_pos();
    const Vec3 pivot{body.x, get_player_render_y() + kPivotHeight, body.y};
    Vec3 forward = forward_of(g_camera.yaw, g_camera.pitch);
    for (int i = 0; i < 4; ++i) forward = vec3_normalize(vec3_sub(target, shoulder(pivot, forward)));
    const float pitch = std::asin(std::clamp(-forward.y, -1.0f, 1.0f))*RAD2DEG;
    s_aim.pitch_before = g_camera.pitch;
    s_aim.turn_yaw = anim::angle_delta(g_camera.yaw, std::atan2(-forward.x, -forward.z)*RAD2DEG);
    s_aim.turn_pitch = std::clamp(pitch, g_camera.min_pitch, kAimMaxPitch) - g_camera.pitch;
    // Quem leva a vista é o foco; e a um ponto colado no jogador ela não tem como chegar.
    const bool too_near = std::hypot(target.x - body.x, target.z - body.y) < kNearestAim;
    if (target_focus_held() || too_near) s_aim.turn_yaw = s_aim.turn_pitch = 0.0f;
    s_aim.sweep = {};
    s_aim.stick_back = false;
    s_aim.active = true;
    if (!uses_pad()) input_capture_mouse(true);
}

void end_aim() {
    if (!s_aim.active) return;
    s_aim.active = false;
    s_aim.turn_yaw = 0.0f;
    s_aim.turn_pitch = s_aim.pitch_before - g_camera.pitch;
    input_capture_mouse(false);
    target_focus_end();
}

// Giro pedido pelo jogador, em graus. Com um alvo em foco, ele ajusta a mira dentro do alvo.
void turn_view(float yaw, float pitch) {
    if (target_focus_leads()) return target_focus_nudge(yaw, pitch);
    g_camera.yaw += yaw;
    g_camera.pitch = std::clamp(g_camera.pitch + pitch, g_camera.min_pitch, s_aim.active ? kAimMaxPitch : g_camera.max_pitch);
}

// Um safanão do mouse: mais giro em um instante do que qualquer ajuste dentro do alvo pediria.
void feel_sweep(float yaw, float pitch, float dt) {
    constexpr float kForget = 0.06f, kStrong = 22.0f;       // segundos; graus
    const float kept = 1.0f - anim::ease_rate(kForget, dt);
    s_aim.sweep = {s_aim.sweep.x*kept - yaw, s_aim.sweep.y*kept - pitch};
    if (vec2_length(s_aim.sweep) < kStrong) return;
    target_focus_fling(s_aim.sweep);
    s_aim.sweep = {};
}

void feel_stick(const Vec2& look) {
    constexpr float kStrong = 0.90f, kRest = 0.45f;
    const float push = vec2_length(look);
    if (push >= kStrong && s_aim.stick_back) target_focus_fling(look);
    if (push >= kStrong || push <= kRest) s_aim.stick_back = push <= kRest;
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
float aim_camera_closeness() { return s_aim.blend*s_aim.blend*(3.0f - 2.0f*s_aim.blend); }

bool aim_blocked(const Vec3& p, float margin) {
    const int tx = world_to_tile(p.x), tz = world_to_tile(p.z);
    if (!g_world->in_bounds(tx, tz)) return true;
    // O teto da coluna descarta quase todo o raio sem calcular a superfície.
    const float above = get_block_height(object_block_at(*g_world, tx, tz)) + (float)g_world->stack_height_at(tx, tz);
    if (p.y > terrain_ceiling_y(*g_world, tx, tz) + above + margin) return false;
    return p.y <= terrain_rest_y(*g_world, p.x, p.z) + margin;
}

Vec3 aim_ray() {
    // Com o cursor preso pela mira, ou sem janela (testes), aponta-se pelo centro.
    if (uses_pad() || input_mouse_captured() || GetScreenWidth() <= 0) return vec3_normalize(vec3_sub(g_camera.target, g_camera.position));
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
    const bool armed = g_selected == Block::LaserPistol && !rover::driving();
    const float friction = armed && !target_focus_held() ? target_focus_friction(g_camera.position, vec3_sub(g_camera.target, g_camera.position)) : 1.0f;
    const float turn = lerp(kTurn, kFastTurn, clamp01(s_aim.full_tilt/kHurry - 1.0f));
    const float rate = g_settings.pad_sensitivity*friction*(s_aim.active ? kAimSensitivity*g_settings.pad_aim_sensitivity : 1.0f)*dt;
    const float up = g_settings.pad_invert_y ? -look.y : look.y;
    feel_stick({look.x, up});
    turn_view(-look.x*turn*rate, -up*kTilt*rate);
}

void aim_camera_update(float dt) {
    const bool armed = g_state == GameState::Playing && g_player.hp > 0 && g_selected == Block::LaserPistol && !rover::driving();
    const bool busy = g_show_build_menu || g_minimap.world_map_open;
    const bool wanted = armed && !busy && act_down(Act::Aim) && (s_aim.active || !g_hud_pointer_over_button);
    if (wanted && !s_aim.active) begin_aim();
    if (!wanted) end_aim();
    s_aim.blend = anim::approach_value(s_aim.blend, s_aim.active ? 1.0f : 0.0f, 0.065f, dt);
    if (!s_aim.active && s_aim.blend < 0.001f) s_aim.blend = 0.0f;
    constexpr float kAsideSeconds = 0.25f;
    if (!rover::driving()) s_aim.aside = clamp01(s_aim.aside + (uses_pad() ? dt : -dt)/kAsideSeconds);

    const float turn = anim::ease_rate(uses_pad() ? 0.035f : 0.05f, dt);
    g_camera.yaw += s_aim.turn_yaw*turn;
    g_camera.pitch += s_aim.turn_pitch*turn;
    s_aim.turn_yaw -= s_aim.turn_yaw*turn;
    s_aim.turn_pitch -= s_aim.turn_pitch*turn;
    if (s_aim.active) target_focus_update(dt);
    if (s_aim.active && !uses_pad()) {
        const Vec2 moved = mouse_delta();
        const float scale = g_camera.sensitivity*kAimSensitivity;
        feel_sweep(-moved.x*scale, moved.y*scale, dt);
        turn_view(-moved.x*scale, moved.y*scale);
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
    const float t = aim_camera_closeness();
    const Vec2 body = get_player_render_pos();
    Vec3 pivot{body.x, camera_feet_y() + kPivotHeight, body.y};
    const float highest = highest_lens_y(pivot);
    pivot.y = std::min(pivot.y, highest);
    const Vec3 forward = forward_of(g_camera.yaw, g_camera.pitch);
    Vec3 beside = shoulder(pivot, forward);
    beside.y = std::min(beside.y, highest);
    const Vec3 side = clear_way(pivot, beside);
    const Vec3 eye = clear_way(side, vec3_sub(side, vec3_scale(forward, kBack)));

    const Vec3 before = vec3_normalize(vec3_sub(g_camera.target, g_camera.position));
    g_camera.position = vec3_add(vec3_scale(g_camera.position, 1.0f - t), vec3_scale(eye, t));
    const Vec3 look = vec3_normalize(vec3_add(vec3_scale(before, 1.0f - t), vec3_scale(forward, t)));
    g_camera.target = vec3_add(g_camera.position, vec3_scale(look, kBack));
}
