#include "player_visual.h"

#include "aim_camera.h"
#include "anim/biped.h"
#include "camera.h"
#include "config_types.h"
#include "creatures.h"
#include "game_clock.h"
#include "game_state.h"
#include "gfx/model.h"
#include "inventory_crafting.h"     // g_selected
#include "player_gear.h"
#include "player_physics.h"
#include "raymath.h"
#include "render_primitives.h"
#include "session_state.h"
#include "world.h"

#include <chrono>

extern PlayerVisualConfig g_player_visual_cfg;
extern int g_target_x, g_target_y;          // bloco sob a mira
extern float g_player_oxygen, g_temperature;

namespace {

constexpr float kWeaponStaysUp = 1.1f;      // segundos com a arma erguida depois do último tiro
constexpr float kDetailDistance = 9.0f;     // além disto vale o nível de detalhe 1

gfx::Model s_model;                         // recurso da placa: não é estado de sessão

struct Visual {
    anim::Biped body;
    double last_time = -1.0;
    float last_cooldown = 0.0f, last_strike = 0.0f, last_hit = 0.0f;
    float weapon_up = 0.0f;                 // segundos que faltam para baixar a arma
    float tool = 0.0f;                      // ferramenta na mão, 0..1
    float drill_angle = 0.0f, drill_speed = 0.0f;
    Vector3 cut{};                          // onde a ferramenta está cortando
    gfx::ModelLook look;
};
Visual s_visual;
SESSION_STATE(s_visual);

double s_cpu_ms = 0.0;
int s_cpu_frames = 0;

struct CpuTimer {
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    ~CpuTimer() { s_cpu_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(); }
};

Vector3 to_vector3(const Vec3& v) { return {v.x, v.y, v.z}; }

float ground_height(float x, float z) {
    const int tx = world_to_tile(x), tz = world_to_tile(z);
    if (!g_world || !g_world->in_bounds(tx, tz)) return g_player.ground_height;
    return stack_top_height_at(*g_world, tx, tz);
}

Vector3 body_position() {
    const Vec2 at = get_player_render_pos();
    return {at.x, get_player_render_y(), at.y};
}

bool holding_pistol() { return g_selected == Block::LaserPistol; }
bool dead() { return g_state == GameState::Dead || g_player.hp <= 0; }

Block ground_block() {
    const Vector3 at = body_position();
    const int tx = world_to_tile(at.x), tz = world_to_tile(at.z);
    return g_world && g_world->in_bounds(tx, tz) ? surface_block_at(*g_world, tx, tz) : Block::Dirt;
}

// A face do bloco voltada para o jogador, na altura em que a broca o alcança.
Vector3 mining_point() {
    const Vector3 at = body_position();
    const Vector3 center{(float)g_target_x, ground_height((float)g_target_x, (float)g_target_y), (float)g_target_y};
    Vector3 out = Vector3Subtract(at, center);
    out.y = 0.0f;
    const float away = Vector3Length(out);
    const Vector3 face = away > 0.55f ? Vector3Add(center, Vector3Scale(out, 0.42f/away)) : center;
    const float top = center.y - at.y;
    return {face.x, at.y + std::clamp(top - 0.06f, -0.6f, 1.25f), face.z};
}

anim::BipedInput read_player(float dt) {
    anim::BipedInput in;
    in.position = body_position();
    in.yaw = g_physics.render_rotation;
    in.vertical_speed = g_player.vel_y;
    in.swimming = g_physics.in_water;
    in.grounded = g_player.on_ground;
    in.flying = g_player.jetpack_active;
    in.braking = g_player.landing_assist_active;
    // No gelo, sem apertar nada, o corpo desliza de pé: as pernas não continuam andando (pedido do jogador).
    in.sliding = g_physics.terrain == TerrainPhysicsType::Ice && g_player.walk_blend < 0.3f;
    in.dead = dead();
    in.ground = ground_height;

    s_visual.weapon_up = std::max(s_visual.weapon_up - dt, 0.0f);
    if (holding_pistol()) {
        in.hands = anim::Hands::OneHanded;
        in.raised = !in.dead && (aim_camera_active() || s_visual.weapon_up > 0.0f);
        if (in.raised) in.target = to_vector3(aim_point());
    } else if (g_player.is_mining && !in.dead) {
        s_visual.cut = mining_point();
        in.hands = anim::Hands::TwoHanded;
        in.raised = true;
        in.target = s_visual.cut;
    }
    return in;
}

// Golpes: entram uma vez, no quadro em que acontecem.
void read_impacts() {
    const float cooldown = laser_cooldown_fraction();
    if (holding_pistol() && cooldown > s_visual.last_cooldown + 0.05f) {
        s_visual.body.recoil(1.0f);
        s_visual.weapon_up = kWeaponStaysUp;
    }
    s_visual.last_cooldown = cooldown;

    const float strike = g_player.is_mining ? g_player.mine_anim : 0.0f;
    if (strike > s_visual.last_strike + 0.02f) s_visual.body.strike(1.0f);
    s_visual.last_strike = strike;

    if (g_player_hit_timer > s_visual.last_hit)
        s_visual.body.hurt({-g_player_hit_dir_x, 0.0f, -g_player_hit_dir_z}, std::clamp(0.05f*(float)g_player_hit_amount, 0.5f, 1.4f));
    s_visual.last_hit = g_player_hit_timer;
}

// Poeira, geada e fuligem do traje, conforme o chão, a temperatura e a vida.
void update_look(float dt) {
    const Block floor = ground_block();
    const PlayerVisualConfig& cfg = g_player_visual_cfg;
    const bool dusty = floor == Block::Dirt || floor == Block::Sand || floor == Block::Stone;
    const bool icy = floor == Block::Snow || floor == Block::Ice;
    const float dust = cfg.suit_wear_strength + (dusty ? 2.0f*cfg.suit_dirt_strength : 0.0f);
    const float frost = clamp01(smoothstep01(-35.0f, -65.0f, g_temperature)*cfg.suit_frost_strength + (icy ? 0.26f : 0.0f));
    const float scorch = clamp01((100.0f - (float)g_player.hp)/100.0f)*2.0f*cfg.suit_damage_strength;
    gfx::ModelLook& look = s_visual.look;
    look.dust = anim::approach_value(look.dust, g_physics.in_water ? 0.0f : clamp01(dust), 1.2f, dt);
    look.frost = anim::approach_value(look.frost, frost, 1.5f, dt);
    look.scorch = anim::approach_value(look.scorch, clamp01(scorch), 0.3f, dt);
    look.glow = 1.0f;
}

anim::Joint at(const char* socket) { return s_visual.body.socket(socket); }

// Disco macio rente ao chão: sombra de contato ou aviso de perigo.
void ground_disc(Vector3 center, float radius, Vector3 color, float alpha) {
    constexpr int kSides = 20;
    rlBegin(RL_TRIANGLES);
    for (int i = 0; i < kSides; ++i) {
        const float a = 2.0f*PI*(float)i/(float)kSides, b = 2.0f*PI*(float)(i + 1)/(float)kSides;
        rlColor4f(color.x, color.y, color.z, alpha);
        rlVertex3f(center.x, center.y, center.z);
        rlColor4f(color.x, color.y, color.z, 0.0f);
        rlVertex3f(center.x + radius*std::cos(a), center.y, center.z + radius*std::sin(a));
        rlVertex3f(center.x + radius*std::cos(b), center.y, center.z + radius*std::sin(b));
    }
    rlEnd();
}

void draw_ground_marks() {
    const Vector3 body = body_position();
    const Vector3 floor{body.x, g_player.ground_height + 0.025f, body.z};
    const float height = std::max(body.y - g_player.ground_height, 0.0f);
    if (!g_physics.in_water) ground_disc(floor, 0.42f + 0.12f*height, {0.0f, 0.0f, 0.0f}, 0.42f/(1.0f + 1.4f*height));
    if (g_player.hp < 30 || g_player_oxygen < 20.0f) {
        const float pulse = 0.5f + 0.5f*std::sin(g_player.anim_frame*8.0f);
        ground_disc({floor.x, floor.y + 0.01f, floor.z}, 1.0f, {0.95f, 0.35f, 0.20f}, 0.55f*pulse);
    }
}

void draw_body(gfx::Pass pass) {
    const anim::Biped& body = s_visual.body;
    if (!s_model.ready()) {
        const Vector3 at = body_position();
        if (pass != gfx::Pass::Transparent)
            render_sphere_3d(at.x, at.y + 0.9f, at.z, 0.32f, 0.85f, 0.86f, 0.88f, 1.0f, 10, 14, 2.8f);
        return;
    }
    const Vector3 eye = to_vector3(g_camera.position);
    const bool close = Vector3Distance(eye, body.origin()) < kDetailDistance;
    s_model.draw(pass, body.origin(), body.bones(), s_visual.look, close && pass == gfx::Pass::Opaque ? 0 : 1);
}

}  // namespace

