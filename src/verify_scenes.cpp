#include "verify_scenes.h"

#include "actions.h"
#include "camera.h"
#include "config_types.h"        // MiniMapRuntime
#include "creatures.h"
#include "game_state.h"
#include "input.h"
#include "interiors.h"
#include "inventory_crafting.h"
#include "math_core.h"
#include "modules_building.h"
#include "campaign/campaign.h"
#include "campaign/campaign_state.h"
#include "campaign/colony.h"
#include "campaign/death.h"
#include "player_physics.h"
#include "sky.h"
#include "ui/hud.h"
#include "ui/ui_theme.h"
#include "ui_menu.h"
#include "player_visual.h"
#include "terrain_surface.h"
#include "minimap.h"
#include "ui/map_screen.h"
#include "raylib_platform.h"     // GetScreenWidth/GetScreenHeight, codigos de tecla
#include "verify_creatures.h"
#include "verify_places.h"
#include "verify_ato2.h"
#include "verify_ato3.h"
#include "verify_ato4.h"
#include "verify_controle.h"
#include "verify_mira.h"
#include "verify_rover.h"
#include "verify_sweep.h"
#include "verify_voo.h"
#include "weather.h"
#include "verify_plants.h"
#include "verify_props.h"
#include "world.h"

#include <algorithm>
#include <cmath>
#include <cstring>

extern float g_day_time;
extern float g_player_oxygen;
extern float g_base_energy, g_base_water, g_base_oxygen, g_base_food;
extern float g_temperature, g_co2_level, g_atmosphere;
extern TerraPhase g_phase;
extern int g_base_x, g_base_y;
extern bool g_show_build_menu;
extern int g_build_menu_selection;
extern MiniMapRuntime g_minimap;
extern UnlockProgress g_unlocks;

