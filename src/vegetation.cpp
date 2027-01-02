#include "vegetation.h"

#include "campaign/campaign.h"
#include "interiors.h"
#include "modules_building.h"
#include "player_physics.h"
#include "save_data.h"
#include "session_state.h"
#include "weather.h"
#include "world.h"

#include <algorithm>
#include <cmath>
#include <optional>

extern int g_base_x, g_base_y;

namespace vegetation {
namespace {

// Do nada ao campo formado, com o planeta virando de uma vez: devagar o bastante para se ver crescer.
constexpr float kFullGrowthSeconds = 120.0f;

struct Spread { Vec2 center{}; float radius = 0.0f, seconds = 0.0f, age = 0.0f; };

struct State {
    std::optional<unsigned long long> world;
    std::array<Spread, kMaxPatches> spreads{};
    std::array<std::optional<bool>, kMaxPatches> beacons{};       // como cada farol estava na ultima chamada
    std::optional<float> held;
    Growth growth;
};
State s_state;
SESSION_STATE(s_state);

float planet_target() { return s_state.held ? *s_state.held : target_for(g_phase, g_temperature, g_atmosphere); }

Patch patch_of(const Spread& spread) {
    if (spread.radius <= 0.0f) return {};
    const float t = spread.seconds > 0.0f ? clamp01(spread.age/spread.seconds) : 1.0f;
    // Arranca depressa e assenta: a metade de dentro ja' esta' formada quando a borda ainda brota.
    return {spread.center.x, spread.center.y, spread.radius*(1.0f - (1.0f - t)*(1.0f - t)), std::max(0.5f*spread.radius, 1.0f)};
}

// Verdadeiro se o mundo acabou de mudar: nada do anterior vale.
bool follow_world() {
    if (!g_world || s_state.world == g_world->identity.number) return false;
    s_state = {};
    s_state.world = g_world->identity.number;
    s_state.growth.planet = planet_target();
    return true;
}

}  // namespace

bool Growth::any() const {
    return planet > 0.0f || std::any_of(patches.begin(), patches.end(), [](const Patch& p) { return p.front > 0.0f; });
}

// A cena desenha antes do primeiro update(): sem seguir o mundo aqui, o quadro sairia com a mata do anterior.
const Growth& growth() {
    follow_world();
    return s_state.growth;
}

float growth_at(const Growth& growth, float x, float z) {
    float here = growth.planet;
    for (const Patch& p : growth.patches)
        if (p.front > 0.0f) here = std::max(here, clamp01((p.front - std::hypot(x - p.x, z - p.z))/p.band));
    return here;
}

float target_for(TerraPhase phase, float temperature, float atmosphere) {
    if (phase == TerraPhase::Terraformed) return 0.76f + 0.12f*clamp01((temperature - 22.0f)/6.0f) + 0.12f*clamp01((atmosphere - 80.0f)/15.0f);
    if (phase == TerraPhase::Habitable) return 0.10f + 0.30f*clamp01((temperature - 15.0f)/7.0f) + 0.30f*clamp01((atmosphere - 60.0f)/20.0f);
    return 0.0f;
}

void spread_from(int patch, Vec2 center, float radius, float seconds, float elapsed) {
    if (patch < 0 || patch >= kMaxPatches) return;
    follow_world();
    s_state.spreads[(size_t)patch] = {center, std::max(radius, 0.0f), std::max(seconds, 0.0f), std::max(elapsed, 0.0f)};
    s_state.growth.patches[(size_t)patch] = patch_of(s_state.spreads[(size_t)patch]);
}

void clear_patch(int patch) { spread_from(patch, {}, 0.0f, 0.0f); }

void beacon(int index, Vec2 at, bool lit) {
    if (index < 0 || index >= kMaxPatches) return;
    follow_world();
    std::optional<bool>& known = s_state.beacons[(size_t)index];
    if (known == lit) return;
    if (lit) spread_from(index, at, kBeaconRadius, kBeaconSeconds, known ? 0.0f : kBeaconSeconds);
    else if (known) clear_patch(index);
    known = lit;
}

void hold_planet(float amount) {
    follow_world();
    s_state.held = clamp01(amount);
    s_state.growth.planet = *s_state.held;
}

void update(float dt) {
    follow_world();
    Growth& growth = s_state.growth;
    const float target = planet_target(), step = dt/kFullGrowthSeconds;
    growth.planet += std::clamp(target - growth.planet, -step, step);
    for (size_t i = 0; i < growth.patches.size(); ++i) {
        s_state.spreads[i].age += dt;
        growth.patches[i] = patch_of(s_state.spreads[i]);
    }
    growth.wind = weather_now().wind;
    growth.heading = weather_now().heading;
    const Vec2 at = get_player_render_pos();
    growth.walker = {at.x, get_player_render_y(), at.y};
}

namespace {

// Raio livre em volta de cada lugar da campanha: o objeto, com o que ele tem na frente e atras.
float site_clearing(campaign::Site site) {
    using campaign::Site;
    switch (site) {
        case Site::Lander: case Site::Cargo: return 4.0f;
        case Site::Aurora: return 9.5f;
        case Site::Supplies: case Site::Weapon: case Site::AuroraCrate: case Site::Panel: case Site::Volcano: return 1.8f;
        case Site::Post1: case Site::Post2: case Site::Post3: return 1.2f;
        case Site::Peak: return 3.0f;
        case Site::Vesper: return 11.0f;
        case Site::VesperLab: return 2.5f;
        case Site::Fissure1: case Site::Fissure2: case Site::Fissure3: return 5.5f;
        case Site::Ruins: return 16.0f;
        case Site::Obelisk1: case Site::Obelisk2: case Site::Obelisk3: return 2.2f;
        case Site::Lighthouse1: case Site::Lighthouse2: case Site::Lighthouse3: return 5.0f;
        case Site::Nest: return 14.0f;
        case Site::Seeder: return 20.0f;
        default: return 0.0f;                   // so' um ponto do terreno, ou dentro do patio
    }
}

}  // namespace

std::vector<terrain::KeepClear> keep_clear() {
    std::vector<terrain::KeepClear> zones;
    const float x = (float)g_base_x, z = (float)g_base_y;
    zones.push_back({x, z, x, z, 46.0f});       // patio planificado, com as vagas dos modulos
    // Diante de cada porta, uma faixa que sai do patio na direcao de quem deixa a base.
    for (int i = 0; i < kInteriorCount; ++i) {
        const InteriorDef& room = kInteriors[i];
        if (room.door_facing_deg <= -900.0f) continue;
        const float turn = room.door_facing_deg*kPi/180.0f, door_x = x + (float)room.door_dx, door_z = z + (float)room.door_dz;
        const float out_x = door_x + std::sin(turn)*24.0f, out_z = door_z + std::cos(turn)*24.0f;
        zones.push_back({std::min(door_x, out_x), std::min(door_z, out_z), std::max(door_x, out_x), std::max(door_z, out_z), 3.5f});
    }
    int cx = 0, cz = 0;
    interior_district_center(cx, cz);
    zones.push_back({(float)cx - 45.0f, (float)cz - 40.0f, (float)cx + 45.0f, (float)cz + 40.0f, 4.0f});
    int spawn_x = 0, spawn_z = 0;
    base_spawn_tile(spawn_x, spawn_z);
    zones.push_back({(float)spawn_x, (float)spawn_z, (float)spawn_x + 10.0f, (float)spawn_z + 14.0f, 6.0f});    // rover: a vaga e a saida dela
    for (int i = 0; i < campaign::kSiteCount; ++i) {
        const campaign::SitePos at = campaign::site((campaign::Site)i);
        const float clear = site_clearing((campaign::Site)i);
        if (at.valid() && clear > 0.0f) zones.push_back({(float)at.x, (float)at.z, (float)at.x, (float)at.z, clear});
    }
    for (const Vec2& petal : campaign::arena_stones()) zones.push_back({petal.x, petal.y, petal.x, petal.y, 3.2f});
    return zones;
}

}  // namespace vegetation
