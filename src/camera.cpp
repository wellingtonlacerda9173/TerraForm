#include "camera.h"

#include "actions.h"            // uses_pad
#include "aim_camera.h"
#include "anim/spring.h"
#include "config_types.h"
#include "game_clock.h"
#include "game_state.h"
#include "interiors.h"          // interior_ceiling_at
#include "noise.h"              // lerp
#include "player_physics.h"
#include "raylib_platform.h"
#include "rumble.h"
#include "session_state.h"
#include "target_focus.h"
#include "terrain_surface.h"
#include "vehicle/rover.h"
#include "world.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

extern CameraConfig g_camera_cfg;
extern GameSettings g_settings;

GameCamera g_camera;
SESSION_STATE(g_camera);

namespace {

constexpr float kChestHeight = 1.10f;       // de longe a camera gira em volta do peito...
constexpr float kShoulderHeight = 1.62f;    // ...e de perto em volta do ombro direito
constexpr float kShoulderSide = 0.55f;
constexpr float kOverHelmet = 0.50f;        // o que sobe alem do ombro quando nao ha' lugar ao lado
constexpr float kNear = 0.9f, kFar = 2.3f;  // distancias em que ela esta' toda no ombro e toda no peito

// O que a camera lembra de um quadro para o outro.
struct Rig {
    double time = -1.0;         // do ultimo quadro; negativo = comecar sem transicao
    float feet = 0.0f;
    Vec2 body;                  // voando, a camera vem um pouco atras
    float glide = 0.0f;         // 0 com apoio, 1 voando
    float rush = 0.0f;          // 0..1: quanto a velocidade do voo abre a vista
    float open = 1.0f;         // parcela da distancia pedida que os obstaculos deixam
    float side = 0.0f;          // quanto esta' para a direita do pescoco
    float lift = 0.0f;          // quanto subiu por nao caber ao lado
    float reach = 0.0f;         // distancia ate' o pivo
};
Rig s_rig;
SESSION_STATE(s_rig);

std::unordered_map<int, float> s_faded;     // coluna -> transparencia
SESSION_STATE(s_faded);

Vec3 along(const Vec3& from, const Vec3& way, float distance) { return vec3_add(from, vec3_scale(way, distance)); }

Vec3 view_direction(float yaw, float pitch) {
    const float y = yaw*DEG2RAD, p = pitch*DEG2RAD;
    return {-std::sin(y)*std::cos(p), -std::sin(p), -std::cos(y)*std::cos(p)};
}

// ============= Onde a camera cabe =============
// A tela tem largura: rente a um paredao as bordas da lente furariam o solo, entao o entorno tambem conta.
constexpr float kLens = 0.20f, kLensMargin = 0.12f, kGroundMargin = 0.35f, kCeilingMargin = 0.25f;
constexpr Vec2 kAround[] = {{kLens, 0.0f}, {-kLens, 0.0f}, {0.0f, kLens}, {0.0f, -kLens}};

bool under_ceiling(const Vec3& p) { return p.y < interior_ceiling_at(p.x, p.z) - kCeilingMargin; }

bool lens_fits(const Vec3& p) {
    if (!under_ceiling(p) || aim_blocked(p, kGroundMargin)) return false;
    return std::none_of(std::begin(kAround), std::end(kAround),
                        [&p](const Vec2& side) { return aim_blocked({p.x + side.x, p.y, p.z + side.y}, kLensMargin); });
}

// So' o ponto, para as sondas que anunciam o obstaculo.
bool point_fits(const Vec3& p) { return under_ceiling(p) && !aim_blocked(p, kLensMargin); }

float lowest_camera_y(float x, float z) {
    float y = terrain_rest_y(*g_world, x, z) + kGroundMargin;
    for (const Vec2& side : kAround) y = std::max(y, terrain_rest_y(*g_world, x + side.x, z + side.y) + kLensMargin);
    return y + 0.01f;
}

float highest_camera_y(float x, float z) { return interior_ceiling_at(x, z) - kCeilingMargin - 0.01f; }

// Os pontos de onde a camera parte sobem com o jogador: voando no teto de uma sala, passariam dele.
Vec3 inside_room(Vec3 p) {
    p.y = std::min(std::max(p.y, lowest_camera_y(p.x, p.z)), highest_camera_y(p.x, p.z));
    return p;
}

// Quanto se anda de `from` na direcao `way` sem encostar em nada, no maximo `reach`. O fim e' refinado: contado em
// passos inteiros, a camera tremeria ao girar rente a uma parede.
template <class Fits>
float clear_reach(const Vec3& from, const Vec3& way, float reach, Fits fits) {
    const float step = std::clamp(0.03f*reach, 0.14f, 0.60f);
    float clear = 0.0f;
    while (clear < reach) {
        float blocked = std::min(clear + step, reach);
        if (fits(along(from, way, blocked))) {
            clear = blocked;
            continue;
        }
        for (int i = 0; i < 6; ++i) {
            const float middle = 0.5f*(clear + blocked);
            (fits(along(from, way, middle)) ? clear : blocked) = middle;
        }
        break;
    }
    return clear;
}

// ============= Voo =============

// Onde a camera ve o corpo: no voo ele sai na frente e ela alcanca, e no pouso o atraso se desfaz.
Vec2 follow_body(Vec2 body, float chest_y, bool first, float dt) {
    constexpr float kTrail = 0.055f, kSettleSeconds = 0.4f, kTeleport = 5.0f;
    const Flight& flight = g_physics.flight;
    s_rig.glide = first ? 0.0f : approach(s_rig.glide, flight.airborne ? 1.0f : 0.0f, dt/kSettleSeconds);
    const float half_life = kTrail*s_rig.glide;
    if (first || half_life < 1e-3f || vec2_length(vec2_sub(body, s_rig.body)) > kTeleport) return s_rig.body = body;
    s_rig.body = vec2_lerp(s_rig.body, body, anim::ease_rate(half_life, dt));
    const Vec2 behind = vec2_sub(s_rig.body, body);
    const float trail = vec2_length(behind);
    if (trail < 1e-3f) return body;
    // Contornando uma parede o atraso cortaria por dentro dela.
    const Vec2 way = vec2_scale(behind, 1.0f/trail);
    return vec2_add(body, vec2_scale(way, clear_reach({body.x, chest_y, body.y}, {way.x, 0.0f, way.y}, trail, lens_fits)));
}

void open_view(bool first, float dt) {
    constexpr float kFrom = 6.0f, kTo = 12.3f, kHalfLife = 0.22f;       // m/s; do jato parado 'a velocidade maxima
    const float speed = std::hypot(vec2_length(g_player.vel), g_player.vel_y);
    const float rush = g_physics.flight.airborne && g_settings.camera_shake ? smoothstep01(kFrom, kTo, speed) : 0.0f;
    s_rig.rush = first ? 0.0f : anim::approach_value(s_rig.rush, rush, kHalfLife, dt);
}

// ============= Distancia =============

// Olhando para o ceu a camera escorrega para junto do ombro: de longe e por baixo, o astronauta taparia a vista.
float orbit_distance() {
    constexpr float kFrom = -10.0f, kTo = -50.0f, kBeside = 0.45f;
    return g_camera.distance*std::pow(kBeside/g_camera.distance, smoothstep01(kFrom, kTo, g_camera.pitch));
}

// Um obstaculo perto da linha da vista ja' aproxima a camera um pouco, e quando a vista chega nele falta pouco a
// andar: girar por tras de uma quina nao vira um pulo.
float foreseen_reach(const Vec3& chest, float want, float reach) {
    struct Feeler { float yaw, pitch; };
    constexpr Feeler kFeelers[] = {{4, 0}, {-4, 0}, {9, 0}, {-9, 0}, {15, 0}, {-15, 0}, {22, 0}, {-22, 0}, {30, 0}, {-30, 0}, {0, -7}, {0, -15}};
    constexpr float kFeels = 36.0f;
    const float clearance = chest.y - lowest_camera_y(chest.x, chest.z);
    for (const Feeler& feeler : kFeelers) {
        const Vec3 way = vec3_scale(view_direction(g_camera.yaw + feeler.yaw, g_camera.pitch + feeler.pitch), -1.0f);
        const float clear = clear_reach(chest, way, want, point_fits);
        // O chao plano nao e' surpresa: a distancia ate' ele ja' muda aos poucos com a inclinacao.
        if (clear >= want || (way.y < 0.0f && clear >= 0.85f*clearance/-way.y)) continue;
        reach = std::min(reach, lerp(clear, want, smoothstep01(0.0f, kFeels, std::hypot(feeler.yaw, feeler.pitch))));
    }
    return reach;
}

// Quanto ha' de lugar 'a direita do pescoco para a camera inteira, e nao so' para o ombro: com o ombro rente a uma
// parede, um grau de giro a jogaria de longe para dentro do capacete.
float room_beside(const Vec3& neck, const Vec3& right, float wanted, const Vec3& back, float reach) {
    // O teto encurta a vista por igual de qualquer lado. Contado como falta de lugar, ele a poria dentro do capacete.
    if (back.y > 0.0f) reach = std::min(reach, std::max(0.0f, highest_camera_y(neck.x, neck.z) - neck.y)/back.y);
    const auto clears = [&](float side) { return clear_reach(along(neck, right, side), back, reach, lens_fits) >= reach; };
    float blocked = clear_reach(neck, right, wanted, lens_fits), room = 0.0f;
    if (blocked <= 0.0f || clears(blocked)) return blocked;
    for (int i = 0; i < 6; ++i) {
        const float middle = 0.5f*(room + blocked);
        (clears(middle) ? room : blocked) = middle;
    }
    return room;
}

// A mira chega para o lado por conta propria (aim_camera.cpp) e so' olha o solo embaixo da lente: rente a uma parede, a
// lente volta por cima do capacete ate' caber, sem mudar a vista.
void fit_aiming_lens(const Vec3& over_helmet) {
    if (lens_fits(g_camera.position)) return;
    const Vec3 way = vec3_sub(g_camera.position, over_helmet);
    const float reach = std::max(vec3_length(way), 1e-3f);
    const float clear = clear_reach(over_helmet, vec3_scale(way, 1.0f/reach), reach, lens_fits);
    const Vec3 back = vec3_scale(way, clear/reach - 1.0f);
    g_camera.position = vec3_add(g_camera.position, back);
    g_camera.target = vec3_add(g_camera.target, back);
}

// ============= Blocos colados na lente =============

int tile_key(int tx, int tz) { return ((tz & 0xFFFF) << 16) ^ (tx & 0xFFFF); }

bool inside_block(const Vec3& p, int tx, int tz) {
    const Block object = object_block_at(*g_world, tx, tz);
    const float above = (is_invisible_collider(object) ? 0.0f : get_block_height(object)) + (float)g_world->stack_height_at(tx, tz);
    return above > 0.0f && p.y <= terrain_grid_y(*g_world, 2*tx, 2*tz) + above + 0.02f;
}

// O que tapa as beiradas da imagem fica translucido aos poucos, e volta aos poucos.
void fade_blocks(const Vec3* chest, float dt) {
    std::unordered_map<int, float> covering;
    if (chest) {
        const Vec3 view = vec3_sub(*chest, g_camera.position);
        const float length = vec3_length(view), edge = std::clamp(0.18f*length, 0.45f, 1.55f);
        const Vec3 right = vec3_normalize(vec3_cross(view_direction(g_camera.yaw, g_camera.pitch), {0.0f, 1.0f, 0.0f}));
        const Vec3 up = vec3_cross(right, view_direction(g_camera.yaw, g_camera.pitch));
        for (const Vec3& offset : {vec3_scale(right, edge), vec3_scale(right, -edge), vec3_scale(up, 0.95f*edge), vec3_scale(up, -0.70f*edge)}) {
            const Vec3 to = vec3_sub(vec3_add(g_camera.position, offset), *chest);
            const int steps = std::max(1, (int)std::ceil(vec3_length(to)/0.14f));
            for (int i = 1; i <= steps; ++i) {
                const Vec3 p = along(*chest, to, (float)i/(float)steps);
                const int tx = world_to_tile(p.x), tz = world_to_tile(p.z);
                if (g_world->in_bounds(tx, tz) && inside_block(p, tx, tz)) covering[tile_key(tx, tz)] = g_camera_cfg.transparency_alpha;
            }
        }
    }
    for (const auto& [tile, alpha] : covering) s_faded.try_emplace(tile, 1.0f);
    for (auto it = s_faded.begin(); it != s_faded.end();) {
        const auto wanted = covering.find(it->first);
        if (wanted != covering.end()) it->second = approach(it->second, wanted->second, g_camera_cfg.transparency_fade_in*dt);
        else it->second = approach(it->second, 1.0f, g_camera_cfg.transparency_fade_out*dt);
        it = it->second >= 0.995f && wanted == covering.end() ? s_faded.erase(it) : std::next(it);
    }
}

}  // namespace

