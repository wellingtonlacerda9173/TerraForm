#pragma once

#include "physics/physics.h"

// Veiculo com rodas sobre um corpo: suspensao, motor, freio e aderencia. A frente e' +Z, a esquerda +X.
namespace physics {

struct WheelSpec {
    Vec3 mount;                     // onde a suspensao prende, no corpo; a roda desce daqui
    float radius = 0.4f, width = 0.3f;
    float travel_min = 0.1f, travel_max = 0.5f;     // do ponto de prender ao cubo
    float spring_hz = 1.6f, damping = 0.6f;
    float steer = 0.0f;             // angulo maximo, em radianos; negativo vira ao contrario
    float brake = 1500.0f, hand_brake = 0.0f;       // N m
};

struct VehicleSpec {
    std::vector<Box> hull;          // caixas do corpo, em coordenadas dele
    float mass = 1000.0f;
    Vec3 center_of_mass;            // idem
    std::vector<WheelSpec> wheels;  // aos pares: esquerda, direita
    float anti_roll = 1000.0f;      // N/m entre as rodas de cada par
    float torque = 400.0f, max_rpm = 4000.0f, gear = 10.0f;     // motor eletrico, uma marcha
    float linear_damping = 0.02f, angular_damping = 0.15f;
};

struct VehicleInput { float throttle = 0.0f, steer = 0.0f, brake = 0.0f, hand_brake = 0.0f; };  // steer > 0: direita

struct WheelState {
    Vec3 hub;                       // no corpo, no ultimo passo
    float turn = 0.0f;              // giro acumulado, em radianos
    float steer = 0.0f;             // > 0: esquerda
    float spin = 0.0f;              // rad/s
    bool touching = false;
    Vec3 contact, normal;
    float slip = 0.0f;              // m/s entre a borracha e o chao
    float load = 0.0f;              // N
};

Body create_vehicle(const VehicleSpec& spec, const Pose& pose);
void drive(Body vehicle, const VehicleInput& input);
void set_motor(Body vehicle, float torque, float max_rpm);
void set_grip(Body vehicle, int wheel, float grip);     // 1 = terra firme
std::vector<WheelState> wheels(Body vehicle);

}  // namespace physics
