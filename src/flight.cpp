#include "flight.h"

#include "anim/spring.h"        // ease_rate
#include "config_types.h"
#include "noise.h"              // lerp
#include "player_physics.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr float kRadians = kPi/180.0f;

// Subida
constexpr float kThrottleSeconds = 0.2f;
constexpr float kIgnitionShare = 0.60f;     // do pulo: um toque curto pula sem acender o jato
constexpr float kClimbSpeed = 5.6f;         // m/s: um tanque leva a uns 38 m
constexpr float kPush = 9.0f;               // aceleracao liquida na arrancada, em m/s2
constexpr float kSettle = 0.45f;            // s: perto da velocidade de subida o empuxo so' sustenta o peso
constexpr float kSinkSpeed = 7.0f;          // descida controlada
constexpr float kDyingCost = 1.5f;          // apagando, o jato gasta mais do que empurra: toque nenhum rende mais que segurar

// Peso: aliviado com o jato aceso; volta inteiro aos poucos, e a subida termina em arco
constexpr float kLightWeight = 0.5f, kReliefHalfLife = 0.35f, kFullWeightFall = 8.0f;

// Para os lados
constexpr float kDrag = 0.6f;               // 1/s
constexpr float kGain = 2.0f;               // 1/s: quanto do que falta de velocidade vira inclinacao
constexpr float kLeanHalfLife = 0.08f;
constexpr float kIdleBrake = 0.5f;          // 1/s: sem direcao o corpo so' se ajeita para tras, sem parar seco
constexpr float kUnpowered = 0.35f;         // o que a inclinacao ainda rende com o jato apagado

// Freio de pouso
constexpr float kBrakeSeconds = 0.38f, kBrakeRamp = 0.08f, kBrakeFade = 0.15f;
constexpr float kTouchdown = 6.5f;
constexpr float kSpentShare = 0.5f;         // tanque vazio: so' tira metade da velocidade, e queda alta machuca
constexpr float kSafeMargin = 1.0f;         // abaixo da velocidade que fere
constexpr float kHardestBrake = 140.0f, kLetGo = 10.0f;     // m/s2

void brake_for_landing(Flight& f, const Player& p, const PhysicsConfig& cfg, float height, float weight, float dt, float& accel) {
    const float speed = -p.vel_y;
    if (p.on_ground) f.braking = false;
    if (p.on_ground || speed <= 0.0f) f.touchdown = 0.0f;
    // Uma freada por queda: so' freia de novo quem voltou a ganhar velocidade, como na beirada de um plato.
    constexpr float kAgain = 1.25f;
    if (!p.on_ground && !f.braking && speed > std::max(cfg.fall_damage_min_speed - kSafeMargin, kAgain*f.touchdown)) {
        const float touchdown = p.jetpack_fuel > 0.0f ? kTouchdown : std::max(kTouchdown, kSpentShare*speed);
        if (height <= 0.5f*(speed + touchdown)*kBrakeSeconds) {
            f.braking = f.dust_due = true;
            f.fell_at = speed;
            f.touchdown = touchdown;
        }
    }
    if (f.braking) {
        // Recalculado a cada passo: o solo sobe e desce sob quem cai, e na beirada de um plato o freio solta.
        const float needed = (speed*speed - f.touchdown*f.touchdown)/(2.0f*std::max(height, 0.05f));
        f.braking = speed > f.touchdown && needed > kLetGo;
        if (f.braking) {
            f.brake = approach(f.brake, 1.0f, dt/kBrakeRamp);
            accel = std::max(accel, std::min(needed, kHardestBrake)*f.brake - weight*(1.0f - f.brake));
        }
    }
    if (!f.braking) f.brake = approach(f.brake, 0.0f, dt/kBrakeFade);
}

}  // namespace

float flight_lean_degrees(const Flight& flight, float gravity) { return std::atan(vec2_length(flight.lean)/gravity)/kRadians; }

void flight_climb(Flight& f, Player& p, const PhysicsConfig& cfg, const PlayerPhysicsInput& input, bool can_burn, float height, float dt) {
    const bool up = input.jump_held && (f.airborne || p.vel_y <= kIgnitionShare*cfg.jump_velocity);
    const bool down = input.descend_held && f.airborne && !p.on_ground;
    f.burning = can_burn && p.jetpack_fuel > 0.0f && (up || down);
    if (f.burning) {
        f.airborne = true;
        f.climb = up && down ? 0.0f : (up ? kClimbSpeed : -kSinkSpeed);
    }
    f.throttle = approach(f.throttle, f.burning ? 1.0f : 0.0f, dt/kThrottleSeconds);
    f.relief = f.burning ? std::max(f.relief, f.throttle) : f.relief*(1.0f - anim::ease_rate(kReliefHalfLife, dt));

    const float falling = f.airborne ? clamp01(-p.vel_y/kFullWeightFall) : (p.vel_y < 0.0f ? 1.0f : 0.0f);
    const float weight = cfg.gravity*lerp(lerp(cfg.rise_multiplier, cfg.fall_multiplier, falling), kLightWeight, f.relief);
    const float wanted = std::min(kPush, (f.climb - p.vel_y)/kSettle);
    const float push = f.throttle*std::max(0.0f, wanted + weight);
    f.power = clamp01(push/(kPush + weight));
    // Solto, o jato ainda empurra enquanto apaga, e isso tambem sai do tanque: de graca, tocar Espaco depressa renderia o
    // dobro de segurar. Descendo ele gasta so' a parte que segura o peso, mesmo que na hora nem precise empurrar.
    const float sinking = f.throttle*(weight + std::max(0.0f, wanted))/(kPush + weight);
    const float share = f.climb < 0.0f ? sinking : (f.burning ? 1.0f : std::min(1.0f, kDyingCost*f.throttle));
    p.jetpack_fuel = std::max(0.0f, p.jetpack_fuel - share*cfg.jetpack_fuel_consume*dt);

    float accel = push - weight;
    brake_for_landing(f, p, cfg, height, weight, dt, accel);
    p.vel_y = std::max(-cfg.terminal_velocity, p.vel_y + accel*dt);
}

void flight_steer(Flight& f, Player& p, const PhysicsConfig& cfg, const PlayerPhysicsInput& input, Vec2 direction, float dt) {
    const float top = cfg.max_speed*(input.run ? cfg.run_multiplier : 1.0f)*cfg.jetpack_speed_mult*input.pace;
    const Vec2 wanted = vec2_scale(direction, top);
    Vec2 lean = input.has_move ? vec2_add(vec2_scale(wanted, kDrag), vec2_scale(vec2_sub(wanted, p.vel), kGain))
                               : vec2_scale(p.vel, -kIdleBrake);
    const float limit = cfg.gravity*std::tan(kMaxLeanDegrees*kRadians), asked = vec2_length(lean);
    if (asked > limit) lean = vec2_scale(lean, limit/asked);
    f.lean = vec2_lerp(f.lean, lean, anim::ease_rate(kLeanHalfLife, dt));

    const float grip = lerp(kUnpowered, 1.0f, f.throttle);
    p.vel = vec2_add(p.vel, vec2_scale(vec2_sub(vec2_scale(f.lean, grip), vec2_scale(p.vel, kDrag)), dt));
}

void flight_settle(Flight& f, bool burning, float dt) {
    const float throttle = approach(f.throttle, burning ? 1.0f : 0.0f, dt/kThrottleSeconds);
    f = {};
    f.throttle = f.power = throttle;
}
