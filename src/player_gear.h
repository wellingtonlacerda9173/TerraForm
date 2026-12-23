#pragma once

#include "anim/skeleton.h"

// Peças que o astronauta leva nos encaixes do modelo: pistola, ferramenta de mineração, chama dos bocais,
// medidor de combustível e luzes. Tudo recebe o encaixe no mundo (Z para fora; na mão, Z é o cano e Y
// aponta para cima). As funções *_glow somam luz e são chamadas entre gfx::begin_glow() e end_glow().

// Pontas, no referencial da mão.
constexpr Vector3 kPistolMuzzle{0.0f, 0.075f, 0.370f};
constexpr Vector3 kToolTip{0.0f, 0.030f, 0.395f};

void draw_pistol(const anim::Joint& hand);
void draw_pistol_glow(const anim::Joint& hand);

// `drive` 0..1: giro da broca; `angle` em graus.
void draw_tool(const anim::Joint& hand, float angle);
void draw_tool_glow(const anim::Joint& hand, Vector3 hit, float power);

void draw_fuel_gauge(const anim::Joint& panel, float fuel);     // fuel 0..1
void draw_status_light(const anim::Joint& lamp, bool fuel_ok, float pulse);
void draw_headlamp_glow(const anim::Joint& lamp, float intensity);

// Chama do propulsor; `braking` = rajada de pouso.
void draw_flame_glow(const anim::Joint& nozzle, float time, bool braking);
