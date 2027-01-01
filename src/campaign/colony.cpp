#include "campaign/colony.h"

#include "game_state.h"
#include "inventory_crafting.h"
#include "modules_building.h"
#include "session_state.h"
#include "ui/hud.h"

#include <algorithm>
#include <array>

extern bool g_victory;
extern TerraPhase g_phase;

namespace colony {
namespace {

constexpr GoalText kTexts[kGoals] = {
    {"Restabelecer energia", "Construa um Painel solar ou Gerador de energia"},
    {"Encontrar água", "Construa um Extrator de água"},
    {"Respirar", "Construa um Gerador de oxigênio"},
    {"Ampliar a rede", "Mantenha dois módulos de energia"},
    {"Energia contínua", "Construa um Gerador de energia"},
    {"Semear a colônia", "Construa uma Estufa (água e energia)"},
    {"Manutenção", "Construa uma Oficina"},
    {"Abrigo", "Construa um Habitat"},
    {"Despertar o planeta", "Fábrica de CO₂, Terraformador e Degelo"},
    {"Terraformar Marte", "Termine de terraformar com 6 tipos de módulo"},
    {"Expansão climática", "Construa três Terraformadores"},
    {"Aprimorar a colônia", "Aprimore 3 módulos (tecla R)"},
    {"Refinar um legado", "Produza 20 de Liga refinada (tecla G)"},
};
constexpr int kTerraformTypes = 6, kAlloyTarget = 20;

int g_goal = 0;
std::array<bool, kBlockTypeCount> g_built{};
SESSION_STATE(g_goal);
SESSION_STATE(g_built);

template <class Fn>
int count_modules(Fn&& matches) { return (int)std::count_if(g_modules.begin(), g_modules.end(), matches); }

int power_modules() {
    return count_modules([](const Module& m) { return m.type == Block::SolarPanel || m.type == Block::EnergyGenerator; });
}
int beacons() { return count_modules([](const Module& m) { return m.type == Block::TerraformerBeacon; }); }
int upgraded() { return count_modules([](const Module& m) { return m.upgraded; }); }

int distinct_types() {
    int types = 0;
    for (int i = 0; i < kBuildableCount; ++i) types += g_built[(size_t)kBuildables[i].type];
    return types;
}

bool reached(Goal goal) {
    switch (goal) {
        case Goal::FirstPower:      return ever_built(Block::SolarPanel) || ever_built(Block::EnergyGenerator);
        case Goal::WaterExtractor:  return ever_built(Block::WaterExtractor);
        case Goal::OxygenGenerator: return ever_built(Block::OxygenGenerator);
        case Goal::MorePower:       return power_modules() >= 2;
        case Goal::EnergyGenerator: return ever_built(Block::EnergyGenerator);
        case Goal::Greenhouse:      return ever_built(Block::Greenhouse) && g_greenhouse_output > 0.0f;   // construir e usar
        case Goal::Workshop:        return ever_built(Block::Workshop);
        case Goal::Habitat:         return ever_built(Block::Habitat);
        case Goal::AwakenPlanet:
            return ever_built(Block::CO2Factory) && ever_built(Block::TerraformerBeacon) && g_phase >= TerraPhase::Thawing;
        case Goal::Terraform:       return g_phase == TerraPhase::Terraformed && distinct_types() >= kTerraformTypes;
        case Goal::ThreeBeacons:    return beacons() >= 3;
        case Goal::UpgradeThree:    return upgraded() >= 3;
        case Goal::RefinedAlloy:    return g_inventory[(size_t)Block::RefinedAlloy] >= kAlloyTarget;
    }
    return false;
}

}  // namespace

const GoalText& text(int goal) { return kTexts[std::clamp(goal, 0, kGoals - 1)]; }
int current() { return g_goal; }
bool won() { return g_goal >= kMainGoals; }
bool legacy_done() { return g_goal >= kGoals; }

void reset() {
    g_goal = 0;
    g_built.fill(false);
}

void note_built(Block type) {
    if (type != Block::Air) g_built[(size_t)type] = true;
}
bool ever_built(Block type) { return g_built[(size_t)type]; }
const bool* built_snapshot() { return g_built.data(); }

void restore(int goal, const bool* built, int count) {
    g_goal = std::clamp(goal, 0, kGoals);
    g_built.fill(false);
    if (built) std::copy(built, built + std::min(count, kBlockTypeCount), g_built.begin());
}

std::string counter(int goal) {
    auto of = [](int have, int need) { return std::to_string(std::min(have, need)) + "/" + std::to_string(need); };
    switch ((Goal)goal) {
        case Goal::MorePower:    return of(power_modules(), 2);
        case Goal::ThreeBeacons: return of(beacons(), 3);
        case Goal::Terraform:    return of(distinct_types(), kTerraformTypes) + " tipos";
        case Goal::UpgradeThree: return of(upgraded(), 3);
        case Goal::RefinedAlloy: return of(std::max(0, g_inventory[(size_t)Block::RefinedAlloy]), kAlloyTarget);
        default:                 return {};
    }
}

void planet_saved() {
    g_goal = std::max(g_goal, kMainGoals);
    g_victory = true;
}

void update(bool quiet) {
    if (g_goal >= kGoals || !reached((Goal)g_goal)) return;
    if (!quiet) ui::campanha_anuncio({"Objetivo concluído", kTexts[g_goal].title, "", {}, true});
    ++g_goal;
    if (g_goal == kMainGoals) {
        g_victory = true;
        ui::campanha_anuncio({"Marte terraformado", "Você venceu", "Um planeta inteiro respira por sua causa.", {}, true});
    }
    if (g_goal == kGoals) ui::campanha_anuncio({"Legado completo", "A colônia prospera", "Muito além da terraformação.", {}, true});
}

}  // namespace colony