void player_visual_load() {
    if (s_model.load("characters/astronaut") && !s_visual.body.setup(s_model.skeleton())) s_model.unload();
}

void player_visual_unload() {
    s_model.unload();
    gfx::shutdown_models();
}

void player_visual_update() {
    const CpuTimer timer;
    ++s_cpu_frames;
    if (!s_model.ready()) return;
    // O relógio recomeça quando uma cena nova da verificação começa: aí não há quadro anterior.
    const double now = game_time();
    const bool running = g_state == GameState::Playing || g_state == GameState::Dead;
    const bool first = s_visual.last_time < 0.0 || now < s_visual.last_time;
    const float dt = first || !running ? 0.0f : std::min((float)(now - s_visual.last_time), 0.1f);
    s_visual.last_time = now;
    if (first) s_visual.body.reset();

    read_impacts();
    s_visual.body.update(dt, read_player(dt));
    update_look(first ? 100.0f : dt);

    s_visual.tool = anim::approach_value(s_visual.tool, g_player.is_mining ? 1.0f : 0.0f, 0.05f, dt);
    s_visual.drill_speed = anim::approach_value(s_visual.drill_speed, g_player.is_mining ? 1500.0f : 0.0f, 0.12f, dt);
    s_visual.drill_angle = std::fmod(s_visual.drill_angle + s_visual.drill_speed*dt, 360.0f);
}

