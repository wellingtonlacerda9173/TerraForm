#pragma once

#include "verify_scenes.h"

// Varreduras: a camera passa rente a tudo que o jogo desenha, de todos os lados, em centenas de quadros, e cada
// um e' conferido pixel a pixel (gfx/invalid_pixels.h). O vidro que so' falha visto exatamente de frente nao
// aparece numa foto; aqui aparece. Servem tambem a um save, com --load.
void add_sweep_scenes(std::vector<VerifyScene>& scenes);