namespace {

// ============= Montagem ======
// Fracao do dia: 0 = meia-noite, 0.25 = amanhecer, 0.5 = meio-dia, 0.75 = anoitecer.
void set_time_of_day(float phase) { g_day_time = kDayLength * phase; }

// Jogador parado em `spot`, de frente para `heading`, e a camera atras dele olhando para o mesmo lado.
void stage(Spot spot, float heading, float camera_pitch, float camera_distance) {
    g_player.rotation = heading;
    g_player.target_rotation = heading;
    teleport_player_to(spot.x, spot.z);
    g_camera.yaw = heading + 180.0f;
    g_camera.pitch = camera_pitch;
    g_camera.distance = camera_distance;
}

void stage(const Viewpoint& view, float camera_pitch, float camera_distance) {
    stage(view.stand, view.heading, camera_pitch, camera_distance);
}

// Gira so' a camera em volta do jogador: 0 = pelas costas, 180 = de frente para o rosto.
void orbit_camera(float degrees) { g_camera.yaw += degrees; }

Spot south_of_base(int tiles) { return {g_base_x, g_base_y + tiles}; }

constexpr float kNorth = 180.0f;   // olhando para a base a partir do sul

Spot offset_from_player(float forward, float right) {
    const float radians = g_player.rotation * (kPi / 180.0f);
    return {world_to_tile(g_player.pos.x + std::sin(radians) * forward - std::cos(radians) * right),
            world_to_tile(g_player.pos.y + std::cos(radians) * forward + std::sin(radians) * right)};
}

void install_module(Block type, size_t slot_index) {
    if (slot_index >= g_build_slots.size()) throw SceneError("a base tem menos vagas do que a cena usa");
    BuildSlotInfo& slot = g_build_slots[slot_index];
    slot.assigned_module = type;
    g_world->set(slot.x, slot.y, type);
    Module module;
    module.type = type;
    module.x = slot.x;
    module.y = slot.y;
    g_modules.push_back(module);
}

// Uma colonia em funcionamento: um modulo em cada vaga e reservas folgadas, para nao haver alerta.
void furnish_base() {
    const Block modules[] = {
        Block::SolarPanel, Block::WaterExtractor, Block::OxygenGenerator, Block::EnergyGenerator,
        Block::CO2Factory, Block::Habitat, Block::TerraformerBeacon, Block::SolarPanel,
        Block::Workshop, Block::EnergyGenerator, Block::Greenhouse, Block::Greenhouse, Block::Workshop,
    };
    size_t slot = 0;
    bool built[kBlockTypeCount] = {};
    for (const Block type : modules) {
        install_module(type, slot++);
        built[(int)type] = true;
    }
    // Direto no objetivo que falta: passar por todos abriria um "Objetivo concluido!" atras do outro.
    colony::restore((int)colony::Goal::AwakenPlanet, built, kBlockTypeCount);
    g_base_energy = 400.0f;
    g_base_water = 150.0f;
    g_base_oxygen = 150.0f;
    g_base_food = 150.0f;
}

void place_creature(EnemyType type, Spot spot, float heading) {
    Creature creature = make_creature(type, tile_center(spot.x), tile_center(spot.z));
    creature.yaw = (90.0f - heading) * (kPi / 180.0f);   // a criatura anda para (cos yaw, sin yaw)
    creature.wander_timer = 60.0f;                       // parada no lugar enquanto nao persegue
    g_creatures.push_back(creature);
}

void hold_pistol() { g_selected = Block::LaserPistol; }

void aim_mouse_at(const Vec3& point) {
    float x = 0.0f, y = 0.0f;
    if (world_to_screen(point, GetScreenWidth(), GetScreenHeight(), x, y)) simulate_mouse_position(x, y);
}

void aim_at_first_creature() {
    if (g_creatures.empty()) throw SceneError("a criatura da cena sumiu");
    const Creature& target = g_creatures.front();
    aim_mouse_at({target.x, target.y + 0.45f * enemy_archetype(target.type).scale, target.z});
}

const InteriorDef& interior_named(const char* name) {
    for (int i = 0; i < kInteriorCount; ++i) {
        if (std::strcmp(kInteriors[i].name, name) == 0) return kInteriors[i];
    }
    throw SceneError(std::string("ambiente interno inexistente: ") + name);
}

Spot inside_district(int x, int z) {
    int center_x = 0, center_z = 0;
    interior_district_center(center_x, center_z);
    return {center_x + x, center_z + z};
}

// ============= Base ======
void prepare_title() { g_state = GameState::Menu; }

void prepare_base_day() {
    furnish_base();
    set_time_of_day(0.5f);
    stage(south_of_base(50), kNorth, 14.0f, 7.0f);
}

void prepare_base_night() {
    prepare_base_day();
    set_time_of_day(1.0f);
}

void prepare_base_interior() {
    furnish_base();
    set_time_of_day(0.5f);
    stage(inside_district(0, 3), kNorth, 12.0f, 5.0f);   // logo atras fica o balcao
}

void prepare_greenhouse() {
    furnish_base();
    set_time_of_day(0.5f);
    const InteriorDef& greenhouse = interior_named("Estufa");
    stage(inside_district(greenhouse.spawn_x - 3, greenhouse.spawn_z), greenhouse.spawn_facing_deg, 14.0f, 4.5f);
}

// ============= Terreno ======
void prepare_mountain_day() {
    stage(find_mountain_view(), 6.0f, 5.5f);
    set_time_of_day(0.5f);
}

// O sol se poe no oeste (-x) e um pouco ao norte: sky_sun_direction(), sky.cpp.
constexpr float kSunsetHeading = -97.0f;

void prepare_mountain_sunset() {
    stage(find_mountain_view(kSunsetHeading, 25.0f), 6.0f, 5.5f);
    set_time_of_day(0.70f);
}

void prepare_lake() {
    stage(find_viewpoint(nearest_patch(Block::Water, 400), {10.0f, 40.0f}), 14.0f, 6.0f);
    set_time_of_day(0.5f);
}

void prepare_volcano() {
    stage(find_viewpoint(nearest_patch(Block::Lava, 100), {30.0f, 64.0f}), 8.0f, 6.0f);
    set_time_of_day(0.5f);
}

void prepare_sand() {
    stage(find_viewpoint(nearest_patch(Block::Sand, 3000), {0.0f, 60.0f, 4, Block::Sand}), 12.0f, 5.5f);
    set_time_of_day(0.5f);
}

void prepare_ores() {
    stage(find_viewpoint(richest_ore_outcrop(), {4.0f, 8.0f, 1}), 20.0f, 4.2f);
    set_time_of_day(0.5f);
}

void prepare_high_flight() {
    furnish_base();
    set_time_of_day(0.5f);
    const std::vector<Spot> lake = nearest_patch(Block::Water, 400);
    stage(south_of_base(50), heading_between(south_of_base(50), lake.front()), 22.0f, 7.0f);
    g_player.pos_y += 45.0f;
    g_player.on_ground = false;
    reset_player_physics_runtime(true);
}

// Parede do canion: o maior desnivel em poucos metros, visto da borda oposta.
void prepare_canyon() {
    stage(find_canyon_view(), 16.0f, 6.0f);
    set_time_of_day(0.42f);
}

void prepare_crater() {
    stage(find_crater_view(), 18.0f, 7.0f);
    set_time_of_day(0.36f);
}

// Um poco de 2 m e uma vala de 1 m cavados na planicie.
void dig(Spot spot, int dx, int dz, int units) {
    const int x = spot.x + dx, z = spot.z + dz;
    g_world->set_height(x, z, (int16_t)(g_world->height_at(x, z) - units));
}
void prepare_dug_hole() {
    const Spot spot = nearest_open_ground(south_of_base(60), 9);
    stage(spot, 0.0f, 30.0f, 5.5f);
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx) dig(offset_from_player(6.0f, 0.0f), dx, dz, 8);
    for (int dx = 2; dx <= 6; ++dx) dig(offset_from_player(6.0f, 0.0f), dx, 0, 4);
    set_time_of_day(0.40f);
}

void prepare_lake_shore() {
    const std::vector<Spot> lake = nearest_patch(Block::Water, 400);
    stage(find_viewpoint(lake, {4.0f, 40.0f, 1}), 24.0f, 4.0f);
    // Anda ate' a beira.
    for (int step = 0; step < 60; ++step) {
        const Spot ahead = offset_from_player(2.0f, 0.0f);
        if (g_world->get_ground(ahead.x, ahead.z) == Block::Water) break;
        const Spot next = offset_from_player(1.0f, 0.0f);
        stage(next, g_player.rotation, 24.0f, 4.0f);
    }
    set_time_of_day(0.45f);
}

