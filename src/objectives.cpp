#include "objectives.h"
#include "ui/hud.h"

#include "game_state.h"
#include "modules_building.h"    // Module, g_modules (UpgradeThreeModules)
#include "inventory_crafting.h"  // g_inventory (BankRefinedAlloy)
#include "session_state.h"

#include <algorithm>
#include <array>
#include <string>

// g_terraform/g_victory/g_phase are still owned by main.cpp (already non-static there for
// other extracted modules, e.g. world.cpp) - same "own local extern" pattern used
// throughout this codebase's extraction stages.
extern float g_terraform;
extern bool g_victory;
extern TerraPhase g_phase;

static const ObjectiveDef kObjectives[kObjectiveCount] = {
    {"Restabelecer energia", "Construa um Painel solar ou Gerador de energia", Block::SolarPanel},
    {"Encontrar água", "Construa um Extrator de água", Block::WaterExtractor},
    {"Respirar", "Construa um Gerador de oxigênio", Block::OxygenGenerator},
    {"Ampliar a rede", "Mantenha dois módulos de energia", Block::SolarPanel},
    {"Energia contínua", "Construa um Gerador de energia", Block::EnergyGenerator},
    {"Semear a colônia", "Construa uma Estufa (água e energia)", Block::Greenhouse},
    {"Manutenção", "Construa uma Oficina", Block::Workshop},
    {"Abrigo", "Construa um Habitat", Block::Habitat},
    {"Despertar o planeta", "Fábrica de CO₂, Terraformador e Degelo", Block::CO2Factory},
    {"Terraformar Marte", "Termine de terraformar com 6 tipos de módulo", Block::Air},
    // Trilho de legado (pos-vitoria) - ver comentario em objectives.h.
    {"Expansão climática", "Construa três Terraformadores", Block::TerraformerBeacon},
    {"Aprimorar a colônia", "Aprimore 3 módulos (tecla R)", Block::Air},
    {"Refinar um legado", "Produza 20 de Liga refinada (tecla G)", Block::Air},
};

static int g_current = 0;
static std::array<bool, kBlockTypeCount> g_ever_built = {};
SESSION_STATE(g_current);
SESSION_STATE(g_ever_built);

const ObjectiveDef& objective_def(int index) {
    index = std::clamp(index, 0, kObjectiveCount - 1);
    return kObjectives[index];
}

int objectives_current_index() { return g_current; }
// Preserva a semantica original ("os 10 objetivos principais estao completos") pros 3
// call sites externos que dependem dela (ui_hud.cpp mostra o overlay de vitoria,
// save_load.cpp restaura g_victory, world.cpp dispara o toast de mudanca de fase) -
// nenhum deles deve esperar ate os 13 (legado) pra disparar.
bool objectives_all_complete() { return g_current >= kMainObjectiveCount; }
bool objectives_legacy_complete() { return g_current >= kObjectiveCount; }

void notify_module_built(Block type) {
    if (type == Block::Air) return;
    g_ever_built[(size_t)type] = true;
}

void reset_objectives() {
    g_current = 0;
    g_ever_built.fill(false);
}

const bool* objectives_ever_built_snapshot() { return g_ever_built.data(); }

void objectives_load_state(int current_index, const bool* ever_built, int ever_built_count) {
    g_current = std::clamp(current_index, 0, kObjectiveCount);
    g_ever_built.fill(false);
    if (ever_built) {
        int n = std::min(ever_built_count, (int)kBlockTypeCount);
        for (int i = 0; i < n; ++i) g_ever_built[(size_t)i] = ever_built[i];
    }
}

// Quantos TIPOS DISTINTOS de modulo o jogador ja construiu ao menos uma vez. Deriva de g_ever_built,
// que e' monotonico e ja salvo (v7) - de proposito NAO usa g_modules.size(): aquele vetor e'
// reconstruido a partir dos tiles do mundo a cada load e DIMINUI se um modulo for destruido, o que
// faria a missao final poder "desconcluir".
static int distinct_modules_built() {
    static const Block kCountable[] = {
        Block::SolarPanel, Block::EnergyGenerator, Block::WaterExtractor, Block::OxygenGenerator,
        Block::Greenhouse, Block::CO2Factory, Block::Habitat, Block::Workshop,
        Block::TerraformerBeacon,
    };
    int n = 0;
    for (Block b : kCountable) {
        if (g_ever_built[(size_t)b]) ++n;
    }
    return n;
}

