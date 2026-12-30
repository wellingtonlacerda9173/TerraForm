#include "verify_props.h"

#include "camera.h"
#include "campaign/campaign.h"
#include "campaign/campaign_state.h"
#include "game_state.h"
#include "input.h"
#include "inventory_crafting.h"
#include "math_core.h"
#include "modules_building.h"
#include "player_physics.h"
#include "prop_models.h"
#include "raylib_platform.h"
#include "terrain_surface.h"
#include "ui/hud.h"
#include "verify_places.h"
#include "world.h"

#include <cmath>

extern float g_day_time;
extern int g_base_x, g_base_y;
extern bool g_hide_hud;

namespace {

constexpr float kNoon = 0.5f, kAfternoon = 0.62f, kMidnight = 1.0f;

// Jogador em `spot`; a camera a `distance` metros dele, olhando para `heading` (graus, 0 = +z).
void look(Spot spot, float heading, float pitch, float distance, float day) {
    g_player.rotation = g_player.target_rotation = heading;
    teleport_player_to(spot.x, spot.z);
    g_camera.yaw = heading + 180.0f;
    g_camera.pitch = pitch;
    g_camera.distance = distance;
    g_day_time = kDayLength * day;
    g_hide_hud = true;
}

Spot from_base(int dx, int dz) { return {g_base_x + dx, g_base_y + dz}; }

// ============= Base =============

void prepare_base_three_quarters() { look(from_base(38, 44), 220.0f, 16.0f, 8.0f, kAfternoon); }
void prepare_base_north() { look(from_base(-30, -44), 34.0f, 18.0f, 8.0f, 0.40f); }
void prepare_base_door() { look(from_base(3, 37), 200.0f, 6.0f, 4.0f, kAfternoon); }
void prepare_base_door_night() { look(from_base(3, 37), 200.0f, 6.0f, 4.0f, kMidnight); }
void prepare_base_corridor() { look(from_base(9, 21), 235.0f, 10.0f, 4.0f, kAfternoon); }
void prepare_base_tanks() { look(from_base(21, 9), 300.0f, 10.0f, 5.0f, kAfternoon); }
void prepare_base_greenhouse() { look(from_base(24, -8), 210.0f, 10.0f, 5.0f, kAfternoon); }
void prepare_base_workshop() { look(from_base(-24, 9), 32.0f, 10.0f, 5.0f, 0.38f); }
void prepare_base_above() {
    look(from_base(0, 46), 180.0f, 32.0f, 9.0f, kAfternoon);
    g_player.pos_y += 26.0f;
    g_player.on_ground = false;
    reset_player_physics_runtime(true);
}
void hover() { simulate_key(KEY_SPACE, true); }

// ============= Modulos =============
// Lado a lado ao sul da base, de frente para ela como em qualquer vaga; o jogador ao lado da' a escala.

constexpr Block kModuleBlocks[] = {Block::SolarPanel, Block::EnergyGenerator, Block::WaterExtractor, Block::OxygenGenerator, Block::Greenhouse,
                                   Block::Workshop, Block::CO2Factory, Block::Habitat, Block::TerraformerBeacon};

void install(Spot spot, Block type, ModuleStatus status = ModuleStatus::Active, bool upgraded = false) {
    g_world->set(spot.x, spot.z, type);
    Module module;
    module.type = type;
    module.x = spot.x;
    module.y = spot.z;
    module.status = status;
    if (status == ModuleStatus::Damaged) module.health = 0.0f;
    module.upgraded = upgraded;
    g_modules.push_back(module);
}

Spot module_field() { return nearest_open_ground(from_base(0, 62), 9); }

template <int kIndex>
void prepare_module() {
    const Spot at = module_field();
    install(at, kModuleBlocks[kIndex]);
    look({at.x - 2, at.z - 2}, 0.0f, 12.0f, 1.8f, kAfternoon);
}

void prepare_module_row() {
    const Spot at = module_field();
    for (int i = 0; i < 9; ++i) install({at.x - 8 + 2 * i, at.z}, kModuleBlocks[i]);
    look({at.x, at.z - 6}, 0.0f, 14.0f, 5.0f, kAfternoon);
}
void prepare_module_row_night() {
    prepare_module_row();
    g_day_time = kDayLength * kMidnight;
}
void prepare_module_damaged() {
    const Spot at = module_field();
    for (int i = 0; i < 9; ++i) install({at.x - 8 + 2 * i, at.z}, kModuleBlocks[i], ModuleStatus::Damaged);
    look({at.x, at.z - 6}, 0.0f, 14.0f, 5.0f, kAfternoon);
}
void prepare_module_building() {
    const Spot at = module_field();
    const Block types[] = {Block::Habitat, Block::EnergyGenerator, Block::TerraformerBeacon, Block::Greenhouse};
    const float done[] = {0.08f, 0.40f, 0.65f, 0.92f};
    for (int i = 0; i < 4; ++i) {
        g_build_slots.push_back({at.x - 3 + 2 * i, at.z, Block::Air, "Slot"});
        g_construction_queue.push_back({types[i], (int)g_build_slots.size() - 1, 4000.0f * (1.0f - done[i]), 4000.0f, true});
    }
    look({at.x, at.z - 3}, 0.0f, 14.0f, 3.6f, kAfternoon);
}
void prepare_module_upgraded() {
    const Spot at = module_field();
    install({at.x - 1, at.z}, Block::OxygenGenerator);
    install({at.x + 1, at.z}, Block::OxygenGenerator, ModuleStatus::Active, true);
    look({at.x, at.z - 3}, 0.0f, 12.0f, 3.0f, kAfternoon);
}

// ============= Campanha =============

using campaign::Site;

// A `right`/`front` metros do lugar, no referencial de quem olha da base para ele, com a camera voltada
// para `aim_front` metros a' frente (negativo = atras) do objeto.
void look_at_site(Site site, float right, float front, float aim_right, float aim_front, float pitch, float distance, float day) {
    const campaign::SitePos at = campaign::site(site);
    const float yaw = std::atan2((float)g_base_x - at.x, (float)g_base_y - at.z), s = std::sin(yaw), c = std::cos(yaw);
    auto place = [&](float r, float f) {
        return Spot{at.x + (int)std::lround(r * c + f * s), at.z + (int)std::lround(-r * s + f * c)};
    };
    const Spot stand = place(right, front);
    look(stand, heading_between(stand, place(aim_right, aim_front)), pitch, distance, day);
}

void campaign_at(int mission, int step) {
    campaign::start_new_game();
    campaign::jump_to(mission, step);
    ui::hud_reiniciar();
}

void prepare_aurora() { campaign_at(2, 1); look_at_site(Site::Aurora, 3.0f, 4.0f, 0.0f, -4.6f, 10.0f, 3.5f, kNoon); }
void prepare_aurora_left() { campaign_at(2, 1); look_at_site(Site::Aurora, -7.0f, -1.0f, -2.5f, -4.6f, 8.0f, 3.0f, kNoon); }
void prepare_aurora_right() { campaign_at(2, 1); look_at_site(Site::Aurora, 8.0f, -1.5f, 2.0f, -4.6f, 8.0f, 3.0f, kNoon); }
void prepare_aurora_back() { campaign_at(2, 1); look_at_site(Site::Aurora, 4.0f, -11.0f, 0.0f, -4.6f, 10.0f, 3.5f, kNoon); }
void prepare_recorder() { campaign_at(2, 1); look_at_site(Site::Aurora, 1.0f, 3.0f, 1.6f, 0.0f, 10.0f, 1.8f, kNoon); }
void prepare_lander() { campaign_at(0, 1); look_at_site(Site::Lander, 4.0f, -4.0f, 0.0f, 0.0f, 10.0f, 4.0f, kNoon); }
void prepare_cargo() { campaign_at(1, 1); look_at_site(Site::Cargo, 2.6f, 2.8f, 0.0f, 0.0f, 12.0f, 3.2f, kNoon); }
void prepare_panel() { campaign_at(0, 5); look_at_site(Site::Panel, 1.0f, -3.0f, -1.6f, 0.0f, 8.0f, 2.0f, 0.42f); }
void prepare_post() { campaign_at(3, 1); look_at_site(Site::Post1, 1.6f, 3.6f, 0.0f, 0.0f, 2.0f, 3.4f, kNoon); }

// ============= Equipamento e rover =============

Spot open_field() { return nearest_open_ground(from_base(0, 60), 7); }

template <int kLevel>
void prepare_pistol() {
    look(open_field(), 90.0f, 6.0f, 2.4f, kAfternoon);
    g_camera.yaw = 90.0f - 62.0f;
    g_selected = Block::LaserPistol;
    g_inventory[(int)Block::LaserPistol] = kLevel;
}
void aim() { simulate_mouse_button(MOUSE_BUTTON_RIGHT, true); }

// O equipamento sozinho, cinco vezes maior, em cima do chao: para conferir a malha.
void prepare_gear_bench() {
    const Spot at = open_field();
    const float y = terrain_surface_y(*g_world, (float)at.x, (float)at.z);
    const char* names[] = {"pistol_mk1", "pistol_mk2", "pistol_mk3", "drill"};
    for (int i = 0; i < 4; ++i) {
        PropStatue statue{names[i], prop_place({(float)at.x + (i % 2 ? 0.4f : 3.0f), y + (i < 2 ? 1.75f : 0.65f), (float)at.z + 1.0f}, 1.9f)};
        statue.place.scale = 5.0f;
        g_prop_statues.push_back(statue);
    }
    look({at.x - 1, at.z - 2}, 0.0f, 6.0f, 2.2f, kAfternoon);
}

void park_rover(float heading, float camera_heading) {
    const Spot at = open_field();
    const float y = terrain_surface_y(*g_world, (float)at.x, (float)at.z);
    g_prop_statues.push_back({"rover", prop_place({(float)at.x, y, (float)at.z}, heading * (kPi / 180.0f))});
    g_prop_statues.back().place.look.dust = 0.35f;
    const float r = camera_heading * (kPi / 180.0f);
    look({at.x - (int)std::lround(std::sin(r) * 4.0f) + (int)std::lround(std::cos(r) * 2.0f),
          at.z - (int)std::lround(std::cos(r) * 4.0f) - (int)std::lround(std::sin(r) * 2.0f)}, camera_heading, 12.0f, 3.2f, kAfternoon);
}
void prepare_rover_front() { park_rover(215.0f, 0.0f); }
void prepare_rover_back() { park_rover(35.0f, 0.0f); }
void prepare_rover_side() { park_rover(90.0f, 0.0f); }

}  // namespace