float camera_occluder_alpha_for_tile(int tx, int tz) {
    const auto it = s_faded.find(tile_key(tx, tz));
    return it == s_faded.end() ? 1.0f : std::clamp(it->second, 0.08f, 1.0f);
}

// ============= Quadro =============

void reset_camera_near_player(bool reset_angles) {
    g_camera.distance = std::clamp(g_camera_cfg.spawn_distance, g_camera.min_distance, g_camera.max_distance);
    g_camera.effective_distance = g_camera.distance;
    if (reset_angles) {
        g_camera.pitch = std::clamp(g_camera_cfg.spawn_pitch, g_camera.min_pitch, g_camera.max_pitch);
        g_camera.yaw = g_camera_cfg.spawn_yaw;
    }
    s_rig = {};
    s_faded.clear();
}

float camera_feet_y() { return s_rig.time < 0.0 ? get_player_render_y() : s_rig.feet; }

float camera_fov() {
    constexpr float kStill = 74.0f, kRush = 6.0f, kAimedPart = 0.75f;
    return (kStill + kRush*s_rig.rush)*lerp(1.0f, kAimedPart, aim_camera_closeness());
}

void update_camera_for_frame() {
    if (!g_world) return;
    if (rover::camera_apply(game_frame_time())) {
        fade_blocks(nullptr, game_frame_time());
        s_rig = {};
        return;
    }
    const double now = game_time();
    const bool first = s_rig.time < 0.0 || now < s_rig.time;
    const float dt = first ? 0.0f : std::min((float)(now - s_rig.time), 0.1f);
    s_rig.time = now;

    constexpr float kStepHalfLife = 0.04f, kLargestLag = 0.6f, kTeleport = 5.0f;
    const float feet = get_player_render_y();
    if (first || std::fabs(feet - s_rig.feet) > kTeleport) s_rig.feet = feet;
    s_rig.feet = std::clamp(anim::approach_value(s_rig.feet, feet, kStepHalfLife, dt), feet - kLargestLag, feet + kLargestLag);
    const Vec2 body = follow_body(get_player_render_pos(), s_rig.feet + kChestHeight, first, dt);
    open_view(first, dt);

    const Vec3 view = view_direction(g_camera.yaw, g_camera.pitch), back = vec3_scale(view, -1.0f);
    const Vec3 right = vec3_normalize(vec3_cross(view, g_camera.up));
    const Vec3 chest = inside_room({body.x, s_rig.feet + kChestHeight, body.y});

    // Aproxima depressa, volta devagar.
    constexpr float kIn = 0.03f, kOut = 0.22f;
    const float want = orbit_distance(), clear = clear_reach(chest, back, want, lens_fits);
    const float open = foreseen_reach(chest, want, clear)/want;
    s_rig.open = first ? open : anim::approach_value(s_rig.open, open, open < s_rig.open ? kIn : kOut, dt);
    s_rig.open = std::min(s_rig.open, clear/want);
    const float reach = want*s_rig.open;

    constexpr float kSlide = 0.08f, kTargetAhead = 0.3f;
    const float beside = 1.0f - smoothstep01(kNear, kFar, reach);
    const Vec3 neck = inside_room({body.x, s_rig.feet + lerp(kChestHeight, kShoulderHeight, beside), body.y});
    const float room = room_beside(neck, right, kShoulderSide*beside, back, reach);
    const float side = uses_pad() ? 0.0f : room;    // com controle quem chega para o lado e' a mira (step_aside)
    const float lift = kOverHelmet*std::max(0.0f, beside - room/kShoulderSide);
    s_rig.side = first ? side : std::min(room, anim::approach_value(s_rig.side, side, kSlide, dt));
    s_rig.lift = first ? lift : anim::approach_value(s_rig.lift, lift, kSlide, dt);
    Vec3 pivot = along(neck, right, s_rig.side);
    pivot.y += s_rig.lift;
    pivot = inside_room(pivot);

    const float free = clear_reach(pivot, back, reach, lens_fits);
    s_rig.reach = first ? free : std::min(free, anim::approach_value(s_rig.reach, free, kSlide, dt));

    g_camera.position = along(pivot, back, s_rig.reach);
    g_camera.target = along(g_camera.position, view, std::max(s_rig.reach, kTargetAhead));
    g_camera.effective_distance = vec3_length(vec3_sub(g_camera.position, chest));
    fade_blocks(&chest, dt);
    const Vec3 unaimed = g_camera.position;
    aim_camera_apply();
    if (vec3_length(vec3_sub(g_camera.position, unaimed)) > 1e-4f)
        fit_aiming_lens(inside_room({body.x, s_rig.feet + kShoulderHeight + kOverHelmet, body.y}));
    target_focus_apply();
}

