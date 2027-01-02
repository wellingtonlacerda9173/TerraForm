// O que as missoes mudam no planeta: o chao dos lugares novos, a detonacao das fendas e o ceu que vem dela, a
// tempestade das ruinas, o scanner e a ordem dos obeliscos.

#include "audio.h"
#include "camera.h"
#include "campaign/campaign_act3.h"
#include "campaign/campaign_act4.h"
#include "campaign/campaign_state.h"
#include "campaign/helena.h"
#include "creatures.h"
#include "game_clock.h"
#include "game_state.h"
#include "lighting.h"
#include "math_core.h"
#include "player_physics.h"
#include "raymath.h"
#include "render_primitives.h"
#include "terrain/lava_fx.h"
#include "terrain_surface.h"
#include "ui/hud.h"
#include "weather.h"
#include "world.h"

#include <algorithm>
#include <cmath>

extern int g_base_x, g_base_y;
extern float g_player_oxygen, g_oxygen;
extern float g_atmosphere, g_co2_level;

namespace campaign {
namespace {

constexpr float kFirstBlast = 1.2f, kBlastGap = 2.4f;
constexpr float kSkyFrom = 3.0f, kSkySeconds = 60.0f;       // regra do projeto: o planeta muda em ~60 s, 'a vista
constexpr float kAirGain = 42.0f, kCo2Gain = 16.0f;         // pontos somados durante a mudanca
constexpr float kAirGoal = 48.0f;
// Quem muda o planeta e' a historia: as fabricas do jogador nao passam disto ate' a usina ligar. O Grande Degelo precisa
// do gelo, e a mudanca da missao 13, de um planeta ainda frio. Cada farol aceso sobe o teto.
constexpr float kAirCap = 60.0f, kCo2Cap = 40.0f;
constexpr float kScanSeconds = 25.0f;
constexpr float kPlumeReach = 1700.0f;

Site fissure(int i) { return (Site)((int)Site::Fissure1 + i); }
float distance_to(SitePos at) { return std::hypot(at.x - g_player.pos.x, at.z - g_player.pos.y); }
float blast_time(int i) { return kFirstBlast + kBlastGap * (float)i; }

}  // namespace

// ============================================================================ chao

// Plano ate' `flat` metros do ponto, na altura do lugar, e volta ao relevo de antes em `reach`.
void level_ground(SitePos at, float behind, float flat, float reach) {
    if (!at.valid()) return;
    World& world = *g_world;
    const float length = std::max(1.0f, std::hypot((float)(g_base_x - at.x), (float)(g_base_y - at.z)));
    const int cx = at.x - (int)std::lround((g_base_x - at.x) / length * behind), cz = at.z - (int)std::lround((g_base_y - at.z) / length * behind);
    const int floor = world.height_at(at.x, at.z), r = (int)std::ceil(reach);
    for (int dz = -r; dz <= r; ++dz)
        for (int dx = -r; dx <= r; ++dx) {
            const int x = cx + dx, z = cz + dz;
            const float d = std::hypot((float)dx, (float)dz);
            if (d >= reach || !world.in_bounds(x, z) || world.stack_height_at(x, z) > 0) continue;
            const Block ground = world.get_ground(x, z);
            if (ground == Block::Water || ground == Block::Lava) continue;
            const float keep = smoothstep01(flat, reach, d);
            const int height = world.height_at(x, z), level = (int)std::lround(Lerp((float)floor, (float)height, keep));
            if (level != height) world.set_height(x, z, (int16_t)level);
            if (d < flat + 1.0f && !is_module(world.get(x, z)) && get_block_height(world.get(x, z)) > 0.0f) world.set(x, z, Block::Air);
        }
}

namespace {

// ============================================================================ detonacao

void blast(int i) {
    const SitePos at = site(fissure(i));
    const float x = (float)at.x, z = (float)at.z;
    creatures_explosion(x, terrain_surface_y(*g_world, x, z) + 0.5f, z, 22.0f, 200);
}

void update_burst(float dt) {
    if (!has(kChargesBlown)) return;
    if (g_progress.burst >= kSkyFrom + kSkySeconds) weather_allow_wild(true);
    if (g_progress.burst >= kBurstSeconds) return;
    const float before = g_progress.burst, now = before + dt;
    g_progress.burst = now;
    const auto crossed = [&](float t) { return before < t && now >= t; };
    for (int i = 0; i < 3; ++i) {
        if (crossed(blast_time(i))) blast(i);
        // O tranco chega pelo chao, e o som logo depois.
        const SitePos at = site(fissure(i));
        const float away = distance_to(at);
        if (crossed(blast_time(i) + 0.25f)) camera_shake_add(std::clamp(1.0f - away / 1800.0f, 0.35f, 0.9f));
        if (!crossed(blast_time(i) + std::min(away / 340.0f, 2.2f))) continue;
        const Vec2 from = heard_from((float)at.x, (float)at.z);
        sound_from(from.x, from.y, WorldSound::Explosion);
    }
    if (now > kSkyFrom && before < kSkyFrom + kSkySeconds) {
        if (g_atmosphere < kAirGoal) g_atmosphere = std::min(kAirGoal, g_atmosphere + kAirGain * dt / kSkySeconds);
        g_co2_level = std::min(100.0f, g_co2_level + kCo2Gain * dt / kSkySeconds);
    }
    if (crossed(24.0f)) weather_request(Weather::Wind, 35.0f);
}

// O que ja' estava acima do teto fica onde esta'; so' nao sobe mais.
void hold_the_planet() {
    const auto hold = [](float& value, float& cap, float limit) {
        value = std::min(value, std::max(limit, cap));
        cap = value;
    };
    if (g_run.air_cap <= 0.0f) {
        g_run.air_cap = g_atmosphere;
        g_run.co2_cap = g_co2_level;
    }
    const float lit = (float)beacons_lit();
    hold(g_atmosphere, g_run.air_cap, kAirCap + kAirPerBeacon * lit);
    hold(g_co2_level, g_run.co2_cap, kCo2Cap + kCo2PerBeacon * lit);
}

float hash01(int a, int b) {
    const float h = std::sin((float)a * 12.9898f + (float)b * 78.233f) * 43758.5453f;
    return h - std::floor(h);
}

// Coluna da explosao: sobe depressa, abre em cima e se desfaz em menos de um minuto. Tudo sai do tempo
// desde a detonacao, sem particula guardada.
void add_column(std::vector<terrain::Puff>& puffs, Vector3 at, float t, int salt) {
    constexpr int kPuffs = 64;
    if (t <= 0.0f) return;
    const float fade = 1.0f - smoothstep01(34.0f, 58.0f, t);
    if (fade <= 0.0f) return;
    for (int i = 0; i < kPuffs; ++i) {
        const float born = 11.0f * std::pow((float)i / (float)kPuffs, 1.25f), age = t - born;
        if (age <= 0.0f) continue;
        const float h = hash01(i, salt), a = 2.0f * kPi * hash01(i, salt + 7);
        const float rise = 430.0f * (0.25f + 0.75f * (1.0f - (float)i / (float)kPuffs * (0.6f + 0.4f * h))) * (1.0f - std::exp(-age / 5.0f));
        const float spread = (5.0f + 0.13f * rise) * std::sqrt(h);
        terrain::Puff puff{};
        puff.at = {at.x + std::cos(a) * spread + 0.9f * age, at.y + 1.0f + rise, at.z + std::sin(a) * spread + 0.35f * age};
        puff.size = 12.0f + 0.13f * rise + 0.40f * age;
        puff.turn = 6.28f * h + 0.04f * age;
        puff.grey = 0.30f + 0.34f * smoothstep01(0.0f, 22.0f, age);
        puff.alpha = 0.88f * smoothstep01(0.0f, 0.6f, age) * fade;
        puffs.push_back(puff);
    }
}

// A bola de fogo: sobe acima do morro, porque a fenda pode estar atras dele para quem olha da base.
void add_fireball(std::vector<terrain::Puff>& puffs, Vector3 at, float t, int salt) {
    constexpr int kPuffs = 36;
    constexpr float kLife = 4.5f;
    if (t <= 0.0f || t >= kLife) return;
    for (int i = 0; i < kPuffs; ++i) {
        const float h = hash01(i, salt + 3), a = 2.0f * kPi * hash01(i, salt + 9), up = std::sqrt(((float)i + 0.5f) / (float)kPuffs);
        const float open = 1.0f - std::exp(-t / 0.8f), spread = (16.0f + 70.0f * up) * open * std::sqrt(h);
        terrain::Puff puff{};
        puff.at = {at.x + std::cos(a) * spread, at.y + 4.0f + 330.0f * up * open, at.z + std::sin(a) * spread};
        puff.size = 18.0f + 46.0f * open * (0.6f + 0.6f * h);
        puff.turn = 6.28f * h + 0.3f * t;
        puff.fire = std::max(0.02f, 1.0f - t / kLife - 0.25f * h);
        puff.alpha = 0.95f * smoothstep01(0.0f, 0.12f, t) * (1.0f - smoothstep01(0.45f * kLife, kLife, t));
        puffs.push_back(puff);
    }
}

// Depois dela a fenda sopra vapor para sempre.
void add_fumarole(std::vector<terrain::Puff>& puffs, Vector3 at, float level, int salt) {
    constexpr int kPuffs = 30;
    const float time = (float)game_time();
    for (int i = 0; i < kPuffs; ++i) {
        const float t = std::fmod(time * 0.050f + (float)i / (float)kPuffs + hash01(salt, 3), 1.0f), drift = t * t * 15.0f;
        const float sway = std::sin(time * 0.35f + 5.0f * t + (float)salt) * (0.3f + 1.6f * t);
        terrain::Puff puff{};
        puff.at = {at.x + drift + sway, at.y + 0.5f + 40.0f * t, at.z + 0.35f * drift + 0.6f * sway};
        puff.size = 0.9f + 7.0f * t;
        puff.turn = (float)i * 1.7f + 0.5f * t;
        puff.grey = 0.72f;
        puff.alpha = 0.34f * level * smoothstep01(0.0f, 0.10f, t) * (1.0f - smoothstep01(0.40f, 1.0f, t));
        puffs.push_back(puff);
    }
}

Texture2D s_puff{};                         // recurso da placa: nao e' estado de sessao

void draw_plumes() {
    if (!has(kChargesBlown)) return;
    const Vector3 eye{g_camera.position.x, g_camera.position.y, g_camera.position.z};
    std::vector<terrain::Puff> puffs;
    for (int i = 0; i < 3; ++i) {
        const SitePos at = site(fissure(i));
        const float x = (float)at.x, z = (float)at.z;
        if (std::hypot(x - eye.x, z - eye.z) > kPlumeReach) continue;
        const Vector3 foot{x, terrain_surface_y(*g_world, x, z), z};
        if (!gfx::visible({foot.x, foot.y + 210.0f, foot.z}, 330.0f)) continue;
        const float t = g_progress.burst - blast_time(i);
        add_column(puffs, foot, g_progress.burst < kBurstSeconds ? t : 1000.0f, i * 17 + 1);
        add_fumarole(puffs, foot, smoothstep01(8.0f, 30.0f, t), i);
        if (t <= 0.0f || t > 9.0f) continue;
        add_fireball(puffs, foot, t, i * 17 + 1);
        const float flash = std::exp(-1.1f * t), ember = std::exp(-0.45f * t);
        gfx::begin_glow();
        // A nevoa apaga quase todo o brilho a um quilometro: em camadas ele ainda chega.
        const int layers = std::clamp((int)(Vector3Distance(foot, eye) / 180.0f), 1, 7);
        for (int n = 0; n < layers; ++n) {
            render_glow_disc_3d({foot.x, foot.y + 90.0f, foot.z}, 110.0f + 210.0f * flash, 1.0f, 0.72f, 0.38f, 0.95f * flash, 32);
            render_glow_disc_3d({foot.x, foot.y + 30.0f + 26.0f * t, foot.z}, 62.0f, 1.0f, 0.46f, 0.16f, 0.75f * ember, 24);
        }
        // Pedras em brasa, em arco.
        for (int k = 0; k < 26; ++k) {
            const float a = 2.0f * kPi * hash01(k, i + 40), out = 8.0f + 26.0f * hash01(k, i + 41), up = 48.0f + 62.0f * hash01(k, i + 42);
            const float y = up * t - 0.5f * 14.0f * t * t;
            if (y <= 0.0f) continue;
            for (int n = 0; n < layers; ++n) render_glow_disc_3d({foot.x + std::cos(a) * out * t, foot.y + y, foot.z + std::sin(a) * out * t}, 4.5f, 1.0f, 0.56f, 0.20f, 0.95f * ember, 8);
        }
        gfx::end_glow();
    }
    terrain::draw_puffs(puff_texture(), puffs, eye);
}

// ============================================================================ tempestade, scanner, posto

bool storm_step(const Step* step) { return step && (step->by_scanner || step->ordered); }

const char* heading_name(float dx, float dz) {
    static const char* kNames[] = {"leste", "sudeste", "sul", "sudoeste", "oeste", "noroeste", "norte", "nordeste"};
    return kNames[((int)std::lround(std::atan2(dz, dx) / (kPi / 4.0f)) + 8) % 8];
}

void update_scan(const Step* step, float dt) {
    if (!step || !step->by_scanner) return;
    if (g_run.scan_left > 0.0f) {
        g_run.scan_left -= dt;
        if (g_run.scan_left <= 0.0f) refresh_map();
        return;
    }
    constexpr float kHint = 90.0f;
    if (std::floor(g_progress.timer / kHint) != std::floor((g_progress.timer + dt) / kHint))
        say({{Voice::Lia, "Andar às cegas não ajuda. O scanner aponta o sinal: {scanner}."}});
}

// Os tanques do posto enchem o traje: a viagem de volta nunca comeca sem ar.
void breathe_at_post(float dt) {
    if (g_progress.mission < 5 && story()) return;
    if (distance_to(site(Site::Vesper)) <= 11.0f) fill_suit(dt, "Os tanques do posto enchem o seu traje.");
}

constexpr int kOrders[6][3] = {{0, 1, 2}, {1, 2, 0}, {2, 0, 1}, {0, 2, 1}, {2, 1, 0}, {1, 0, 2}};
uint32_t ruins_dice() { return ((g_world ? g_world->seed : 0u) * 2654435761u + 77u) >> 12; }

}  // namespace

void fill_suit(float dt, const char* notice) {
    constexpr float kPerSecond = 10.0f, kTell = 80.0f;
    if (g_player_oxygen >= 100.0f || g_player_oxygen <= 0.0f) return;
    if (g_player_oxygen < kTell && g_player_oxygen + kPerSecond * dt >= kTell) ui::avisar(notice);
    g_player_oxygen = g_oxygen = std::min(100.0f, g_player_oxygen + kPerSecond * dt);
}

Texture2D puff_texture() {
    if (!s_puff.id) s_puff = terrain::make_puff();
    return s_puff;
}

void prepare_ground() {
    if (has(kGroundReady) || !site(Site::Vesper).valid()) return;
    level_ground(site(Site::Peak), 0.0f, 3.0f, 13.0f);
    level_ground(site(Site::Vesper), 4.0f, 11.0f, 23.0f);
    level_ground(site(Site::Ruins), 0.0f, 12.0f, 28.0f);
    g_progress.flags |= kGroundReady;
}

void detonate() {
    g_progress.flags |= kChargesBlown;
    g_progress.burst = 0.0f;
}

void start_boss_calm() {
    g_progress.flags |= kRuinsOpen;
    weather_request(Weather::Calm, 0.0f);
}

int obelisk_symbol(int obelisk) { return kOrders[ruins_dice() % 6][obelisk]; }
int mural_symbol(int place) { return kOrders[ruins_dice() / 6 % 6][place]; }

Site next_obelisk() {
    int lit = 0;
    for (int i = 0; i < 3; ++i) lit += site_used((Site)((int)Site::Obelisk1 + i));
    for (int i = 0; i < 3 && lit < 3; ++i)
        if (obelisk_symbol(i) == mural_symbol(lit)) return (Site)((int)Site::Obelisk1 + i);
    return Site::None;
}

bool scanner_answer() {
    const Step* step = current_step();
    if (!step || !step->by_scanner) return false;
    const SitePos at = site(step->site);
    const float dx = at.x - g_player.pos.x, dz = at.z - g_player.pos.y;
    const int meters = (int)std::lround(std::hypot(dx, dz) / 10.0f) * 10;
    ui::avisar("Scanner: três tons a " + std::to_string(meters) + " m, " + heading_name(dx, dz) + ".");
    g_run.scan_left = kScanSeconds;
    refresh_map();
    return true;
}

void update_world_events(float dt) {
    if (!g_world || !site(Site::Panel).valid()) return;
    const Step* step = current_step();
    update_burst(dt);
    if (story() && !has(kPlantOn)) hold_the_planet();
    if (storm_step(step)) weather_request(Weather::DustStorm, 20.0f);
    update_scan(step, dt);
    breathe_at_post(dt);
    const bool open = has(kHasSeed) || (has(kRuinsOpen) && step && step->kind == StepKind::Interact && step->site == Site::Ruins);
    g_run.altar = std::clamp(g_run.altar + (open ? dt : -dt) / 1.6f, 0.0f, 1.0f);
    helena_update(dt);
}

void world_events_unload() {
    if (s_puff.id) UnloadTexture(s_puff);
    s_puff = {};
}

void draw_world_events(gfx::Pass pass) {
    helena_draw(pass);
    draw_act_three(pass);
    draw_act_four(pass);
    if (pass == gfx::Pass::Transparent) draw_plumes();
}

void world_event_lights(std::vector<Light2D>& out) {
    if (!g_world || !site(Site::Panel).valid()) return;
    // `right` e `front` como em campaign_props.cpp; a frente do lugar da' para a base.
    const auto lamp = [&](Site s, float right, float up, float front, float radius, float level, float r, float g, float b) {
        const SitePos at = site(s);
        if (!at.valid() || distance_to(at) > 140.0f) return;
        const float yaw = std::atan2((float)(g_base_x - at.x), (float)(g_base_y - at.z)), sn = std::sin(yaw), cs = std::cos(yaw);
        const float x = (float)at.x + right * cs + front * sn, z = (float)at.z - right * sn + front * cs;
        out.push_back({x, z, terrain_surface_y(*g_world, x, z) + up, radius, level, r, g, b, false, 0.0f});
    };
    lamp(Site::Peak, 0.0f, 1.5f, 1.2f, 5.0f, 0.35f, 1.0f, 0.62f, 0.25f);
    const bool lived_in = !has(kHelenaHome);
    lamp(Site::Vesper, 0.0f, 2.6f, -0.8f, lived_in ? 12.0f : 6.0f, lived_in ? 0.85f : 0.30f, 1.0f, 0.84f, 0.62f);
    if (!has(kLabData)) lamp(Site::VesperLab, 0.2f, 1.7f, 0.5f, 5.0f, 0.45f, 0.70f, 0.95f, 0.90f);
    if (has(kChargesBlown))
        for (int i = 0; i < 3; ++i) lamp(fissure(i), 0.0f, 1.0f, -1.6f, 11.0f, 0.75f, 1.0f, 0.45f, 0.16f);
    for (int i = 0; i < 3; ++i) {
        const Site s = (Site)((int)Site::Obelisk1 + i);
        const bool lit = has(kRuinsOpen) || (story() && g_progress.mission == 7 && site_used(s));
        lamp(s, 0.0f, 2.1f, 1.4f, lit ? 10.0f : 5.0f, lit ? 0.80f : 0.32f, 0.40f, 1.0f, 0.82f);
    }
    lamp(Site::Ruins, 0.0f, 1.9f, 0.0f, has(kHasSeed) ? 5.0f : 9.0f, has(kHasSeed) ? 0.3f : 0.7f, 0.45f, 1.0f, 0.70f);
    lamp(Site::Ruins, 0.0f, 1.8f, -6.2f, 7.0f, 0.50f, 0.40f, 1.0f, 0.82f);
}

}  // namespace campaign
