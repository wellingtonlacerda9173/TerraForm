#pragma once

#include "gfx/gfx.h"
#include "math_core.h"

// ============= Clima =============
// Um tempo por vez: calmo, vento com fios de areia, tempestade de poeira ou chuva. Quem pede e' a campanha
// (weather_request); sozinho ele so' muda se ela permitir (weather_allow_wild). Nao vai para o save: a
// etapa da missao pede de novo ao recomecar.

enum class Weather : uint8_t { Calm, Wind, DustStorm, Rain };

struct WeatherNow {
    Weather kind = Weather::Calm;   // o pedido em curso
    float wind = 0.0f;              // 0..1: areia correndo no chao
    float storm = 0.0f;             // 0..1: poeira em volta do jogador; 0 enquanto a parede nao chega
    float rain = 0.0f;              // 0..1
    float wet = 0.0f;               // 0..1: o chao seca devagar depois da chuva
    float gap = 1e6f;               // metros do jogador ate' a parede de poeira; negativo = ja' esta' dentro
    Vec2 heading{1.0f, 0.0f};       // para onde o vento sopra
};

// `seconds`: quanto dura depois de chegar. A parede da tempestade leva uns 30 s para alcancar o jogador, e
// todo clima leva alguns segundos para sumir. Um pedido novo substitui o anterior; Calm dispersa o atual.
void weather_request(Weather kind, float seconds);
const WeatherNow& weather_now();
void weather_reset();                       // mundo novo ou recarregado: volta ao calmo, com o chao seco

void weather_allow_wild(bool allowed);      // clima raro por conta propria; desligado por padrao

// Ate' onde uma criatura enxerga, dado o alcance em dia limpo. Funcao pura.
float weather_sight(float clear_range, float storm);

void weather_update(float dt);
void weather_light(gfx::Environment& env);  // aplica o clima 'a luz do quadro ja' pronta
void weather_draw(gfx::Pass pass);
