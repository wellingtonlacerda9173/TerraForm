#pragma once

#include "audio/mixer.h"

// O que o jogador ouve de um som no mundo: distancia, lado e o que ha' no caminho. Contas puras.
namespace audio {

struct Ear {
    float x = 0.0f, y = 0.0f, z = 0.0f;         // o jogador, e nao a camera: recuar a camera nao abaixa o mundo
    float right_x = 1.0f, right_z = 0.0f;       // a direita da camera, no chao
    bool indoors = false, underwater = false;
    float air = 1.0f;                           // 0 = quase vacuo, 1 = ar da Terra: o ar ralo come o agudo
};

struct Reach { float near_m, far_m; };          // volume cheio ate' near_m; nada a partir de far_m

constexpr float kWallCutoff = 520.0f, kWallGain = 0.35f;        // la' fora, ouvido de dentro da base
constexpr float kWaterCutoff = 450.0f, kWaterGain = 0.6f;
constexpr float kThinAirCutoff = 6500.0f;

float loudness(float distance, Reach reach);    // 0..1
float pan_of(const Ear& ear, float x, float z, float near_m);   // -1 esquerda, 1 direita

// Ja' com `gain` dentro. `outside`: a fonte esta' fora da base.
Shape hear(const Ear& ear, float x, float y, float z, Reach reach, bool outside, float gain, float pitch);

// Som colado no jogador (passo, traje, ferramenta): sem distancia nem lado; so' a agua o abafa.
Shape hear_self(const Ear& ear, float gain, float pitch);

}  // namespace audio
