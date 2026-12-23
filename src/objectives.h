#pragma once

#include "blocks.h"

#include <string>

// Ordered milestones. Completed milestones remain recorded in the save.
enum class ObjectiveId {
    BuildFirstPower = 0,
    BuildWaterExtractor,
    BuildOxygenGenerator,
    ExpandPower,
    BuildEnergyGenerator,
    GreenhouseRunning,
    BuildWorkshop,
    BuildHabitat,
    AwakenPlanet,
    TerraformComplete,
    BuildThreeBeacons,
    UpgradeThreeModules,
    BankRefinedAlloy,
};
constexpr int kMainObjectiveCount = 10;
constexpr int kObjectiveCount = 13;

struct ObjectiveDef {
    const char* title;
    const char* hint;
    Block related_module;  // Block::Air if this milestone isn't gated by a specific module unlock
};

const ObjectiveDef& objective_def(int index);
int objectives_current_index();      // 0..kObjectiveCount; == kObjectiveCount means all complete
bool objectives_all_complete();

// Call whenever the player actually places a module (both the queued-construction
// path and the instant-placement path in building_interaction.cpp call this).

// Texto de progresso da missao de indice `index`, ou "" quando ela nao tem contagem. O HUD so'
// concatena isto na linha de dica (padrao que o painel JA usava com unlock_progress_string e com o
// "(N/20)" da Liga Refinada, que agora sai daqui). O conhecimento de quantos/de que fica em
// objectives.cpp; ui_hud.cpp continua burro.
std::string objective_progress_string(int index);

void notify_module_built(Block type);

// Call once per tick (from update_modules, alongside update_phase()).
void update_objectives(float dt);

// New game / respawn-to-fresh-state.
void reset_objectives();

// While > 0, a one-time victory celebration overlay should be shown; counts down
// with dt inside update_objectives(). Replaces the old permanent g_victory overlay.
float objectives_victory_celebration_remaining();

// Trilho de legado (objetivos 10-12, pos-TerraformComplete) - mesmo padrao do par acima.
bool objectives_legacy_complete();               // g_current >= kObjectiveCount (13)
float objectives_legacy_celebration_remaining();

// ---- Save/load support ----
const bool* objectives_ever_built_snapshot();  // size kBlockTypeCount, read-only view for save_game
void objectives_load_state(int current_index, const bool* ever_built, int ever_built_count);