// ============= Ceu ======
// Rumo (Viewpoint::heading) de um azimute do ceu: 0 = +x, a volta para +z.
float heading_of(float azimuth) { return 90.0f - azimuth * (180.0f / kPi); }

// Campo aberto com a camera baixa: dois tercos da imagem sao ceu.
void look_at_sky(float phase, float heading, float atmosphere = 0.0f) {
    stage(nearest_open_ground(south_of_base(60), 6), heading, -9.0f, 6.0f);
    set_time_of_day(phase);
    g_atmosphere = atmosphere;
}

void prepare_sky_morning() { look_at_sky(0.285f, 118.0f); }
void prepare_sky_noon() { look_at_sky(0.5f, 40.0f); }
void prepare_sky_sunset() { look_at_sky(0.738f, kSunsetHeading + 16.0f); }
void prepare_sky_sunset_earth() { look_at_sky(0.735f, kSunsetHeading + 16.0f, 100.0f); }
void prepare_sky_moons() { look_at_sky(1.0f, heading_of(0.5f * (sky_moon_state().az1 + sky_moon_state().az2))); }
void prepare_sky_stars() { look_at_sky(1.02f, kNorth); }
void prepare_sky_planet() { look_at_sky(0.80f, heading_of(0.60f)); }
void prepare_sky_atmosphere_0() { look_at_sky(0.40f, 60.0f, 0.0f); }
void prepare_sky_atmosphere_35() { look_at_sky(0.40f, 60.0f, 35.0f); }
void prepare_sky_atmosphere_70() { look_at_sky(0.40f, 60.0f, 70.0f); }
void prepare_sky_atmosphere_100() { look_at_sky(0.40f, 60.0f, 100.0f); }

void prepare_sky_flight() {
    look_at_sky(0.42f, -40.0f);
    g_player.pos_y += 110.0f;
    g_player.on_ground = false;
    g_camera.pitch = 10.0f;
    reset_player_physics_runtime(true);
}

// ============= Clima ======
// O tempo ate' o instante da foto corre sem o resto do jogo: a parede leva meio minuto para chegar.
void weather_at(Weather kind, float seconds, float phase, float heading, float atmosphere) {
    look_at_sky(phase, heading, atmosphere);
    g_camera.pitch = 4.0f;
    weather_request(kind, 600.0f);
    for (float t = 0.0f; t < seconds; t += 0.1f) weather_update(0.1f);
}

// O vento sopra para +x: a tempestade vem do oeste.
constexpr float kStormHeading = -90.0f;

void prepare_wind() { weather_at(Weather::Wind, 8.0f, 0.42f, 30.0f, 20.0f); }
void prepare_storm_coming() { weather_at(Weather::DustStorm, 6.0f, 0.42f, kStormHeading, 40.0f); }
void prepare_storm_near() { weather_at(Weather::DustStorm, 27.0f, 0.42f, kStormHeading, 40.0f); }
void prepare_storm_inside() { weather_at(Weather::DustStorm, 40.0f, 0.42f, kStormHeading, 40.0f); }
void prepare_storm_night() { weather_at(Weather::DustStorm, 40.0f, 1.0f, kStormHeading, 40.0f); }
void prepare_rain() { weather_at(Weather::Rain, 25.0f, 0.42f, 60.0f, 100.0f); }

// ============= Percursos ======// O jogador e' levado em linha reta, a passo constante, para o quadro so' mudar pelo movimento.

constexpr float kTravelStep = 0.25f;                // 15 m/s
constexpr int kTravelFrames = 800;                  // 200 m

void advance(float pos_y) {
    const float radians = g_player.rotation * (kPi / 180.0f);
    g_player.pos.x += std::sin(radians) * kTravelStep;
    g_player.pos.y += std::cos(radians) * kTravelStep;
    g_player.pos_y = pos_y;
    g_player.vel_y = 0.0f;
}

void prepare_walk_far() {
    stage(nearest_open_ground(south_of_base(60), 6), 25.0f, 10.0f, 6.0f);
    set_time_of_day(0.42f);
}
void travel_on_foot() { advance(terrain_support_y(*g_world, g_player.pos.x, g_player.pos.y)); }

void prepare_fly_far() {
    const Spot start = south_of_base(60);
    stage(start, heading_between(start, nearest_patch(Block::Water, 400).front()), 14.0f, 7.0f);
    g_player.pos_y += 40.0f;
    set_time_of_day(0.42f);
}
void travel_flying() { advance(g_player.pos_y); }

void prepare_terraformed() {
    const std::vector<Spot> lake = nearest_patch(Block::Water, 400);
    g_temperature = 30.0f;
    g_co2_level = 100.0f;
    g_atmosphere = 100.0f;
    recompute_terraform_score(*g_world);
    update_phase();
    if (g_phase != TerraPhase::Terraformed) throw SceneError("o planeta nao chegou a fase Terraformado");

    // Os mesmos passos que os Terraformadores dao ao longo da campanha, em volta do lago inteiro.
    constexpr int kRadius = 110, kSpacing = 8, kPasses = 90;
    const Spot center = lake[lake.size() / 2];
    for (int z = -kRadius; z <= kRadius; z += kSpacing) {
        for (int x = -kRadius; x <= kRadius; x += kSpacing) {
            for (int pass = 0; pass < kPasses; ++pass) terraform_step(*g_world, center.x + x, center.z + z);
        }
    }
    melt_ice_around(*g_world, center.x, center.z, kRadius);

    stage(find_viewpoint(lake, {10.0f, 40.0f, 2}), 14.0f, 6.0f);
    set_time_of_day(0.5f);
}

