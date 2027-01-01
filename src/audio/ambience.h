#pragma once

#include "audio/scene.h"
#include "audio/voices.h"

// O som do lugar: vento, clima, agua, lava, a base por dentro e o planeta vivo. Lacos que sobem e descem devagar.
namespace audio {

using Levels = std::array<float, (size_t)Loop::Count>;
Levels ambience_levels(const Scene& scene);     // 0..1 de cada laco de ambiente, sem distancia; conta pura

class Ambience {
public:
    void update(float dt, const Scene& scene, Voices& voices);
    float level(Loop loop) const { return m_now[(size_t)loop]; }

private:
    Levels m_now{};
    Dice m_dice{0x0A11D0E5u};
    float m_gust = 6.0f, m_thunder = 9.0f;      // segundos ate' o proximo
};

}  // namespace audio