void add_prop_scenes(std::vector<VerifyScene>& scenes) {
    const VerifyScene added[] = {
        {"obj_base",               "a base inteira, de tres quartos",                   prepare_base_three_quarters},
        {"obj_base_norte",         "a base pelo norte: controle, oficina e mastros",    prepare_base_north},
        {"obj_base_alto",          "a base de cima: domos, corredores e tanques",       prepare_base_above, hover},
        {"obj_base_porta",         "a eclusa principal de perto",                       prepare_base_door},
        {"obj_base_porta_noite",   "a eclusa de noite, janelas acesas",                 prepare_base_door_night},
        {"obj_base_corredor",      "corredor e domo de perto",                          prepare_base_corridor},
        {"obj_base_tanques",       "tanques de pressao e mastro",                       prepare_base_tanks},
        {"obj_base_estufa",        "a estufa da base",                                  prepare_base_greenhouse},
        {"obj_base_oficina",       "a oficina da base",                                 prepare_base_workshop},
        {"obj_modulos",            "os 9 modulos em fila",                              prepare_module_row},
        {"obj_modulos_noite",      "os 9 modulos em fila, de noite",                    prepare_module_row_night},
        {"obj_modulos_danificados", "os 9 modulos danificados",                         prepare_module_damaged},
        {"obj_modulos_obra",       "obras em 8, 40, 65 e 92 por cento",                 prepare_module_building},
        {"obj_modulo_aprimorado",  "gerador de oxigenio comum e aprimorado",            prepare_module_upgraded},
        {"obj_mod_solar",          "painel solar",                                      prepare_module<0>},
        {"obj_mod_gerador",        "gerador de energia",                                prepare_module<1>},
        {"obj_mod_agua",           "extrator de agua",                                  prepare_module<2>},
        {"obj_mod_oxigenio",       "gerador de oxigenio",                               prepare_module<3>},
        {"obj_mod_estufa",         "estufa",                                            prepare_module<4>},
        {"obj_mod_oficina",        "oficina",                                           prepare_module<5>},
        {"obj_mod_co2",            "fabrica de CO2",                                    prepare_module<6>},
        {"obj_mod_habitat",        "habitat",                                           prepare_module<7>},
        {"obj_mod_terraformador",  "terraformador",                                     prepare_module<8>},
        {"obj_aurora",             "destroco da Aurora, de quem chega",                 prepare_aurora},
        {"obj_aurora_esq",         "destroco da Aurora, ponta esquerda",                prepare_aurora_left},
        {"obj_aurora_dir",         "destroco da Aurora, ponta direita",                 prepare_aurora_right},
        {"obj_aurora_costas",      "destroco da Aurora, por tras",                      prepare_aurora_back},
        {"obj_caixa_preta",        "caixa-preta no suporte",                            prepare_recorder},
        {"obj_modulo_caido",       "capsula de pouso caida",                            prepare_lander},
        {"obj_carga",              "capsula de carga",                                  prepare_cargo},
        {"obj_painel",             "painel da eclusa",                                  prepare_panel},
        {"obj_poste",              "poste de perimetro",                                prepare_post},
        {"obj_pistola_1",          "pistola Mk I na mao",                               prepare_pistol<1>, aim},
        {"obj_pistola_2",          "pistola Mk II na mao",                              prepare_pistol<2>, aim},
        {"obj_pistola_3",          "pistola Mk III na mao",                             prepare_pistol<3>, aim},
        {"obj_equipamento",        "pistolas e ferramenta, ampliadas",                  prepare_gear_bench},
        {"obj_rover_frente",       "rover, de frente",                                  prepare_rover_front},
        {"obj_rover_tras",         "rover, por tras",                                   prepare_rover_back},
        {"obj_rover_lado",         "rover, de lado",                                    prepare_rover_side},
    };
    scenes.insert(scenes.end(), std::begin(added), std::end(added));
}