// ============= Personagem e criaturas ======
void prepare_player_front() {
    stage(nearest_open_ground(south_of_base(44), 5), 0.0f, 4.0f, 3.0f);
    orbit_camera(180.0f);
    set_time_of_day(0.5f);
}

void prepare_jetpack() {
    stage(nearest_open_ground(south_of_base(60), 5), kNorth, 6.0f, 3.6f);
    set_time_of_day(0.5f);
}

void hold_jetpack() { simulate_key(KEY_SPACE, true); }

void hold_pulse() { simulate_key(KEY_Q, true); }

bool jetpack_burning() { return g_physics.flight.power > 0.6f; }

void prepare_pistol() {
    stage(nearest_open_ground(south_of_base(60), 7), 0.0f, 8.0f, 2.6f);
    set_time_of_day(0.5f);
    hold_pistol();
    notify_player_respawned();
    place_creature(EnemyType::Stalker, offset_from_player(9.0f, 2.0f), kNorth);
}

void prepare_creatures() {
    stage(nearest_open_ground(south_of_base(60), 8), 0.0f, 12.0f, 6.0f);
    set_time_of_day(0.5f);
    notify_player_respawned();   // elas ignoram o jogador e ficam na pose
    const EnemyType types[] = {EnemyType::Crawler, EnemyType::Stalker, EnemyType::Brute, EnemyType::Alpha};
    float right = -5.0f;
    for (const EnemyType type : types) {
        place_creature(type, offset_from_player(4.0f, right), kNorth);
        right += right < 0.0f && right > -3.0f ? 4.0f : 3.0f;
    }
}

void prepare_combat() {
    stage(nearest_open_ground(south_of_base(60), 8), 0.0f, 14.0f, 4.2f);
    set_time_of_day(0.5f);
    hold_pistol();
    place_creature(EnemyType::Brute, offset_from_player(9.0f, 2.0f), kNorth);
    place_creature(EnemyType::Crawler, offset_from_player(8.0f, -3.0f), kNorth);
    place_creature(EnemyType::Stalker, offset_from_player(12.0f, 5.0f), kNorth);
}

// Segurar carrega; aqui se clica.
void click_trigger() { simulate_key(KEY_E, !act_down(Act::UseKey)); }

void shoot_first_creature() {
    aim_at_first_creature();
    click_trigger();
}

bool just_fired() { return laser_cooldown_fraction() > 0.85f; }

void aim_and_shoot() {
    aim_at_first_creature();
    simulate_mouse_button(MOUSE_BUTTON_RIGHT, true);
    click_trigger();
}

// ============= Animacoes do personagem ======// O quadro e' congelado num instante escolhido pelo proprio movimento (fase do passo, altura do pulo),
// nunca por contagem de tempo: assim a foto mostra sempre a mesma pose.

// De lado para a camera, em terreno aberto, com espaco para correr.
void prepare_side_view(float orbit, float distance) {
    stage(nearest_open_ground(south_of_base(60), 8), 90.0f, 7.0f, distance);
    orbit_camera(orbit);
    set_time_of_day(0.5f);
}

void prepare_walk() { prepare_side_view(-55.0f, 3.2f); }
void prepare_run() { prepare_side_view(-90.0f, 3.4f); }
void prepare_jump() { prepare_side_view(-120.0f, 3.4f); }

// Anda para onde o personagem olha, seja qual for o lado de que a camera o ve'.
void walk_ahead(bool run) {
    const float turn = std::remainder(g_camera.yaw + 180.0f - 90.0f, 360.0f);     // da camera ate' o rumo (leste)
    simulate_key(KEY_W, std::fabs(turn) < 67.5f);
    simulate_key(KEY_S, std::fabs(turn) > 112.5f);
    simulate_key(KEY_D, turn > 22.5f && turn < 157.5f);
    simulate_key(KEY_A, turn < -22.5f && turn > -157.5f);
    simulate_key(KEY_LEFT_SHIFT, run);
}
void keep_walking() { walk_ahead(false); }
void keep_running() { walk_ahead(true); }

// Um pe' acabou de sair e o outro vai chegar: a passada no ponto mais aberto.
bool stride_open() { return player_visual_stride() > 0.30f && player_visual_stride() < 0.39f; }

void jump_ahead() {
    walk_ahead(false);
    simulate_key(KEY_SPACE, g_player.on_ground);
}
bool near_jump_top() { return !g_player.on_ground && g_player.vel_y > 0.0f && g_player.vel_y < 3.0f; }

// O bloco solto mais perto do jogador.
Spot nearest_loose_block() {
    const Spot here{world_to_tile(g_player.pos.x), world_to_tile(g_player.pos.y)};
    Spot nearest = here;
    int best = 1000;
    for (int dz = -4; dz <= 4; ++dz) {
        for (int dx = -4; dx <= 4; ++dx) {
            const int distance = dx*dx + dz*dz;
            if (distance >= best || !is_mineable(object_block_at(*g_world, here.x + dx, here.z + dz))) continue;
            best = distance;
            nearest = {here.x + dx, here.z + dz};
        }
    }
    return nearest;
}

