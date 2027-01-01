#pragma once

#include <cstdint>

namespace worldgen {

// Ruido de gradiente sem tabela: o de noise.h repete a cada 256 celulas e tem so' 8 direcoes, o que
// aparece como textura repetida num mapa de 3 km visto de cima.
class NoiseField {
public:
    NoiseField(uint32_t seed, uint32_t stream);

    float at(float x, float y) const;                      // -1..1
    float fbm(float x, float y, int octaves) const;        // -1..1, cada oitava girada
    float ridged(float x, float y, int octaves) const;     // 0..1, cristas em 1

private:
    uint32_t seed_;
};

}  // namespace worldgen
