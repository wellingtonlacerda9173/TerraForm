#pragma once

#include "audio/scene.h"
#include "audio/voices.h"

// Os sons do corpo: passos, pouso, jato, ferramenta, respiracao e coracao; e o rover, quando ele e' o corpo.
namespace audio {

Sfx step_sound(Ground ground);

struct EngineTone { float idle, run, roll, pitch; };            // volume dos tres lacos e tom do motor
EngineTone engine_tone(float speed, float push, float battery); // m/s; push = esforco 0..1

struct ChargeTone { float volume, pitch; };
ChargeTone charge_tone(float level);                            // 0..1: quanto o tiro da pistola ja' carregou; zero cala

class Foley {
public:
    void update(float dt, const Scene& scene, Voices& voices);
    void charge(float level) { m_charge = level; }              // vale ate' a proxima ordem, a pausa ou a morte

private:
    void walk(float dt, const Scene& scene, Voices& voices);
    void body(float dt, const Scene& scene, Voices& voices);
    void drive(float dt, const Scene& scene, Voices& voices);

    std::array<bool, 2> m_planted{true, true};
    bool m_on_ground = true, m_jet = false, m_driving = false;
    float m_air_time = 0.0f, m_fall = 0.0f;
    float m_breath = 2.0f, m_heart = 0.0f;
    float m_speed = 0.0f, m_push = 0.0f, m_low = 0.0f;
    float m_charge = 0.0f;
    bool m_inhale = false;
};

}  // namespace audio
