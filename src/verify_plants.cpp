#include "verify_plants.h"

#include "camera.h"
#include "campaign/campaign.h"
#include "game_state.h"
#include "input.h"
#include "inventory_crafting.h"
#include "math_core.h"
#include "modules_building.h"
#include "player_physics.h"
#include "raylib_platform.h"
#include "save_data.h"
#include "terrain/plants.h"
#include "terrain_surface.h"
#include "vegetation.h"
#include "vehicle/rover.h"
#include "verify_places.h"
#include "weather.h"
#include "world.h"

#include <algorithm>
#include <cmath>

extern int g_base_x, g_base_y;
extern bool g_hide_hud;

namespace {

constexpr float kNoon = 0.5f, kMorning = 0.40f, kAfternoon = 0.62f, kMidnight = 1.0f;

void look(Spot spot, float heading, float pitch, float distance, float day) {
    g_player.rotation = g_player.target_rotation = heading;
    teleport_player_to(spot.x, spot.z);
    g_camera.yaw = heading + 180.0f;
    g_camera.pitch = pitch;
    g_camera.distance = distance;
    g_day_time = kDayLength * day;
    g_hide_hud = true;
}

void set_climate(float temperature, float co2, float atmosphere, TerraPhase wanted) {
    g_temperature = temperature;
    g_co2_level = co2;
    g_atmosphere = atmosphere;
    recompute_terraform_score(*g_world);
    update_phase();
    if (g_phase != wanted) throw SceneError("o planeta nao chegou 'a fase que a cena usa");
}
void finish_planet() { set_climate(30.0f, 100.0f, 100.0f, TerraPhase::Terraformed); }

float meters(Spot s) { return (float)g_world->height_at(s.x, s.z) * kHeightScale; }

// O melhor lugar em volta da base para olhar plantas: chao fertil 'a frente, subindo `rise` por metro.
Viewpoint green_view(float rise, float tolerance) {
    Viewpoint best;
    float best_score = 0.0f;
    for (int dz = -320; dz <= 320; dz += 16) {
        for (int dx = -320; dx <= 320; dx += 16) {
            const Spot from{g_base_x + dx, g_base_y + dz};
            if (std::hypot((float)dx, (float)dz) < 90.0f || !g_world->in_bounds(from.x, from.z)) continue;
            for (int turn = 0; turn < 12; ++turn) {
                const float heading = 30.0f * (float)turn, r = heading * (kPi / 180.0f);
                float lush = 0.0f;
                bool dry_land = true;
                for (int ahead = -4; ahead <= 32 && dry_land; ahead += 4) {
                    const Spot at{from.x + (int)std::lround(std::sin(r) * (float)ahead), from.z + (int)std::lround(std::cos(r) * (float)ahead)};
                    const Block ground = g_world->get_ground(at.x, at.z);
                    dry_land = ground == Block::Dirt || ground == Block::Grass;
                    lush += terrain::ground_moisture((float)at.x, (float)at.z) / 10.0f;
                }
                if (!dry_land) continue;
                const Spot far_end{from.x + (int)std::lround(std::sin(r) * 28.0f), from.z + (int)std::lround(std::cos(r) * 28.0f)};
                const float score = lush - 2.0f * std::max(0.0f, std::fabs((meters(far_end) - meters(from)) / 28.0f - rise) - tolerance);
                if (score > best_score) {
                    best_score = score;
                    best = {from, heading};
                }
            }
        }
    }
    if (best_score <= 0.0f) throw SceneError("nao ha chao fertil para a cena");
    return best;
}

void prepare_field() {
    finish_planet();
    const Viewpoint view = green_view(0.0f, 0.04f);
    look(view.stand, view.heading, 14.0f, 5.0f, kMorning);
}
void prepare_ground_close() {
    prepare_field();
    g_camera.pitch = 38.0f;
    g_camera.distance = 2.2f;
}
void prepare_slope() {
    finish_planet();
    const Viewpoint view = green_view(0.32f, 0.08f);
    look(view.stand, view.heading, 6.0f, 6.0f, kAfternoon);
}

void prepare_shore() {
    finish_planet();
    const std::vector<Spot> lake = nearest_patch(Block::Water, 400);
    const Viewpoint view = find_viewpoint(lake, {4.0f, 40.0f, 1});
    const float r = view.heading * (kPi / 180.0f);
    Spot stand = view.stand;
    for (int step = 1; step < 60; ++step) {
        const Spot ahead{view.stand.x + (int)std::lround(std::sin(r) * (float)(step + 2)), view.stand.z + (int)std::lround(std::cos(r) * (float)(step + 2))};
        if (g_world->get_ground(ahead.x, ahead.z) == Block::Water) break;
        stand = {view.stand.x + (int)std::lround(std::sin(r) * (float)step), view.stand.z + (int)std::lround(std::cos(r) * (float)step)};
    }
    // Ao longo da margem, nao de frente para o lago.
    look(stand, view.heading + 62.0f, 16.0f, 5.0f, kMorning);
}

// A mesma vista do campo, com o planeta em tres pontos do crescimento.
template <int kPercent>
void prepare_growing() {
    set_climate(16.0f, 100.0f, 62.0f, TerraPhase::Habitable);
    const Viewpoint view = green_view(0.0f, 0.04f);
    look(view.stand, view.heading, 14.0f, 5.0f, kMorning);
    vegetation::hold_planet((float)kPercent / 100.0f);
}

void prepare_gale() {
    prepare_field();
    weather_reset();
    weather_request(Weather::Wind, 60.0f);
}
bool gale_blowing() { return weather_now().wind > 0.9f; }

void prepare_field_night() {
    prepare_field();
    g_day_time = kDayLength * kMidnight;
}

void prepare_green_base() {
    finish_planet();
    look({g_base_x + 52, g_base_y + 58}, 220.0f, 16.0f, 9.0f, kAfternoon);
}
void prepare_green_door() {
    finish_planet();
    look({g_base_x + 4, g_base_y + 44}, 12.0f, 14.0f, 5.0f, kMorning);
}

// O que o jogador constroi e o que a campanha poe no mundo, com o planeta ja' verde em volta.
void prepare_green_modules() {
    finish_planet();
    const Spot at = nearest_open_ground({g_base_x + 70, g_base_y + 50}, 6);
    const Block types[] = {Block::SolarPanel, Block::Greenhouse, Block::OxygenGenerator, Block::Habitat, Block::TerraformerBeacon};
    for (int i = 0; i < 5; ++i) {
        const Spot spot{at.x - 8 + 4 * i, at.z};
        g_world->set(spot.x, spot.z, types[i]);
        Module module;
        module.type = types[i];
        module.x = spot.x;
        module.y = spot.z;
        module.status = ModuleStatus::Active;
        g_modules.push_back(module);
    }
    look({at.x, at.z - 7}, 0.0f, 16.0f, 5.0f, kAfternoon);
}
void prepare_green_parking() {
    finish_planet();
    rover::update(*g_world, 1.0f / 60.0f, false);     // entrega o rover na vaga
    const physics::Pose& pose = rover::state().pose;
    const Spot at{(int)std::lround(pose.position.x) + 5, (int)std::lround(pose.position.z) + 9};
    look(at, heading_between(at, {(int)std::lround(pose.position.x), (int)std::lround(pose.position.z)}), 12.0f, 5.0f, kAfternoon);
}
template <campaign::Site kSite, int kAway>
void prepare_green_site() {
    campaign::start_new_game();
    finish_planet();
    vegetation::hold_planet(1.0f);          // o mundo ja' tinha comecado: sem isto a vegetacao ainda estaria crescendo
    const campaign::SitePos site = campaign::site(kSite);
    if (!site.valid()) throw SceneError("este mundo nao tem o lugar");
    // Do lado da base, que e' para onde ele olha, um pouco de lado.
    const float turn = std::atan2((float)(g_base_x - site.x), (float)(g_base_y - site.z)) + 0.4f;
    const Spot at{site.x + (int)std::lround(std::sin(turn) * (float)kAway), site.z + (int)std::lround(std::cos(turn) * (float)kAway)};
    look(at, heading_between(at, {site.x, site.z}), 14.0f, 6.0f, kAfternoon);
}

// Missao 12: o planeta ainda frio e so' um circulo verde em volta do ponto, na metade do caminho.
void prepare_beacon_ring() {
    set_climate(5.0f, 60.0f, 45.0f, TerraPhase::Thawing);
    const Viewpoint view = green_view(0.0f, 0.04f);
    const float r = view.heading * (kPi / 180.0f);
    look(view.stand, view.heading, 26.0f, 9.0f, kMorning);
    vegetation::spread_from(0, {(float)view.stand.x + std::sin(r) * 26.0f, (float)view.stand.z + std::cos(r) * 26.0f}, 34.0f, 60.0f, 58.0f);
}

// Folhas de verdade em volta de uma arvore, uma delas na mira.
Spot s_target;
void prepare_harvest() {
    finish_planet();
    const Viewpoint view = green_view(0.0f, 0.03f);
    look(view.stand, view.heading, 36.0f, 3.2f, kMorning);
    const float r = view.heading * (kPi / 180.0f);
    auto ahead = [&](float front, float side) {
        return Spot{view.stand.x + (int)std::lround(std::sin(r) * front - std::cos(r) * side), view.stand.z + (int)std::lround(std::cos(r) * front + std::sin(r) * side)};
    };
    const Spot trunk = ahead(6.0f, 0.0f);
    g_world->set_ground(trunk.x, trunk.z, Block::Grass);
    g_world->set(trunk.x, trunk.z, Block::Air);
    try_spawn_tree(*g_world, trunk.x, trunk.z);
    s_target = ahead(2.0f, 0.0f);
    g_world->set(s_target.x, s_target.z, Block::Leaves);
}
// Colhe de verdade, segurando o botao com a mira no arbusto.
void hold_harvest() {
    simulate_mouse_position((float)GetScreenWidth() * 0.5f, (float)GetScreenHeight() * 0.5f);
    simulate_mouse_button(MOUSE_BUTTON_LEFT, true);
}
bool harvested() { return g_inventory[(int)Block::Organic] > 0 && g_world->get(s_target.x, s_target.z) != Block::Leaves; }

// Folhas que um save antigo tem sobre a agua.
void prepare_lilies() {
    prepare_shore();
    const std::vector<Spot> lake = nearest_patch(Block::Water, 400);
    const Spot stand{world_to_tile(g_player.pos.x), world_to_tile(g_player.pos.y)};
    // Copas de quatro arvores que nasciam na margem, como o jogo as espalhava: um losango cheio de falhas.
    int placed = 0, trees = 0;
    for (const Spot& trunk : lake) {
        const float away = std::hypot((float)(trunk.x - stand.x), (float)(trunk.z - stand.z));
        if (away < 3.0f || away > 13.0f || (trunk.x * 31 + trunk.z * 17) % 23 != 0 || trees++ >= 5) continue;
        for (int dz = -3; dz <= 3; ++dz) {
            for (int dx = -3; dx <= 3; ++dx) {
                const int x = trunk.x + dx, z = trunk.z + dz;
                if (std::abs(dx) + std::abs(dz) > 4 || ((x * 73) ^ (z * 151)) % 7 < 3 || g_world->get_ground(x, z) != Block::Water) continue;
                g_world->set(x, z, Block::Leaves);
                ++placed;
            }
        }
    }
    if (!placed) throw SceneError("nenhuma agua perto para as folhas");
    g_camera.yaw -= 62.0f;
}

// Anda em linha reta pelo campo, no passo de quem corre.
constexpr float kWalkSpeed = 6.0f, kWalkStep = 1.0f / 60.0f;
constexpr int kWalkFrames = 240;
void walk_field() {
    if (terrain_surface_y(*g_world, g_player.pos.x, g_player.pos.y) <= 0.0f) return;
    const float r = g_player.rotation * (kPi / 180.0f);
    g_player.pos.x += std::sin(r) * kWalkSpeed * kWalkStep;
    g_player.pos.y += std::cos(r) * kWalkSpeed * kWalkStep;
    g_player.pos_y = terrain_surface_y(*g_world, g_player.pos.x, g_player.pos.y);
    reset_player_physics_runtime(true);
}

}  // namespace

