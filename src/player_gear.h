#pragma once

#include "anim/skeleton.h"
#include "gfx/gfx.h"

// Peças que o astronauta leva nos encaixes do modelo: pistola, ferramenta de mineração, chama dos bocais,
// medidor de combustível e luzes. Tudo recebe o encaixe no mundo (Z para fora; na mão, Z é o cano e Y
// aponta para cima). As funções *_glow somam luz e são chamadas entre gfx::begin_glow() e end_glow().

// Pontas, no referencial da mão.
constexpr Vector3 kPistolMuzzle{0.0f, 0.075f, 0.370f};
constexpr Vector3 kToolTip{0.0f, 0.030f, 0.395f};

void draw_pistol(gfx::Pass pass, const anim::Joint& hand);
void draw_pistol_glow(const anim::Joint& hand);

void draw_tool(gfx::Pass pass, const anim::Joint& hand, float angle);       // giro da broca, em graus
void draw_tool_glow(const anim::Joint& hand, Vector3 hit, float power);

void draw_fuel_gauge(const anim::Joint& panel, float fuel);     // fuel 0..1
void draw_status_light(const anim::Joint& lamp, bool fuel_ok, float pulse);
void draw_headlamp_glow(const anim::Joint& lamp, float intensity);

// Chama do propulsor, no passe transparente. `phase` é g_player.jetpack_flame_anim; `heat`, 0..1, quanto ela
// embranquece (freio de pouso); `power`, o tamanho.
void draw_flame(const anim::Joint& nozzle, float phase, float heat, float power = 1.0f);
void draw_flame_glow(const anim::Joint& nozzle, float phase, float heat, float power = 1.0f);
