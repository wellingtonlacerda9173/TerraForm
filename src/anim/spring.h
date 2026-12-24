#pragma once

#include <cmath>

// Inércia: valor que persegue um alvo com peso. `frequency` em ciclos por segundo; `damping` 1 = chega sem
// passar do ponto, menor que 1 = passa e volta. Um tranco (coice, pouso, golpe) entra em `velocity`.
namespace anim {

struct Spring {
    float value = 0.0f, velocity = 0.0f;

    void update(float target, float frequency, float damping, float dt) {
        const float w = 6.2831853f*frequency;
        // Implícito na amortecida: estável com qualquer passo de tempo.
        const float pull = w*w*dt, brake = 1.0f + 2.0f*damping*w*dt + w*w*dt*dt;
        velocity = (velocity + pull*(target - value))/brake;
        value += velocity*dt;
    }
    void reset(float to) { value = to; velocity = 0.0f; }
};

// Quanto do caminho até o alvo se anda em `dt`, com meia-vida `half_life`: igual a 30 ou a 144 quadros/s.
inline float ease_rate(float half_life, float dt) { return 1.0f - std::exp2(-dt/half_life); }

inline float approach_value(float value, float target, float half_life, float dt) {
    return value + (target - value)*ease_rate(half_life, dt);
}

// Diferença entre ângulos em graus, em (-180, 180].
inline float angle_delta(float from, float to) {
    const float d = std::fmod(to - from, 360.0f);
    return d > 180.0f ? d - 360.0f : (d <= -180.0f ? d + 360.0f : d);
}

}  // namespace anim
