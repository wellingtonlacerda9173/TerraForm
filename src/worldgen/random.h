#pragma once

#include <cstdint>

namespace worldgen {

// Sorteio proprio do gerador. O do jogo (game_state.h) e' dividido com efeitos e criaturas: usa-lo
// aqui faria o mundo depender do que aconteceu antes na mesma sessao.
class Rng {
public:
    // `stream` separa as etapas: mudar uma nao embaralha as outras.
    Rng(uint32_t seed, uint32_t stream) : state_(scramble(((uint64_t)seed << 32) | stream)) {}

    uint32_t next() {
        state_ += 0x9E3779B97F4A7C15ull;
        return (uint32_t)(scramble(state_) >> 32);
    }
    float unit() { return (float)(next() >> 8) * (1.0f / 16777216.0f); }   // [0, 1)
    float range(float low, float high) { return low + (high - low) * unit(); }
    int below(int count) { return (int)(((uint64_t)next() * (uint64_t)count) >> 32); }
    bool chance(float probability) { return unit() < probability; }

private:
    static uint64_t scramble(uint64_t z) {
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }

    uint64_t state_;
};

// Valor fixo por posicao, para decisoes tomadas dentro de um laco paralelo.
inline uint32_t hash2(int x, int y, uint32_t salt) {
    uint32_t h = salt ^ ((uint32_t)x * 0x8DA6B343u) ^ ((uint32_t)y * 0xD8163841u);
    h = (h ^ (h >> 15)) * 0x2C1B3C6Du;
    h = (h ^ (h >> 12)) * 0x297A2D39u;
    return h ^ (h >> 15);
}

inline float hash01(int x, int y, uint32_t salt) {
    return (float)(hash2(x, y, salt) >> 8) * (1.0f / 16777216.0f);
}

}  // namespace worldgen