// ============= Tremor =============
namespace {

struct Shake {
    float amount = 0.0f;
    float phase = 0.0f;       // tempo proprio: na pausa a imagem nao treme
    float last_dust = 0.0f;
    int last_hp = -1;         // -1 = ainda sem leitura
};
Shake g_shake;
SESSION_STATE(g_shake);

}  // namespace

void camera_shake_update(float dt) {
    constexpr float kDecay = 3.0f, kBlastRange = 40.0f;
    float hit = 0.0f;
    if (g_shake.last_hp >= 0 && g_player.hp < g_shake.last_hp)
        hit = std::clamp((float)(g_shake.last_hp - g_player.hp) / 20.0f, 0.3f, 1.0f);
    // A poeira recomeca tanto no pouso forte quanto no impacto de meteoro; longe quase nao se sente.
    if (g_physics.landing_dust_timer > g_shake.last_dust + 0.01f) {
        const float away = std::hypot(g_physics.landing_dust_pos.x - g_player.pos.x,
                                      g_physics.landing_dust_pos.z - g_player.pos.y);
        hit = std::max(hit, g_physics.landing_dust_intensity * clamp01(1.0f - away / kBlastRange));
    }
    g_shake.last_hp = g_player.hp;
    g_shake.last_dust = g_physics.landing_dust_timer;
    g_shake.amount = g_settings.camera_shake ? std::max(hit, g_shake.amount - kDecay * dt) : 0.0f;
    g_shake.amount = std::max(0.0f, g_shake.amount);
    g_shake.phase += dt;
}

