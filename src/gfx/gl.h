#pragma once

// OpenGL direto, só para src/gfx/ e src/terrain/. São os ponteiros que a própria raylib já carregou: rlgl não cobre
// bloco de uniformes, textura em camadas com comparação nem consulta de tempo.
#include "external/glad.h"