void prepare_mining() {
    stage(find_viewpoint(richest_ore_outcrop(), {2.0f, 5.0f, 1}), 24.0f, 3.2f);
    // Encostado no bloco: o tile entre ele e o jogador esta' livre, senao o mais perto seria outro.
    const Spot block = nearest_loose_block();
    const Spot beside{block.x + std::clamp(world_to_tile(g_player.pos.x) - block.x, -1, 1),
                      block.z + std::clamp(world_to_tile(g_player.pos.y) - block.z, -1, 1)};
    stage(beside, heading_between(beside, block), 16.0f, 3.0f);
    orbit_camera(110.0f);
    set_time_of_day(0.5f);
}
void mine_ahead() {
    const Spot block = nearest_loose_block();
    aim_mouse_at({tile_center(block.x), terrain_surface_y(*g_world, (float)block.x, (float)block.z) + 0.7f, tile_center(block.z)});
    simulate_key(KEY_E, true);
}
bool tool_biting() { return g_player.is_mining && g_player.mine_anim > 0.12f; }

void hold_aim() {
    aim_at_first_creature();
    simulate_mouse_button(MOUSE_BUTTON_RIGHT, true);
}

void prepare_swim() {
    const std::vector<Spot> lake = nearest_patch(Block::Water, 400);
    stage(lake[lake.size()/2], 90.0f, 12.0f, 4.2f);
    orbit_camera(-60.0f);
    set_time_of_day(0.5f);
}
bool swimming() { return g_physics.in_water; }

// ============= Telas ======
void prepare_dial_critical() {
    prepare_base_day();
    g_player_oxygen = 9.0f;
    add_waypoint((int)g_player.pos.x + 30, (int)g_player.pos.y + 25);
}

void prepare_world_map() {
    furnish_base();
    g_minimap.world_map_open = true;
    g_minimap.world_zoom = 4.0f;
    const int x = (int)g_player.pos.x, y = (int)g_player.pos.y;
    g_minimap.world_pan_x = g_player.pos.x;
    g_minimap.world_pan_y = g_player.pos.y + 20.0f;
    add_waypoint(x - 20, y + 110);
    ui::locais_do_mapa() = {{x + 260, y - 30, "missao_principal", "Posto Vésper", true},
                            {x - 150, y - 60, "destroco", "Aurora"},
                            {x + 70, y - 110, "antena", "Antena"},
                            {x - 110, y + 10, "registro", ""}};
}

void prepare_world_map_far() {
    prepare_world_map();
    g_minimap.world_zoom = 1.0f;
}

void prepare_world_map_near() {
    prepare_world_map();
    g_minimap.world_zoom = 16.0f;
}

void prepare_build_menu() {
    prepare_base_day();
    g_show_build_menu = true;
    g_build_menu_selection = 2;   // gerador de oxigenio, faltando gelo
    g_unlocks.o2_generator_unlocked = true;
    g_unlocks.water_extractor_unlocked = true;
    g_inventory[(int)Block::Iron] = 86;
    g_inventory[(int)Block::Copper] = 31;
    g_inventory[(int)Block::Ice] = 34;
    g_construction_queue.push_back({Block::WaterExtractor, 0, 14.0f, 25.0f, true});
    g_build_slots.push_back({g_base_x + 38, g_base_y, Block::Air});
}

void prepare_pause() {
    prepare_base_day();
    g_state = GameState::Paused;
}

void prepare_settings() {
    prepare_base_day();
    g_state = GameState::Settings;
}

void prepare_worlds() {
    g_state = GameState::Menu;
    menu_preview_worlds(false);
}

void prepare_new_world() {
    g_state = GameState::Menu;
    menu_preview_worlds(true);
}

void prepare_pause_confirm() {
    prepare_pause();
    menu_preview_exit_confirm();
}

void prepare_loading() {
    g_state = GameState::Menu;
    menu_preview_loading(0.62f);
}

void prepare_settings_game() { prepare_settings(); menu_preview_settings(0, 1); }
void prepare_settings_video() { prepare_settings(); menu_preview_settings(1, 4); }
void prepare_settings_audio() { prepare_settings(); menu_preview_settings(2, 1); }
void prepare_settings_controls() { prepare_settings(); menu_preview_settings(5, 0); }

void prepare_death() {
    prepare_base_day();
    g_player_oxygen = 0.0f;
    player_died(DeathCause::Oxygen);
}

// ============= Campanha: o Ato I em seis momentos ======
using campaign::Site;

// Jogador a `away` metros do lugar, do lado de `from`, olhando para ele com o corpo fora do meio.
void stage_at(Site site, Spot from, float away, float pitch, float distance) {
    const campaign::SitePos at = campaign::site(site);
    const float dx = (float)(from.x - at.x), dz = (float)(from.z - at.z), length = std::max(1.0f, std::hypot(dx, dz));
    const Spot stand = nearest_open_ground({at.x + (int)std::lround(dx / length * away), at.z + (int)std::lround(dz / length * away)}, 1);
    stage(stand, heading_between(stand, {at.x, at.z}), pitch, distance);
}