float camera_shake_amount() { return g_shake.amount; }
void camera_shake_add(float amount) {
    rumble(Rumble::Quake, amount);      // ajuste 'a parte: vale com o tremor da camera desligado
    if (g_settings.camera_shake) g_shake.amount = std::clamp(std::max(g_shake.amount, amount), 0.0f, 1.0f);
}

// ============= Matrizes =============

// Aplicar matriz de view (gluLookAt manual)
void apply_look_at() {
    Vec3 f = vec3_normalize(vec3_sub(g_camera.target, g_camera.position)); // Forward
    Vec3 s = vec3_normalize(vec3_cross(f, g_camera.up));                   // Side (right)
    Vec3 u = vec3_cross(s, f);                                              // Up ajustado

    // Matriz de view (column-major para OpenGL)
    float m[16] = {
         s.x,  u.x, -f.x, 0.0f,
         s.y,  u.y, -f.y, 0.0f,
         s.z,  u.z, -f.z, 0.0f,
        -vec3_dot(s, g_camera.position),
        -vec3_dot(u, g_camera.position),
         vec3_dot(f, g_camera.position),
        1.0f
    };

    if (g_settings.camera_shake) {
        constexpr float kReach = 0.07f;   // metros
        m[12] += kReach * g_shake.amount * std::sin(g_shake.phase * 71.0f);
        m[13] += kReach * g_shake.amount * std::sin(g_shake.phase * 53.0f + 1.3f);
    }

    rlMultMatrixf(m);
}

