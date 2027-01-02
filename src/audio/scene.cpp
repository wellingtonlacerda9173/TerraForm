#include "audio/scene.h"

#include "campaign/campaign.h"
#include "camera.h"
#include "creatures.h"
#include "game_state.h"
#include "interiors.h"
#include "modules_building.h"
#include "player_physics.h"
#include "player_visual.h"
#include "save_data.h"
#include "session_state.h"
#include "sky.h"
#include "terrain_surface.h"
#include "ui/hud.h"
#include "vegetation.h"
#include "vehicle/rover.h"
#include "weather.h"
#include "world.h"

#include <algorithm>
#include <cmath>

extern bool g_show_build_menu;
extern MiniMapRuntime g_minimap;

namespace audio {

namespace {

constexpr float kDegrees = 0.01745329252f;
constexpr int kProbesPerFrame = 6, kProbes = 192;       // a volta inteira leva meio segundo a 60 quadros
constexpr float kProbeRange = 30.0f;

// Agua e lava por perto: poucos pontos por quadro, em espiral do jogador para fora.
struct Nearby {
    Source best, turn;
    float turn_distance = 1e9f;
};
struct Search {
    int next = 0;
    Nearby water, lava;
    int wet = 0;                                        // pontos com agua nesta volta
    float flow = 0.0f;
};
Search s_search;
SESSION_STATE(s_search);

void consider(Nearby& kind, const Ear& ear, float x, float y, float z) {
    const float d = std::hypot(x - ear.x, z - ear.z);
    if (d >= kind.turn_distance) return;
    kind.turn_distance = d;
    kind.turn = {x, y, z, true};
}

void look_around(const World& world, const Ear& ear) {
    for (int i = 0; i < kProbesPerFrame; ++i) {
        const float part = ((float)s_search.next + 0.5f)/(float)kProbes, turn = 2.39996323f*(float)s_search.next;
        const float away = kProbeRange*std::sqrt(part), x = ear.x + away*std::cos(turn), z = ear.z + away*std::sin(turn);
        const Block block = surface_block_at(world, world_to_tile(x), world_to_tile(z));
        if (block == Block::Water) {
            consider(s_search.water, ear, x, terrain_surface_y(world, x, z), z);
            ++s_search.wet;
        }
        if (block == Block::Lava) consider(s_search.lava, ear, x, terrain_surface_y(world, x, z), z);
        if (++s_search.next < kProbes) continue;
        s_search.next = 0;
        // Um rio e' um risco na paisagem; quem esta' na beira de um lago tem agua em metade da volta.
        s_search.flow = std::clamp((0.34f - (float)s_search.wet/(float)kProbes)/0.16f, 0.0f, 1.0f);
        s_search.wet = 0;
        for (Nearby* kind : {&s_search.water, &s_search.lava}) *kind = {kind->turn, {}, 1e9f};
    }
}

Ground ground_under(const World& world, float x, float z, bool in_base) {
    if (in_base) return Ground::Metal;
    if (g_physics.terrain == TerrainPhysicsType::Water || g_physics.in_water) return Ground::Water;
    const Block top = stack_top_block_at(world, world_to_tile(x), world_to_tile(z));
    switch (top) {
        case Block::Ice: case Block::Snow: return Ground::Ice;
        case Block::Stone: case Block::Coal: case Block::Iron: case Block::Copper: case Block::Crystal: return Ground::Rock;
        case Block::Metal: case Block::LandingPad: case Block::BuildSlot: case Block::BaseFloor: case Block::DomeFrame: case Block::RocketHull: return Ground::Metal;
        default: break;
    }
    return vegetation::growth_at(vegetation::growth(), x, z) > 0.45f ? Ground::Grass : Ground::Sand;
}

Source nearest_machine(const Ear& ear) {
    Source best;
    float closest = 20.0f;
    const auto consider = [&](float x, float z) {
        const float d = std::hypot(x - ear.x, z - ear.z);
        if (d >= closest) return;
        closest = d;
        best = {x, ear.y, z, true};
    };
    for (const Module& m : g_modules)
        if (m.status == ModuleStatus::Active && m.type != Block::SolarPanel) consider((float)m.x, (float)m.y);
    // Farol aceso e usina ligada zumbem como qualquer maquina.
    const auto humming = [&](campaign::Site s, bool on) {
        if (const campaign::SitePos at = campaign::site(s); on && at.valid()) consider((float)at.x, (float)at.z);
    };
    for (int i = 0; i < 3; ++i) humming((campaign::Site)((int)campaign::Site::Lighthouse1 + i), campaign::progress().beacon[(size_t)i] > 0.0f);
    humming(campaign::Site::Seeder, campaign::has(campaign::kPlantOn));
    return best;
}

// ============= Cada parte da cena =============
void read_ear(Scene& s, Vec2 at) {
    const float yaw = g_camera.yaw*kDegrees;
    s.atmosphere = std::clamp(g_atmosphere/100.0f, 0.0f, 1.0f);
    s.in_base = interior_at(at.x, at.y) >= 0;
    s.submerged = g_physics.submerged;
    s.ear = {at.x, get_player_render_y(), at.y, std::cos(yaw), -std::sin(yaw), s.in_base, s.submerged, s.atmosphere};
}

void read_story(Scene& s, Vec2 at) {
    const vegetation::Growth& growth = vegetation::growth();
    s.life = growth.any() ? std::clamp(vegetation::growth_at(growth, at.x, at.y), 0.0f, 1.0f) : 0.0f;
    s.alive = growth.any() || campaign::has(campaign::kLakeThawed);
    for (int i = 0; i < 3; ++i) s.posts += campaign::post_lit(i);
}

void read_weather(Scene& s) {
    const WeatherNow& weather = weather_now();
    s.wind = weather.wind;
    s.storm = weather.storm;
    s.rain = weather.rain;
    if (weather.kind == Weather::DustStorm && weather.gap > 0.0f) s.storm_near = std::clamp(1.0f - weather.gap/700.0f, 0.0f, 1.0f);
}

void read_body(Scene& s, const World& world, Vec2 at) {
    s.driving = rover::driving();
    s.on_foot = !s.driving;
    s.rover_speed = rover::speed();
    s.rover_battery = rover::state().battery/100.0f;

    s.on_ground = g_player.on_ground || g_physics.in_water;
    s.ground = ground_under(world, at.x, at.y, s.in_base);
    s.planted = {player_visual_planted(0), player_visual_planted(1)};
    s.run = player_visual_run();
    s.fall_speed = std::max(0.0f, -g_player.vel_y);
    s.jet = g_player.jetpack_active || g_player.landing_assist_active;
    s.digging = g_player.is_mining;
    s.oxygen = std::clamp(g_player_oxygen/100.0f, 0.0f, 1.0f);
    s.health = std::clamp((float)g_player.hp/100.0f, 0.0f, 1.0f);
}

void read_fight(Scene& s, Vec2 at) {
    const BossStage stage = boss_state().stage;
    s.boss = stage == BossStage::Entering || stage == BossStage::Fighting || stage == BossStage::Changing;
    const campaign::Step* step = campaign::current_step();
    const bool holding = step && step->kind == campaign::StepKind::Defend;
    for (const Creature& c : g_creatures) {
        if (c.gone || !(c.state == Creature::State::Chasing || c.hunting)) continue;
        const float d = std::hypot(c.x - at.x, c.z - at.y);
        s.threat += threat_of((int)c.type, d);
        if (holding && c.mission) s.threat = std::max(s.threat, 1.0f);
        if (c.type == EnemyType::Alpha && c.mission && d < 45.0f) s.boss = true;    // o Alfa das ruinas
    }
}

void read_surroundings(Scene& s, const World& world) {
    look_around(world, s.ear);
    s.water = s_search.water.best;
    s.lava = s_search.lava.best;
    s.flow = s_search.flow;
    if (!s.in_base) s.machine = nearest_machine(s.ear);
    if (campaign::progress().eruption <= 0.0f) return;
    const campaign::SitePos peak = campaign::site(campaign::Site::Volcano);
    s.volcano = {(float)peak.x, s.ear.y, (float)peak.z, peak.valid()};
}

}  // namespace

float threat_of(int enemy_type, float distance) {
    constexpr float kWeight[] = {0.34f, 0.7f, 1.0f, 2.0f, 2.0f};
    return kWeight[std::clamp(enemy_type, 0, 4)]*std::clamp((34.0f - distance)/12.0f, 0.0f, 1.0f);
}

Scene read_scene() {
    Scene s;
    s.title = g_state == GameState::Menu || !g_world;
    s.dead = g_state == GameState::Dead;
    s.paused = g_state == GameState::Paused || g_state == GameState::Settings;
    if (s.title) return s;

    const Vec2 at = get_player_render_pos();
    read_ear(s, at);
    s.night = sky_sun_height(g_day_time/kDayLength) < -0.05f;
    s.panel = g_show_build_menu || g_minimap.world_map_open;
    s.choosing = ui::campanha_escolhendo();
    read_story(s, at);
    read_weather(s);
    read_body(s, *g_world, at);
    read_fight(s, at);
    read_surroundings(s, *g_world);
    return s;
}

Moment moment_of(const Scene& scene, bool speaking) {
    Moment m;
    m.title = scene.title;
    m.dead = scene.dead;
    m.paused = scene.paused;
    m.in_base = scene.in_base;
    m.night = scene.night;
    m.alive = scene.alive;
    m.boss = scene.boss;
    m.threat = scene.threat;
    m.speaking = speaking;
    return m;
}

}  // namespace audio
