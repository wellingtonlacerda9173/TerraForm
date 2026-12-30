#pragma once

#include "physics/vehicle.h"
#include "vehicle/rover.h"

// O que os arquivos do rover dividem entre si.
namespace rover {

// Medidas do modelo (tools/props/rover.py): origem no chao, frente +Z, esquerda +X.
constexpr float kWheelRadius = 0.42f, kWheelWidth = 0.30f, kWheelX = 0.935f;
constexpr float kAxleZ[3] = {1.27f, 0.0f, -1.24f};
constexpr float kHalfWidth = 1.10f, kHalfLength = 1.72f;
constexpr float kModelDrop = 0.80f;         // a origem do corpo na fisica fica esta altura acima da do modelo

physics::Pose render_pose();                // origem do MODELO, para o desenho e a camera
const std::vector<physics::WheelState>& wheel_states();
Vec3 forward();
float wheel_load_dust(int wheel);           // 0..1: quanta poeira a roda levanta

}  // namespace rover
