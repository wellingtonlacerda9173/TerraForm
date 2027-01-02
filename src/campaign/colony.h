#pragma once

// Metas de longo prazo da colonia, do primeiro painel ao planeta terraformado. Valem no jogo livre,
// como objetivo secundario; durante a historia andam caladas. Tambem guardam o que ja' foi construido
// alguma vez, que nao volta atras quando um modulo se perde.

#include "blocks.h"

#include <string>

namespace colony {

enum class Goal {
    FirstPower, WaterExtractor, OxygenGenerator, MorePower, EnergyGenerator, Greenhouse, Workshop, Habitat,
    AwakenPlanet, Terraform,
    ThreeBeacons, UpgradeThree, RefinedAlloy   // legado: depois da vitoria
};
constexpr int kMainGoals = 10, kGoals = 13;

struct GoalText { const char* title; const char* hint; };
const GoalText& text(int goal);
std::string counter(int goal);        // "1/2"; vazio = sem contagem

int current();                        // kGoals = todas cumpridas
bool won();                           // o planeta foi terraformado
bool legacy_done();

void reset();
void note_built(Block type);
bool ever_built(Block type);
const bool* built_snapshot();         // kBlockTypeCount valores, para o save
void restore(int goal, const bool* built, int count);

void update(bool quiet);              // quiet: avanca sem anunciar
void planet_saved();                  // a campanha terraformou o planeta: daqui em diante so' as metas de legado

}  // namespace colony
