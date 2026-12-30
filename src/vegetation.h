#pragma once

#include "math_core.h"
#include "terrain/plants.h"

#include <array>
#include <vector>

enum class TerraPhase;

// ============= Vegetacao: quanto o planeta ja' brotou =============
// Um numero de 0 (nada) a 1 (campo e arvores adultas) para o planeta, tirado da fase, da temperatura e da
// atmosfera, mais ate' kMaxPatches manchas em volta de pontos, que a campanha liga. Cada planta tem a hora dela
// de brotar nessa escala (terrain/plants.h): musgo, capim, samambaia, arbusto, arvore.
// Regra do dono: nada de vegetacao antes da terraformacao. Antes da fase Habitavel o numero do planeta e' 0.
namespace vegetation {

constexpr int kMaxPatches = 4;

// Como esta' neste instante: `front` e' ate' onde ja' brotou, e a planta amadurece `band` metros atras dela.
struct Patch { float x = 0.0f, z = 0.0f, front = 0.0f, band = 1.0f; };

struct Growth {
    float planet = 0.0f;
    std::array<Patch, kMaxPatches> patches{};
    float wind = 0.0f;                      // 0 parado, 1 ventania
    Vec2 heading{1.0f, 0.0f};
    Vec3 walker{};                          // pes do jogador: o capim abre caminho

    bool any() const;
};
const Growth& growth();

// O mesmo calculo de growth.glsl, para um ponto do mapa.
float growth_at(const Growth& growth, float x, float z);

// Aonde a vegetacao do planeta tende com este clima. Funcao pura: carregar um save da' o mesmo valor.
float target_for(TerraPhase phase, float temperature, float atmosphere);

// Missao 12 (os farois): faz brotar em volta de `center`, com o raio indo de 0 a `radius` em `seconds`. Vale em
// qualquer fase, porque a chamada ja' e' o acontecimento. `patch`: 0 a kMaxPatches - 1, um por farol; chamar de
// novo com o mesmo troca o anterior. Nao vai para o save: ao carregar, chamar outra vez, depois de g_world
// existir, com `elapsed` = segundos desde que o farol acendeu (ou `seconds`, se ja' terminou).
void spread_from(int patch, Vec2 center, float radius, float seconds, float elapsed = 0.0f);
void clear_patch(int patch);

// Uma vez por quadro. Mundo novo ou recarregado ja' comeca no ponto certo; depois disso muda devagar.
void update(float dt);

// Modo de verificacao e testes: prende o valor do planeta neste mundo.
void hold_planet(float amount);

// Onde a base nao deixa brotar: o patio, a frente das portas e o distrito dos interiores.
std::vector<terrain::KeepClear> base_keep_clear();

}  // namespace vegetation
