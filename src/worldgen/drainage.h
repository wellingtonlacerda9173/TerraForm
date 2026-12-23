#pragma once

#include "worldgen/grid.h"

#include <cstdint>
#include <vector>

namespace worldgen {

// Para onde a agua escorre em cada celula, com as depressoes transbordando pela borda mais baixa.
struct Drainage {
    std::vector<int> order;       // celulas da foz para a nascente
    std::vector<int> receiver;    // vizinha que recebe a agua; -1 nas saidas
    std::vector<float> filled;    // altura com as depressoes cheias ate transbordar
    int w = 0;

    float step_length(int a, int b) const {   // em celulas: 1 ou raiz de 2
        return (a % w != b % w && a / w != b / w) ? 1.41421356f : 1.0f;
    }
};

// `outlet` marca onde a agua sai do mapa ou para (lago, canion). A borda da grade e' sempre saida.
void route_water(const Grid<float>& height, const Grid<uint8_t>& outlet, uint32_t seed, Drainage& out);

}  // namespace worldgen