void add_plant_scenes(std::vector<VerifyScene>& scenes) {
    const VerifyScene added[] = {
        {"veg_campo",         "campo do planeta terraformado",                         prepare_field},
        {"veg_chao",          "o mesmo campo, com a camera perto do chao",             prepare_ground_close},
        {"veg_encosta",       "encosta: capim ralo, arbustos e poucas arvores",        prepare_slope},
        {"veg_margem",        "margem do lago de perto, com taboa e junco",            prepare_shore},
        {"veg_broto_20",      "comeco: musgo e os primeiros tufos",                    prepare_growing<20>},
        {"veg_broto_45",      "o mesmo lugar com capim e as primeiras samambaias",     prepare_growing<45>},
        {"veg_broto_75",      "o mesmo lugar com arbustos e arvores novas",            prepare_growing<75>},
        {"veg_vento",         "campo na ventania",                                     prepare_gale, nullptr, gale_blowing},
        {"veg_noite",         "campo de noite",                                        prepare_field_night},
        {"veg_base",          "a base no planeta terraformado, de tres quartos",       prepare_green_base},
        {"veg_porta",         "da porta da eclusa para fora: caminho livre",           prepare_green_door},
        {"veg_modulos",       "modulos construidos no campo: nenhuma planta neles",    prepare_green_modules},
        {"veg_vaga",          "o rover na vaga, com o planeta verde",                  prepare_green_parking},
        {"veg_ruinas",        "as ruinas no planeta verde",                            prepare_green_site<campaign::Site::Ruins, 22>},
        {"veg_vesper",        "o Posto Vesper no planeta verde",                       prepare_green_site<campaign::Site::Vesper, 18>},
        {"veg_farol",         "mancha em volta de um ponto, no planeta ainda frio",    prepare_beacon_ring},
        {"veg_colheita_antes", "arvore e arbustos colhiveis",                          prepare_harvest},
        {"veg_colheita",      "o arbusto da mira colhido, com a materia na mao",       prepare_harvest, hold_harvest, harvested},
        {"veg_folhas_na_agua", "folhas de save antigo sobre a agua",                   prepare_lilies},
        {"veg_percurso",      "correndo pelo campo: nada salta",                       prepare_field, walk_field, nullptr, 75, true, kWalkFrames},
    };
    scenes.insert(scenes.end(), std::begin(added), std::end(added));
}
