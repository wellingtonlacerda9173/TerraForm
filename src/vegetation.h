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

// ---- Para a campanha: os farois da missao 12 ----
//
// Chamar uma vez por quadro para cada farol, com `lit` tirado do progresso que a campanha ja' grava:
//
//     const bool lit = !story() || mission > kBeacons || (mission == kBeacons && site_used(lighthouse));
//     vegetation::beacon(i, {(float)at.x, (float)at.z}, lit);        // i de 0 a 2
//
// Nada disto vai para o save. Farol que acende durante a partida faz brotar do pe' dele para fora, ate'
// kBeaconRadius metros em kBeaconSeconds; farol que o mundo ja' traz aceso (jogo carregado) aparece pronto. Vale em
// qualquer fase do planeta. Dentro do circulo nada nasce em rocha, agua funda, lava, construcao ou objeto da campanha.
constexpr float kBeaconRadius = 70.0f, kBeaconSeconds = 45.0f;
void beacon(int index, Vec2 at, bool lit);

// A mancha que o farol usa, para quem precisar de outro raio ou ritmo: de 0 a `radius` em `seconds`, ja' passados
// `elapsed`. `patch`: 0 a kMaxPatches - 1; chamar de novo com o mesmo troca a anterior.
void spread_from(int patch, Vec2 center, float radius, float seconds, float elapsed = 0.0f);
void clear_patch(int patch);

// Uma vez por quadro. Mundo novo ou recarregado ja' comeca no ponto certo; depois disso muda devagar.
void update(float dt);

// Modo de verificacao e testes: prende o valor do planeta neste mundo.
void hold_planet(float amount);

// Onde nada brota: o patio da base com as vagas dos modulos, a frente das portas, a vaga do rover, o distrito dos
// interiores e o pe' de cada objeto da campanha. Bloco construido fora daqui ja' afasta as plantas (terrain/plants.h).
std::vector<terrain::KeepClear> keep_clear();

}  // namespace vegetation