// Etapa do Ato I ja' na hora certa do dia, sem fala na fila nem anuncio na frente.
void campaign_at(int mission, int step, float day) {
    campaign::jump_to(mission, step);
    set_time_of_day(day);
    ui::hud_reiniciar();
}

void hold_interact() { simulate_key(KEY_E, true); }

void prepare_camp_wake() { campaign::start_new_game(); }

void prepare_camp_dark_base() {
    campaign::start_new_game();
    campaign_at(0, 4, 0.195f);
    stage(nearest_open_ground(south_of_base(72), 3), kNorth, 14.0f, 6.0f);
}

void prepare_camp_power() {
    campaign::start_new_game();
    campaign_at(0, 5, 0.200f);
    const campaign::SitePos panel = campaign::site(Site::Panel);
    stage(nearest_open_ground({panel.x + 1, panel.z + 2}, 1), kNorth, 12.0f, 6.0f);
}
bool base_waking() { return campaign::has(campaign::kBaseLit) && campaign::g_run.lit > 1.7f; }

// O mais perto que se chega a pe', do lado da base: com o casco ao fundo.
Spot arm_reach(Site site) {
    const campaign::SitePos at = campaign::site(site);
    Spot best{at.x, at.z + 2};
    float best_distance = 1e9f;
    const float to_base = std::atan2((float)(g_base_y - at.z), (float)(g_base_x - at.x));
    for (int dz = -3; dz <= 3; ++dz)
        for (int dx = -3; dx <= 3; ++dx) {
            const float turn = std::cos(std::atan2((float)dz, (float)dx) - to_base);
            const float d = std::fabs(std::hypot((float)dx, (float)dz) - 2.2f) + 1.5f * (1.0f - turn);
            if (d >= best_distance || !campaign::walkable(*g_world, at.x + dx, at.z + dz)) continue;
            best_distance = d;
            best = {at.x + dx, at.z + dz};
        }
    return best;
}

void prepare_camp_black_box() {
    campaign::start_new_game();
    campaign_at(2, 1, 0.57f);
    const campaign::SitePos box = campaign::site(Site::Aurora);
    const Spot stand = arm_reach(Site::Aurora);
    stage(stand, heading_between(stand, {box.x, box.z}), 16.0f, 5.0f);
    orbit_camera(-20.0f);
}
bool half_held() { return campaign::prompt() && campaign::prompt()->progress > 0.55f; }

void prepare_camp_night() {
    campaign::start_new_game();
    for (int i = 0; i < 3; ++i) campaign::apply(campaign::Effect::LightPost, (Site)((int)Site::Post1 + i));
    campaign_at(3, 2, 0.84f);
    stage_at(Site::Post1, {g_base_x, g_base_y}, 7.0f, 14.0f, 6.0f);
    hold_pistol();
    campaign::g_run.pause = 0.2f;
}
bool wave_arrived() {
    return std::any_of(g_creatures.begin(), g_creatures.end(), [](const Creature& c) {
        return std::hypot(c.x - g_player.pos.x, c.z - g_player.pos.y) < 11.0f;
    });
}

void prepare_camp_death() {
    prepare_camp_night();
    g_player_oxygen = 47.0f;
    player_died(DeathCause::Creature, enemy_archetype(EnemyType::Crawler).name);
}

// ============= HUD da campanha (dados de exemplo) ======
void prepare_hud_radio() {
    prepare_base_day();
    ui::campanha_radio({"Dra. Helena Prado", ui::kHelena,
                        "…alguém na escuta? Aqui é Helena Prado, do Posto Vésper. Por favor, não desligue a antena."});
}

void prepare_hud_anuncio() {
    prepare_base_day();
    ui::campanha_anuncio({"Missão concluída", "Voz no ruído", "O mapa agora mostra os locais ao redor.",
                          {{"mapa", "Mapa atualizado"}, {"componentes", "6 Componentes"}, {"radio", "Novo contato: Helena"}},
                          true});
}

void prepare_hud_escolha() {
    prepare_base_day();
    const ui::Escolha escolha{"Helena quer voltar pelos dados do laboratório. O cerco está fechando.",
                              {"Buscar os dados", "Partir agora"},
                              {"Mais um ataque, mais 4 componentes", "Caminho livre até a base"}, 0, 0.62f};
    ui::campanha_escolha(&escolha);
}

void prepare_hud_cena() {
    prepare_base_day();
    const ui::Cinema cena{"Comando, aqui é LIA. Perdi contato com a Aurora às quatro e doze.", 0.4f};
    ui::campanha_cinema(&cena);
}

void prepare_hud_chefe() {
    prepare_combat();
    const ui::Chefe chefe{"O Guardião", 0.54f, 2};
    ui::campanha_chefe(&chefe);
    ui::campanha_radio({"LIA", ui::kLume, "O núcleo abre quando ele carrega. Espere e atire."});
}

void prepare_hud_ondas() {
    prepare_combat();
    const ui::Ondas ondas{2, 3, 7, 0.61f};
    ui::campanha_ondas(&ondas);
}

void prepare_hud_rover() {
    prepare_base_day();
    const ui::PainelRover rover{38, 62, 88, 5.8f, true};
    ui::campanha_rover(&rover);
}

