#include "creatures/internal.h"

#include "game_state.h"

// Tabelas das criaturas. Acrescentar um tipo e' acrescentar uma linha em cada uma.

extern GameSettings g_settings;

namespace {

// BALANCEAMENTO calibrado contra os niveis da pistola (combat.cpp) e contra max_speed do jogador = 4.8.
// O dano por tiro no corpo e' max(1, dano_arma - defense), entao DEFESA pune arma fraca de forma
// nao-linear, e e' ai' que o aprimoramento da pistola aparece:
//
//              def  HP  | Mk I (10, 0.33s)   | Mk II (16, 0.24s)  | Mk III (24, 0.16s)
//   Crawler      0   20 |  2 tiros  0.33s    |  2 tiros  0.24s    |  1 tiro
//   Stalker      2   55 |  7 tiros  1.98s    |  4 tiros  0.72s    |  3 tiros  0.32s
//   Brute        5  150 | 30 tiros  9.57s    | 14 tiros  3.12s    |  8 tiros  1.12s
//   Alpha        7  240 | 80 tiros 26.07s    | 27 tiros  6.24s    | 15 tiros  2.24s
//
// O ponto fraco ignora a defesa e vale o dobro: a Mk I leva 12 tiros no nucleo do Alfa em vez de 80.
//
// VELOCIDADE contra 4.8 do jogador: Rastejador 5.4 ALCANCA, Alfa 4.3 quase, do Espreitador (3.9) da' para
// fugir e o Bruto (2.1) fica para tras - ate' investir. E' o que faz cada encontro pedir outra decisao.
const EnemyArchetype kArchetypes[kAllEnemyTypes] = {
    { "Rastejador",
      /*hp*/ 20, /*def*/ 0, /*dmg*/ 3, /*range*/ 1.0f, /*atk_cd*/ 0.9f,
      /*windup*/ 0.42f,        // a tabela dizia 0.15, mas o golpe sempre usou 0.42: agora esta' num lugar so'
      /*flinch*/ 1.0f,
      /*ranged*/ 0, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
      /*wander*/ 2.0f, /*chase*/ 5.4f, /*detect*/ 16.0f, /*keep*/ 0.0f, /*accel*/ 16.0f, /*turn*/ 7.0f,
      /*scale*/ 0.72f, 1.00f,0.74f,0.34f,/*elite*/ false, HitSoundClass::Light, 1.35f },

    { "Espreitador",
      /*hp*/ 55, /*def*/ 2, /*dmg*/ 7, /*range*/ 1.4f, /*atk_cd*/ 1.5f, /*windup*/ 0.35f, /*flinch*/ 0.7f,
      // DARDO: reto, rapido, alcance longo. Dano menor que o do golpe: e' o preco de atacar de longe.
      /*ranged*/ 5, 15.0f, 2.5f, 2.6f, 0.45f, 16.0f, 0.0f, 0.16f,
      /*wander*/ 1.4f, /*chase*/ 3.9f, /*detect*/ 20.0f, /*keep*/ 4.5f, /*accel*/ 9.0f, /*turn*/ 4.2f,
      /*scale*/ 1.90f, 1.00f,0.80f,0.46f,/*elite*/ false, HitSoundClass::Light, 0.95f },

    { "Bruto",
      /*hp*/ 150, /*def*/ 5, /*dmg*/ 16, /*range*/ 1.9f, /*atk_cd*/ 2.6f, /*windup*/ 0.80f, /*flinch*/ 0.12f,
      // CARGA EM ARCO: lenta e anunciada. Manter distancia do bicho lento custa, mas da' para desviar
      // andando de lado.
      /*ranged*/ 12, 19.0f, 4.5f, 4.5f, 1.10f, 11.0f, 9.0f, 0.34f,
      /*wander*/ 0.8f, /*chase*/ 2.1f, /*detect*/ 13.0f, /*keep*/ 0.0f, /*accel*/ 2.6f, /*turn*/ 1.4f,
      /*scale*/ 1.80f, 1.00f,0.62f,0.20f, /*elite*/ false, HitSoundClass::Armored, 0.62f },

    { "Alfa",
      /*hp*/ 240, /*def*/ 7, /*dmg*/ 22, /*range*/ 2.2f, /*atk_cd*/ 1.8f, /*windup*/ 0.55f, /*flinch*/ 0.06f,
      /*ranged*/ 0, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
      /*wander*/ 1.6f, /*chase*/ 4.3f, /*detect*/ 24.0f, /*keep*/ 0.0f, /*accel*/ 5.5f, /*turn*/ 2.6f,
      /*scale*/ 2.75f, 1.00f,0.85f,0.35f, /*elite*/ true, HitSoundClass::Armored, 0.48f },

    // Vida e dano dos golpes do Guardiao estao em boss.cpp, por fase.
    { "O Guardião",
      /*hp*/ 4200, /*def*/ 4, /*dmg*/ 24, /*range*/ 5.0f, /*atk_cd*/ 2.4f, /*windup*/ 1.10f, /*flinch*/ 0.0f,
      /*ranged*/ 0, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
      /*wander*/ 1.6f, /*chase*/ 2.6f, /*detect*/ 90.0f, /*keep*/ 0.0f, /*accel*/ 1.6f, /*turn*/ 0.8f,
      /*scale*/ 8.0f, 1.00f,0.62f,0.25f,/*elite*/ true, HitSoundClass::Armored, 0.30f },
};

using creatures::Habits;
const Habits kHabits[kAllEnemyTypes] = {
    // corpo  sobe   desce  objeto vau    olhos  alcance cone   de lado memoria cabeca fraco
    {  0.34f, 1.80f, 2.50f, 0.60f, 0.25f, 0.28f, 1.25f,  0.35f, 0.75f,  7.0f,  1.25f, 2.0f },
    {  0.42f, 1.10f, 1.60f, 0.60f, 0.60f, 1.80f, 1.75f, -0.25f, 0.85f,  9.0f,  1.25f, 2.0f },
    // O golpe do Bruto pegava em volta inteira; agora ele e' vulneravel pelas costas e so' alcanca a frente.
    {  0.85f, 0.90f, 1.20f, 0.40f, 0.80f, 1.15f, 3.13f,  0.00f, 0.15f,  7.0f,  1.00f, 2.0f },
    {  0.90f, 1.20f, 1.80f, 0.60f, 1.20f, 2.10f, 2.75f,  0.35f, 0.25f, 11.0f,  1.25f, 2.0f },
    {  2.60f, 1.80f, 1.80f, 1.10f, 2.50f, 7.00f, 7.00f,  0.40f, 0.30f, 99.0f,  1.00f, 2.0f },
};

}  // namespace

const EnemyArchetype& enemy_archetype(EnemyType t) { return kArchetypes[std::clamp((int)t, 0, kAllEnemyTypes - 1)]; }

namespace creatures {

const Habits& habits_of(EnemyType type) { return kHabits[(int)type]; }

float difficulty_scale() {
    static const float kScale[] = {0.70f, 1.00f, 1.35f};
    return kScale[std::clamp(g_settings.difficulty, 0, 2)];
}

float facing(const Creature& c, float x, float z) {
    const float dx = x - c.x, dz = z - c.z, d = std::hypot(dx, dz);
    return d < 0.05f ? 1.0f : (dx*std::cos(c.yaw) + dz*std::sin(c.yaw))/d;
}

float random_between(float low, float high) { return low + rng_next_f01()*(high - low); }

}  // namespace creatures