void player_visual_draw(gfx::Pass pass) {
    const CpuTimer timer;
    rlSetTexture(rlGetTextureIdDefault());
    draw_body(pass);
    if (!s_model.ready()) return;

    const bool pistol = holding_pistol(), tool = !pistol && s_visual.tool > 0.35f;
    const float fuel = clamp01(g_player.jetpack_fuel/100.0f);
    if (pass != gfx::Pass::Transparent) {
        if (pistol) draw_pistol(at("socket_weapon_r"));
        if (tool) draw_tool(at("socket_tool_r"), s_visual.drill_angle);
        if (pass == gfx::Pass::Shadow) return;
        // Verde com combustível, vermelha piscando quando acaba.
        const bool fuel_ok = g_player.jetpack_fuel > 15.0f;
        draw_fuel_gauge(at("socket_fuel_gauge"), fuel);
        draw_status_light(at("socket_status_light"), fuel_ok, fuel_ok ? 1.0f : 0.45f + 0.55f*std::fabs(std::sin(g_player.anim_frame*4.5f)));
        return;
    }

    draw_ground_marks();
    gfx::begin_glow();
    const float lamp = std::clamp(g_player_visual_cfg.headlamp_intensity, 0.0f, 2.0f);
    draw_headlamp_glow(at("socket_headlamp_l"), lamp);
    draw_headlamp_glow(at("socket_headlamp_r"), lamp);
    if (pistol) draw_pistol_glow(at("socket_weapon_r"));
    if (tool && g_player.is_mining)
        draw_tool_glow(at("socket_tool_r"), s_visual.cut, clamp01(0.45f + 2.6f*g_player.mine_anim)*s_visual.tool);
    // Sem olhar o combustível: a rajada de pouso liga o propulsor mesmo com o tanque vazio, e é aí que o
    // jogador mais espera ver a chama (defeito já relatado por ele).
    if (g_player.jetpack_active) {
        draw_flame_glow(at("socket_nozzle_l"), g_player.jetpack_flame_anim, g_player.landing_assist_active);
        draw_flame_glow(at("socket_nozzle_r"), g_player.jetpack_flame_anim, g_player.landing_assist_active);
    }
    gfx::end_glow();
}

PlayerLights player_visual_lights() {
    PlayerLights lights;
    const Vector3 body = body_position();
    const float yaw = (s_model.ready() ? s_visual.body.yaw() : g_physics.render_rotation)*DEG2RAD;
    const Vector3 front{std::sin(yaw), 0.0f, std::cos(yaw)};
    lights.jet_on = g_player.jetpack_active;
    if (!s_model.ready()) {
        lights.headlamp = Vector3Add(body, {0.7f*front.x, 1.7f, 0.7f*front.z});
        lights.jet = Vector3Add(body, {-0.3f*front.x, 0.7f, -0.3f*front.z});
        return lights;
    }
    // Dentro da cabeça ela só acenderia o próprio traje por dentro.
    const anim::Joint left = at("socket_headlamp_l"), right = at("socket_headlamp_r");
    const Vector3 out = Vector3RotateByQuaternion({0.0f, 0.0f, 1.0f}, left.rotation);
    lights.headlamp = Vector3Add(Vector3Lerp(left.position, right.position, 0.5f), Vector3Scale(out, 0.6f));
    const anim::Joint a = at("socket_nozzle_l"), b = at("socket_nozzle_r");
    const Vector3 down = Vector3RotateByQuaternion({0.0f, 0.0f, 1.0f}, a.rotation);
    lights.jet = Vector3Add(Vector3Lerp(a.position, b.position, 0.5f), Vector3Scale(down, 0.30f));
    return lights;
}

double player_visual_take_cpu_ms() {
    const double mean = s_cpu_frames ? s_cpu_ms/s_cpu_frames : 0.0;
    s_cpu_ms = 0.0;
    s_cpu_frames = 0;
    return mean;
}

// Ponta do cano: é de onde sai o traço do tiro (creatures.cpp).
Vec3 get_weapon_muzzle_pos() {
    if (s_model.ready()) {
        const Vector3 tip = anim::transform(at("socket_weapon_r"), kPistolMuzzle);
        return {tip.x, tip.y, tip.z};
    }
    const Vector3 body = body_position();
    const float yaw = g_physics.render_rotation*DEG2RAD;
    return {body.x + 0.5f*std::sin(yaw), body.y + 1.3f, body.z + 0.5f*std::cos(yaw)};
}
