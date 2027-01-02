#pragma once

#include "math_core.h"

struct Player;
struct PlayerPhysicsInput;
struct PhysicsConfig;

// ============= Voo com a mochila =============
// O jato empurra, o corpo inclina, e a velocidade nasce disso: nada muda de uma hora para outra. Vale de quando o jato
// acende ate' tocar o chao ou a agua; o pulo comum e o passo continuam em player_physics.cpp.
struct Flight {
    bool airborne = false;
    bool burning = false;           // o jogador pede empuxo e ha' combustivel
    float climb = 0.0f;             // velocidade vertical que o jato busca
    float throttle = 0.0f;          // 0..1: cresce e morre em uns 0,2 s
    float power = 0.0f;             // 0..1: o empuxo de fato, para a chama
    float relief = 0.0f;            // 1 com o jato aceso; some depois que ele apaga, e o corpo volta a pesar
    Vec2 lean;                      // aceleracao que a inclinacao do corpo da', em m/s2 (x e z do mundo)

    bool braking = false;           // freio de pouso
    float brake = 0.0f;             // 0..1: quanto dele ja' pegou
    float touchdown = 0.0f;         // velocidade com que pretende pousar, em m/s
    float fell_at = 0.0f;           // velocidade da queda quando ele ligou
    bool dust_due = false;          // ainda falta levantar a poeira deste pouso
};

constexpr float kMaxLeanDegrees = 28.0f;
float flight_lean_degrees(const Flight& flight, float gravity);

// Um passo da fisica, antes de mover: velocidade vertical (com o peso e o freio de pouso) e tanque. `height` = do pe' ao
// chao ou a' superficie da agua.
void flight_climb(Flight& flight, Player& p, const PhysicsConfig& cfg, const PlayerPhysicsInput& input, bool can_burn, float height, float dt);
// Velocidade horizontal de quem esta' voando.
void flight_steer(Flight& flight, Player& p, const PhysicsConfig& cfg, const PlayerPhysicsInput& input, Vec2 direction, float dt);
// No chao, na agua ou escalando: acabou o voo. `burning` = o jato empurra para fora da agua.
void flight_settle(Flight& flight, bool burning, float dt);
