#pragma once

#include <cstdint>

namespace audio {

// Sorteio proprio do som: usar o do jogo mudaria meteoro, clima e criatura conforme o que se ouve.
class Dice {
public:
    explicit Dice(uint32_t seed = 0x5EEDA0D1u) : m_state(seed) {}

    uint32_t next() {
        m_state ^= m_state << 13;
        m_state ^= m_state >> 17;
        m_state ^= m_state << 5;
        return m_state;
    }
    float between(float low, float high) { return low + (high - low)*(float)(next() >> 8)*(1.0f/16777216.0f); }
    int below(int count) { return (int)(next() % (uint32_t)count); }

private:
    uint32_t m_state;
};

}  // namespace audio