static constexpr int kTerraformModuleTypes = 6;
static constexpr int kLegacyAlloyTarget = 20;

static bool check_objective(int index) {
    switch ((ObjectiveId)index) {
        case ObjectiveId::BuildFirstPower:
            return g_ever_built[(size_t)Block::SolarPanel] || g_ever_built[(size_t)Block::EnergyGenerator];
        case ObjectiveId::BuildWaterExtractor:   return g_ever_built[(size_t)Block::WaterExtractor];
        case ObjectiveId::BuildOxygenGenerator:  return g_ever_built[(size_t)Block::OxygenGenerator];
        case ObjectiveId::ExpandPower: {
            int count = 0;
            for (const Module& m : g_modules)
                if (m.type == Block::SolarPanel || m.type == Block::EnergyGenerator) ++count;
            return count >= 2;
        }
        case ObjectiveId::BuildEnergyGenerator:   return g_ever_built[(size_t)Block::EnergyGenerator];
        // Construir E usar: g_greenhouse_output > 0 exige estufa nao-danificada COM agua e energia.
        // Como a missao trava ao concluir, uma estufa que depois pare por falta de agua nao desfaz.
        case ObjectiveId::GreenhouseRunning:
            return g_ever_built[(size_t)Block::Greenhouse] && g_greenhouse_output > 0.0f;
        case ObjectiveId::BuildWorkshop:         return g_ever_built[(size_t)Block::Workshop];
        case ObjectiveId::BuildHabitat:          return g_ever_built[(size_t)Block::Habitat];
        case ObjectiveId::AwakenPlanet:
            return g_ever_built[(size_t)Block::CO2Factory] &&
                   g_ever_built[(size_t)Block::TerraformerBeacon] &&
                   (int)g_phase >= (int)TerraPhase::Thawing;
        case ObjectiveId::TerraformComplete:
            return g_phase == TerraPhase::Terraformed &&
                   distinct_modules_built() >= kTerraformModuleTypes;
        case ObjectiveId::BuildThreeBeacons: {
            int count = 0;
            for (const Module& m : g_modules) if (m.type == Block::TerraformerBeacon) ++count;
            return count >= 3;
        }
        case ObjectiveId::UpgradeThreeModules: {
            int upgraded = 0;
            for (const Module& m : g_modules) {
                if (m.upgraded) ++upgraded;
            }
            return upgraded >= 3;
        }
        case ObjectiveId::BankRefinedAlloy:
            return g_inventory[(size_t)Block::RefinedAlloy] >= kLegacyAlloyTarget;
    }
    return false;
}

// Ver o comentario da declaracao em objectives.h. String vazia = missao sem contagem.
std::string objective_progress_string(int index) {
    auto frac = [](int have, int need) {
        return std::to_string(std::min(have, need)) + "/" + std::to_string(need);
    };
    switch ((ObjectiveId)index) {
        case ObjectiveId::ExpandPower: {
            int count = 0;
            for (const Module& m : g_modules)
                if (m.type == Block::SolarPanel || m.type == Block::EnergyGenerator) ++count;
            return frac(count, 2);
        }
        case ObjectiveId::BuildThreeBeacons: {
            int count = 0;
            for (const Module& m : g_modules) if (m.type == Block::TerraformerBeacon) ++count;
            return frac(count, 3);
        }
        case ObjectiveId::TerraformComplete:
            return frac(distinct_modules_built(), kTerraformModuleTypes) + " tipos";
        case ObjectiveId::UpgradeThreeModules: {
            int upgraded = 0;
            for (const Module& m : g_modules) {
                if (m.upgraded) ++upgraded;
            }
            return frac(upgraded, 3);
        }
        case ObjectiveId::BankRefinedAlloy:
            return frac(std::max(0, g_inventory[(int)Block::RefinedAlloy]), kLegacyAlloyTarget);
        default:
            return std::string();
    }
}

void update_objectives(float dt) {
    if (g_current >= kObjectiveCount) return;
    if (!check_objective(g_current)) return;

    ui::campanha_anuncio({"Missão concluída", kObjectives[g_current].title, "", {}, true});
    ++g_current;

    if (g_current == kMainObjectiveCount) {
        g_victory = true;
        ui::campanha_anuncio({"Fim de jogo", "Marte terraformado", "Você venceu.", {}, true});
    }

    if (g_current == kObjectiveCount) {
        ui::campanha_anuncio({"Legado completo", "A colônia prospera", "Muito além da terraformação.", {}, true});
    }
}
