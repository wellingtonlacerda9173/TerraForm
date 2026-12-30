#pragma once

#include "raylib_platform.h"

#include <array>

// Marcha para qualquer número de pés. O passo é medido pela distância percorrida, nunca pelo relógio, e o
// pé apoiado fica preso a um ponto do MUNDO até levantar: não há como patinar. Parado, os pés que
// ficaram fora do lugar voltam para baixo do corpo com passinhos; é também assim que se vira no lugar.
//
// Quem usa: chama update() uma vez por quadro com a posição do corpo e leva cada pé ao alvo com
// anim::solve_limb. O ponto do pé é a planta, na base dos dedos; `pitch` positivo levanta o calcanhar.
namespace anim {

constexpr int kMaxFeet = 6;

// Altura do chão em (x, z) do mundo.
using GroundHeight = float (*)(float x, float z);

struct GaitSpec {
    int feet = 2;
    Vector3 home[kMaxFeet] = {};            // planta do pé em repouso, no espaço do personagem
    float offset[kMaxFeet] = {};            // atraso no ciclo, 0..1
    float heel = 0.17f;                     // da planta ao calcanhar
    float toe = 0.13f;                      // da planta à ponta, com folga para não raspar
    float leg = 0.81f;                      // comprimento da perna: todas as medidas saem dele
    float max_climb = 0.45f;                // degrau maior que isto é parede, não chão
    float heel_strike = 16.0f;              // graus; 0 para quem pisa com o pé reto
    float push_off = 1.0f;                  // quanto o calcanhar sobe no fim do apoio

    // Quem não é gente diz as próprias medidas; com `stance` 0 valem as do astronauta.
    float stance = 0.0f;                    // quanto o corpo anda com um pé no chão, em metros
    float walk_speed = 1.0f, run_speed = 3.0f;      // m/s em que anda e em que já corre
    float walk_duty = 0.65f, run_duty = 0.40f;      // parcela do ciclo com o pé no chão
    float walk_lift = 0.1f, run_lift = 0.2f;        // altura do passo, em metros
    float run_shift[kMaxFeet] = {};         // soma-se a `offset` ao correr: passo vira trote ou galope
    float settle = 0.24f;                   // duração do passinho de acerto, em segundos
    int settle_feet = 0;                    // quantos pés se acertam ao mesmo tempo; 0 = metade
};

struct Foot {
    Vector3 plant{};                        // no mundo, com o pé todo no chão
    Vector3 position{};                     // onde a planta está agora, no mundo
    float yaw = 0.0f;                       // graus
    float pitch = 0.0f;
    float slope_pitch = 0.0f, slope_roll = 0.0f;    // inclinação do chão sob o pé
    bool planted = true;
    float load = 1.0f;                      // 0 no ar, 1 apoiado: quem segura o corpo

    // Com o calcanhar no ar os dedos continuam deitados no chão; soltam-se quando o pé sai e voltam a
    // ficar deitados antes de ele pousar.
    float toe_pitch() const;

    Vector3 from{};                         // de onde saiu o passo em curso
    float from_yaw = 0.0f, from_pitch = 0.0f;
    float swing = 0.0f;                     // 0..1 do passo em curso
    bool timed = false;                     // passinho de acerto, que anda pelo relógio
};

class Gait {
public:
    void setup(const GaitSpec& spec) { m_spec = spec; }
    // Pés no lugar, sem passo em curso: depois de nascer, teleportar ou pousar.
    void reset(Vector3 body, float yaw, GroundHeight ground);
    // `sliding`: o corpo escorrega sem andar (gelo) e os pés vão junto com ele.
    void update(float dt, Vector3 body, float yaw, GroundHeight ground, bool sliding = false);

    const Foot& foot(int i) const { return m_feet[i]; }
    const GaitSpec& spec() const { return m_spec; }
    float phase() const { return m_phase; }         // 0..1; o pé de offset 0 toca o chão em 0
    float duty() const { return m_duty; }           // parcela do ciclo com o pé no chão
    float stride() const { return m_stride; }       // metros por ciclo completo
    float speed() const { return m_speed; }
    float run() const { return m_run; }             // 0 andando, 1 correndo
    float moving() const { return m_moving; }       // 0 parado, 1 em marcha
    Vector3 velocity() const { return m_velocity; }

private:
    Vector3 home(int i, Vector3 body, float yaw) const;
    void ground_foot(Vector3& at, float body_y, GroundHeight ground) const;
    void feel_slope(Foot& foot, GroundHeight ground, float blend) const;
    float touchdown_pitch() const;
    float offset(int i) const { return m_spec.offset[i] + m_spec.run_shift[i]*m_run; }
    void lift(Foot& foot, bool timed);
    void land(Foot& foot, Vector3 at, float yaw);
    void advance_swing(int i, Vector3 target, float yaw, float body_y, GroundHeight ground);

    GaitSpec m_spec;
    std::array<Foot, kMaxFeet> m_feet;
    Vector3 m_body{}, m_velocity{};
    float m_phase = 0.0f, m_duty = 0.6f, m_stride = 1.0f, m_speed = 0.0f, m_run = 0.0f, m_moving = 0.0f;
    float m_ahead = 1.0f;                           // 1 de frente, 0 de lado, -1 de costas
};

}  // namespace anim