// Projecao perspectiva manual
void apply_perspective(float fov_degrees, float aspect, float near_plane, float far_plane) {
    float fov_rad = fov_degrees * (kPi / 180.0f);
    float f = 1.0f / std::tan(fov_rad / 2.0f);

    float m[16] = {
        f / aspect, 0.0f,  0.0f,                                           0.0f,
        0.0f,       f,     0.0f,                                           0.0f,
        0.0f,       0.0f, (far_plane + near_plane) / (near_plane - far_plane), -1.0f,
        0.0f,       0.0f, (2.0f * far_plane * near_plane) / (near_plane - far_plane), 0.0f
    };

    rlMultMatrixf(m);
}

// Calcular direcao do ray a partir da posicao do mouse na tela
Vec3 get_mouse_ray_direction(int mouse_x, int mouse_y, int win_w, int win_h) {
    const float aspect = (float)win_w / (float)win_h;
    const float tan_half_fov = std::tan(camera_fov() * (kPi / 180.0f) / 2.0f);

    // Normalizar coordenadas do mouse para [-1, 1]
    const float ndc_x = (2.0f * (float)mouse_x / (float)win_w) - 1.0f;
    const float ndc_y = 1.0f - (2.0f * (float)mouse_y / (float)win_h);  // Invertido porque Y da tela cresce para baixo

    const Vec3 forward = vec3_normalize(vec3_sub(g_camera.target, g_camera.position));
    const Vec3 right = vec3_normalize(vec3_cross(forward, g_camera.up));
    const Vec3 up = vec3_cross(right, forward);
    return vec3_normalize(vec3_add(forward, vec3_add(vec3_scale(right, ndc_x * aspect * tan_half_fov),
                                                     vec3_scale(up, ndc_y * tan_half_fov))));
}