// Objetivo parado ha' mais de 9 s: a forma compacta.
void prepare_hud_objetivo() {
    campaign::start_new_game();
    campaign_at(2, 1, 0.5f);
    stage(south_of_base(50), kNorth, 14.0f, 7.0f);
}
// A campanha adianta o relogio ate' o ceu da etapa: a noite precisa ser segurada a cada passo.
void hold_midnight() { set_time_of_day(1.0f); }

}  // namespace

const std::vector<VerifyScene>& verify_scenes() {
    static const std::vector<VerifyScene> scenes = [] {
        std::vector<VerifyScene> all = {
        // nome                        o que a imagem mostra                                    preparo
        {"menu_titulo",                "tela de titulo",                                        prepare_title, nullptr, nullptr, 75, false},
        {"base_dia",                   "exterior da base com todos os modulos, meio-dia",       prepare_base_day},
        {"base_noite",                 "a mesma vista, a noite",                                prepare_base_night},
        {"base_interior",              "saguao central, por dentro",                            prepare_base_interior},
        {"estufa",                     "estufa produzindo, por dentro",                         prepare_greenhouse},
        {"montanha_dia",               "a montanha mais imponente, meio-dia",                   prepare_mountain_day},
        {"montanha_por_do_sol",        "montanha contra o por do sol",                          prepare_mountain_sunset},
        {"lago",                       "lago de agua liquida mais perto da base",               prepare_lake},
        {"vulcao",                     "vulcao com lava mais perto da base",                    prepare_volcano},
        {"areia",                      "campo de areia mais perto da base",                     prepare_sand},
        {"minerios_perto",             "afloramento com varios minerios, de perto",             prepare_ores},
        {"personagem_frente",          "rosto e visor do traje, a 3 m",                         prepare_player_front},
        {"personagem_costas_jetpack",  "costas do traje, voando com o jetpack aceso",           prepare_jetpack, hold_jetpack, jetpack_burning},
        {"pistola_mira",               "pistola na mao, mirando uma criatura",                  prepare_pistol, hold_aim},
        {"anim_andar",                 "passada aberta, andando",                               prepare_walk, keep_walking, stride_open},
        {"anim_correr",                "passada aberta, correndo",                              prepare_run, keep_running, stride_open},
        {"anim_pular",                 "perto do alto do pulo",                                 prepare_jump, jump_ahead, near_jump_top},
        {"anim_minerar",               "ferramenta batendo no bloco",                           prepare_mining, mine_ahead, tool_biting},
        {"anim_mirar",                 "camera sobre o ombro e o recuo do tiro",                prepare_pistol, aim_and_shoot, just_fired},
        {"anim_nadar",                 "bracada na superficie do lago",                         prepare_swim, keep_walking, swimming},
        {"criaturas",                  "os 4 tipos lado a lado",                                prepare_creatures},
        {"combate",                    "criaturas atacando e o tiro da pistola no ar",          prepare_combat, shoot_first_creature, just_fired},
        {"voo_alto",                   "a base e o lago vistos de 45 m de altura",              prepare_high_flight, hold_jetpack},
        {"terraformado_dia",           "planeta terraformado: lago, grama e arvores",           prepare_terraformed},
        {"canion",                     "parede do canion em camadas, vista da borda",           prepare_canyon},
        {"cratera",                    "cratera inteira, vista da borda",                       prepare_crater},
        {"buraco_cavado",              "poco e vala abertos na planicie",                       prepare_dug_hole},
        {"margem_do_lago",             "a linha d'agua, de perto",                              prepare_lake_shore},
        {"ceu_manha",                  "ceu: sol baixo da manha, com a poeira em volta",        prepare_sky_morning},
        {"ceu_meio_dia",               "ceu: areia clara, mais escuro no alto",                 prepare_sky_noon},
        {"ceu_por_do_sol",             "ceu: por do sol marciano, azulado em volta do sol",     prepare_sky_sunset},
        {"ceu_por_do_sol_terra",       "ceu: por do sol laranja com a atmosfera completa",      prepare_sky_sunset_earth},
        {"ceu_noite_luas",             "ceu: as duas luas e as estrelas",                       prepare_sky_moons},
        {"ceu_noite_estrelas",         "ceu: noite do lado sem luas, Via Lactea",               prepare_sky_stars},
        {"ceu_planeta",                "ceu: o planeta anelado depois do por do sol",           prepare_sky_planet},
        {"ceu_atmosfera_0",            "ceu: atmosfera 0%",                                     prepare_sky_atmosphere_0},
        {"ceu_atmosfera_35",           "ceu: atmosfera 35%",                                    prepare_sky_atmosphere_35},
        {"ceu_atmosfera_70",           "ceu: atmosfera 70%, primeiras nuvens",                  prepare_sky_atmosphere_70},
        {"ceu_atmosfera_100",          "ceu: atmosfera 100%, cumulos",                          prepare_sky_atmosphere_100},
        {"ceu_voo_alto",               "ceu: a 110 m de altura, montanhas sumindo na bruma",    prepare_sky_flight, hold_jetpack},
        {"clima_vento",                "clima: areia correndo rente ao chao",                   prepare_wind},
        {"clima_tempestade_chegando",  "clima: a parede de poeira no horizonte",                prepare_storm_coming},
        {"clima_tempestade_perto",     "clima: a parede a segundos do jogador",                 prepare_storm_near},
        {"clima_tempestade_dentro",    "clima: dentro da poeira, uns 25 m de visao",            prepare_storm_inside},
        {"clima_tempestade_noite",     "clima: dentro da poeira, de noite",                     prepare_storm_night},
        {"clima_chuva",                "clima: chuva no planeta terraformado, chao molhado",    prepare_rain},
        {"percurso_a_pe",              "200 m em linha reta pelo chao",                         prepare_walk_far, travel_on_foot, nullptr, 75, true, kTravelFrames},
        {"percurso_voando",            "200 m em linha reta a 40 m de altura",                  prepare_fly_far, travel_flying, nullptr, 75, true, kTravelFrames},
        {"mostrador_critico",          "mostrador com oxigenio critico",                        prepare_dial_critical, nullptr, nullptr, 3},
        {"mapa_mundi",                 "mapa-mundi aberto (tecla M)",                           prepare_world_map, nullptr, nullptr, 3},
        {"mapa_1x",                    "mapa-mundi com o mundo inteiro",                        prepare_world_map_far, nullptr, nullptr, 3},
        {"mapa_16x",                   "mapa-mundi no zoom maximo",                             prepare_world_map_near, nullptr, nullptr, 3},
        {"menu_construcao",            "menu de construcao (Tab)",                              prepare_build_menu},
        {"pausa",                      "menu de pausa (ESC)",                                   prepare_pause, nullptr, nullptr, 75},
        {"configuracoes",              "tela de configuracoes",                                 prepare_settings, nullptr, nullptr, 75},
        {"morte",                      "tela de morte",                                         prepare_death, nullptr, nullptr, 90},
        {"menu_mundos",                "lista de mundos (carregar)",                            prepare_worlds, nullptr, nullptr, 75, false},
        {"menu_novo_mundo",            "lista de mundos (novo)",                                prepare_new_world, nullptr, nullptr, 75, false},
        {"pausa_confirmar",            "pausa esperando confirmar a saida",                     prepare_pause_confirm, nullptr, nullptr, 75},
        {"carregamento",               "tela de carregamento",                                  prepare_loading, nullptr, nullptr, 75, false},
        {"configuracoes_jogo",         "configuracoes, aba Jogo",                               prepare_settings_game, nullptr, nullptr, 75},
        {"configuracoes_video",        "configuracoes, aba Video",                              prepare_settings_video, nullptr, nullptr, 75},
        {"configuracoes_audio",        "configuracoes, aba Audio",                              prepare_settings_audio, nullptr, nullptr, 75},
        {"configuracoes_controles",    "configuracoes, aba Controles",                          prepare_settings_controls, nullptr, nullptr, 75},
        {"camp_acordar",               "abertura: o modulo caido, o alarme e a fala de LIA",    prepare_camp_wake, nullptr, nullptr, 330},
        {"camp_base_escura",           "a base apagada, vista de quem chega",                   prepare_camp_dark_base},
        {"camp_religar",               "painel da eclusa e as luzes acendendo em sequencia",    prepare_camp_power, hold_interact, base_waking},
        {"camp_caixa_preta",           "destroco da Aurora, anel de quem retira a caixa-preta", prepare_camp_black_box, hold_interact, half_held, 45},
        {"camp_noite",                 "primeira onda chegando sob a luz do poste",             prepare_camp_night, nullptr, wave_arrived},
        {"camp_morte",                 "morte por criatura: causa e volta ao ultimo ponto",     prepare_camp_death, nullptr, nullptr, 90},
        {"hud_radio",                  "HUD: fala de radio com legenda",                        prepare_hud_radio, nullptr, nullptr, 180},
        {"hud_anuncio",                "HUD: anuncio de missao concluida",                      prepare_hud_anuncio, nullptr, nullptr, 75},
        {"hud_escolha",                "HUD: escolha com duas opcoes",                          prepare_hud_escolha, nullptr, nullptr, 60},
        {"hud_cena",                   "HUD: cena com barras e legenda",                        prepare_hud_cena, nullptr, nullptr, 30},
        {"hud_chefe",                  "HUD: barra do chefe em combate",                        prepare_hud_chefe, shoot_first_creature, just_fired},
        {"hud_ondas",                  "HUD: ondas em combate",                                 prepare_hud_ondas, shoot_first_creature, just_fired},
        {"hud_pulso",                  "HUD: pulso aberto (tecla Q)",                           prepare_base_day, hold_pulse, nullptr, 60},
        {"hud_rover",                  "HUD: painel do rover",                                  prepare_hud_rover},
        {"hud_objetivo",               "HUD: objetivo ja' compacto, de dia",                    prepare_hud_objetivo, nullptr, nullptr, 580},
        {"hud_objetivo_noite",         "HUD: objetivo ja' compacto, a' noite",                  prepare_hud_objetivo, hold_midnight, nullptr, 580},
        };
        add_creature_scenes(all);
        add_rover_scenes(all);
        add_prop_scenes(all);
        add_plant_scenes(all);
        add_act_two_scenes(all);
        add_act_three_scenes(all);
        add_act_four_scenes(all);
        add_pad_scenes(all);
        add_sweep_scenes(all);
        add_camera_scenes(all);
        add_aim_scenes(all);
        return all;
    }();
    return scenes;
}
