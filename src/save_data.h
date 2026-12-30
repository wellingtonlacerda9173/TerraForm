#pragma once

// Interno ao save: o que foi lido de um arquivo, antes de tocar na partida. So' save_load.cpp troca o
// estado do jogo, e so' depois de o arquivo inteiro ter sido lido e validado.

#include "campaign/campaign.h"
#include "config_types.h"   // CameraConfig, MiniMapRuntime, MapWaypoint
#include "game_state.h"     // UnlockProgress
#include "math_core.h"      // Vec2
#include "modules_building.h"   // ConstructionJob
#include "save_format.h"
#include "vehicle/rover.h"
#include "world.h"

#include <array>
#include <iosfwd>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

extern float g_energy, g_water_res, g_oxygen, g_food;   // em desuso, ainda gravados
extern float g_day_time, g_temperature, g_co2_level, g_atmosphere, g_terraform, g_suit_integrity;
extern float g_base_energy, g_base_water, g_base_oxygen, g_base_food, g_base_integrity;
extern float g_player_oxygen, g_player_water, g_player_food;   // tanques do traje
extern int g_base_x, g_base_y;
extern TerraPhase g_phase;
extern UnlockProgress g_unlocks;
extern MiniMapRuntime g_minimap;
extern CameraConfig g_camera_cfg;

// A obra guarda o tile da vaga: o indice em g_build_slots muda quando as vagas sao reconstruidas.
struct SavedJob {
    ConstructionJob job;
    int x = 0, y = 0;
};

struct SavedHealth {
    int x = 0, y = 0;
    float health = 100.0f;
};

struct SaveData {
    std::unique_ptr<World> world;
    int terrain_layers = 0;   // bit por camada obrigatoria lida (solo, relevo, objetos)

    Vec2 pos{}, vel{};
    int hp = 100;
    float rotation = 180.0f;
    int selected = (int)Block::Dirt;
    std::array<int, kBlockTypeCount> inventory{};
    float suit_integrity = 100.0f;
    float jetpack_fuel = 100.0f;
    float tank_oxygen = 100.0f, tank_water = 100.0f, tank_food = 100.0f;

    float old_energy = 0.0f, old_water = 100.0f, old_oxygen = 100.0f, old_food = 100.0f;
    float day_time = 0.0f, temperature = -60.0f, co2_level = 0.0f, atmosphere = 5.0f, terraform = 0.0f;
    int phase = 0;
    bool has_sea_level = false;
    int sea_level = 0;
    int base_x = 0, base_y = 0;
    float base_energy = 50.0f, base_water = 50.0f, base_oxygen = 50.0f, base_food = 50.0f;   // partida nova
    float base_integrity = 100.0f;
    UnlockProgress unlocks{};

    float cam_distance = g_camera_cfg.spawn_distance, cam_yaw = g_camera_cfg.spawn_yaw;
    float cam_pitch = g_camera_cfg.spawn_pitch, cam_sensitivity = 0.25f;

    std::vector<uint8_t> explored;   // vazio = revelar so' o redor da base
    std::vector<MapWaypoint> waypoints;
    int objective = 0;
    std::optional<campaign::Progress> campaign;   // save anterior a' campanha nao tem
    std::array<bool, kBlockTypeCount> ever_built{};
    int creature_kills = 0;
    bool poi_found = false;
    std::vector<std::pair<int, int>> upgraded;
    std::vector<SavedHealth> damaged;
    std::vector<SavedJob> jobs;
    rover::Saved rover;              // save sem o bloco: ele aparece na vaga quando for a hora
};

void write_blocks(SaveWriter& out);                        // save_blocks.cpp
bool read_blocks(SaveReader& in, SaveData& data);
bool read_block_summary(std::istream& file, SaveSummary& summary);

bool read_legacy(SaveReader& in, const SaveHeader& header, SaveData& data);   // save_legacy.cpp: v1 a v12
bool read_legacy_summary(std::istream& file, const SaveHeader& header, SaveSummary& summary);

// Pecas que os dois leitores usam.
void read_waypoints(SaveReader& in, SaveData& data);
void read_stacks(SaveReader& in, World& world);
void read_terrain(const char* ground, const char* heights, const char* tiles, World& world);