// Ver comentario da declaracao em camera.h.
bool world_to_screen(Vec3 world, int win_w, int win_h, float& out_x, float& out_y) {
    Vec3 cam_forward = vec3_normalize(vec3_sub(g_camera.target, g_camera.position));
    Vec3 world_up = {0.0f, 1.0f, 0.0f};
    Vec3 cam_right = vec3_normalize(vec3_cross(cam_forward, world_up));
    Vec3 cam_up = vec3_cross(cam_right, cam_forward);

    Vec3 rel = vec3_sub(world, g_camera.position);
    // Coordenadas no espaco da camera. z_view > 0 = na frente (mesma convencao do -cam_forward
    // usado em get_mouse_ray_direction).
    float x_view = vec3_dot(rel, cam_right);
    float y_view = vec3_dot(rel, cam_up);
    float z_view = vec3_dot(rel, cam_forward);
    if (z_view <= 0.0001f) return false;

    float aspect = (float)win_w / (float)std::max(1, win_h);
    float tan_half = std::tan(camera_fov() * (kPi / 180.0f) * 0.5f);
    float ndc_x = (x_view / z_view) / (tan_half * aspect);
    float ndc_y = (y_view / z_view) / tan_half;

    out_x = ((ndc_x + 1.0f) * 0.5f) * (float)win_w;
    out_y = ((1.0f - ndc_y) * 0.5f) * (float)win_h;
    return true;
}
