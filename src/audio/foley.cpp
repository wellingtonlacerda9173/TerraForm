#include "audio/foley.h"

#include <algorithm>
#include <cmath>

namespace audio {

namespace {
constexpr float kLowAir = 0.30f, kLowHealth = 0.35f;
constexpr float kHardFall = 9.0f;               // m/s: dai' em diante o pouso e' pancada
}

Sfx step_sound(Ground ground) {
    switch (ground) {
        case Ground::Rock: return Sfx::StepRock;
        case Ground::Ice: return Sfx::StepIce;
        case Ground::Metal: return Sfx::StepMetal;
        case Ground::Water: return Sfx::StepWater;
        case Ground::Grass: return Sfx::StepGrass;
        case Ground::Sand: break;
    }
    return Sfx::StepSand;
}

// Motor eletrico: o tom segue a roda, o volume segue o esforco. Sem bateria ele geme baixo.
EngineTone engine_tone(float speed, float push, float battery) {
    const float turn = std::min(std::fabs(speed)/14.0f, 1.0f);
    const float weak = battery < 0.15f ? 0.82f : 1.0f;
    return {(1.0f - 0.6f*turn)*0.8f, std::min(1.0f, 0.25f*turn + 0.75f*push*std::min(1.0f, 0.3f + turn)), turn*turn*0.4f + turn*0.6f,
            (0.72f + 0.75f*turn + 0.10f*push)*weak};
}

ChargeTone charge_tone(float level) { return {level > 0.0f ? 0.35f + 0.65f*level : 0.0f, 0.70f + 0.80f*level}; }

void Foley::update(float dt, const Scene& scene, Voices& voices) {
    const bool quiet = scene.title || scene.paused || scene.dead;
    drive(dt, scene, voices);
    const bool jet = scene.jet && !quiet;
    if (jet && !m_jet) voices.play(Sfx::JetStart, hear_self(scene.ear, 1.0f, 1.0f));
    m_jet = jet;
    voices.loop(Loop::Jet, hear_self(scene.ear, jet ? 1.0f : 0.0f, 1.0f), 0.08f);
    voices.loop(Loop::Drill, hear_self(scene.ear, scene.digging && !quiet ? 1.0f : 0.0f, 1.0f), 0.05f);
    if (quiet) m_charge = 0.0f;                 // nao volta sozinha com o jogo, mesmo que o gatilho suma sem avisar
    const ChargeTone tone = charge_tone(m_charge);
    voices.loop(Loop::Charge, hear_self(scene.ear, tone.volume, tone.pitch), 0.03f);
    voices.loop(Loop::Suit,hear_self(scene.ear, quiet || scene.in_base ? 0.0f : 1.0f, 1.0f), 1.0f);
    if (quiet) return;
    if (scene.on_foot) walk(dt, scene, voices);
    body(dt, scene, voices);
}

void Foley::walk(float dt, const Scene& scene, Voices& voices) {
    if (scene.on_ground && m_on_ground) {
        for (size_t foot = 0; foot < 2; ++foot) {
            if (!scene.planted[foot] || m_planted[foot]) continue;
            Shape step = hear_self(scene.ear, 0.55f + 0.45f*scene.run, 0.97f + 0.05f*scene.run);
            (foot == 0 ? step.right : step.left) *= 0.82f;
            voices.play(step_sound(scene.ground), step);
        }
    }
    m_planted = scene.planted;
    if (!scene.on_ground) {
        m_air_time += dt;
        m_fall = std::max(m_fall, scene.fall_speed);
    } else if (!m_on_ground) {
        if (m_air_time > 0.18f) {
            const float force = std::clamp(m_fall/kHardFall, 0.25f, 1.0f);
            if (scene.ground == Ground::Water) voices.play(Sfx::Splash, hear_self(scene.ear, force, 1.0f));
            else {
                voices.play(m_fall >= kHardFall ? Sfx::LandHard : Sfx::LandSoft, hear_self(scene.ear, force, 1.0f));
                voices.play(step_sound(scene.ground), hear_self(scene.ear, force, 0.92f));
            }
        }
        m_air_time = m_fall = 0.0f;
    }
    m_on_ground = scene.on_ground;
}

// Dentro do capacete: respira mais depressa e mais alto com esforco, falta de ar ou ferimento.
void Foley::body(float dt, const Scene& scene, Voices& voices) {
    const float no_air = std::clamp((kLowAir - scene.oxygen)/kLowAir, 0.0f, 1.0f);
    const float hurt = std::clamp((kLowHealth - scene.health)/kLowHealth, 0.0f, 1.0f);
    const float need = std::max({no_air, 0.7f*hurt, scene.on_foot && !scene.in_base ? 0.35f*scene.run : 0.0f});
    m_breath -= dt;
    if (m_breath <= 0.0f) {
        m_inhale = !m_inhale;
        m_breath = (m_inhale ? 1.4f : 2.2f)*(1.0f - 0.6f*need);
        if (need > 0.12f) voices.play(no_air > 0.6f ? Sfx::Gasp : Sfx::Breath, hear_self(scene.ear, 0.25f + 0.75f*need, (m_inhale ? 1.08f : 0.95f) + 0.08f*need));
    }
    const float beat = std::max(no_air, hurt);
    m_heart -= dt;
    if (beat > 0.15f && m_heart <= 0.0f) {
        m_heart = 1.05f - 0.45f*beat;
        voices.play(Sfx::Heart, hear_self(scene.ear, 0.3f + 0.7f*beat, 1.0f));
    }
}

void Foley::drive(float dt, const Scene& scene, Voices& voices) {
    const bool quiet = scene.title || scene.paused || scene.dead, on = scene.driving && !quiet;
    if (on != m_driving && !quiet) voices.play(on ? Sfx::RoverStart : Sfx::RoverStop, hear_self(scene.ear, 1.0f, 1.0f));
    if (!scene.paused) m_driving = on;          // quem morre ao volante volta a pe', sem ouvir o rover desligar
    if (!on) {
        for (const Loop loop : {Loop::RoverIdle, Loop::RoverRun, Loop::RoverRoll}) voices.loop(loop, hear_self(scene.ear, 0.0f, 1.0f));
        m_speed = scene.rover_speed;
        m_push = 0.0f;
        return;
    }
    const float change = dt > 0.0f ? (std::fabs(scene.rover_speed) - std::fabs(m_speed))/dt : 0.0f;
    const float turn = std::min(std::fabs(scene.rover_speed)/14.0f, 1.0f);
    m_push += (std::clamp(change/3.0f + 0.45f*turn, 0.0f, 1.0f) - m_push)*std::min(1.0f, dt/0.25f);
    if (change < -7.0f && std::fabs(m_speed) > 4.0f) voices.play(Sfx::RoverBrake, hear_self(scene.ear, std::min(1.0f, std::fabs(m_speed)/10.0f), 1.0f));
    m_speed = scene.rover_speed;

    const EngineTone tone = engine_tone(scene.rover_speed, m_push, scene.rover_battery);
    voices.loop(Loop::RoverIdle, hear_self(scene.ear, tone.idle, 0.9f + 0.1f*tone.pitch), 0.5f);
    voices.loop(Loop::RoverRun, hear_self(scene.ear, tone.run, tone.pitch), 0.3f);
    voices.loop(Loop::RoverRoll, hear_self(scene.ear, tone.roll, 0.8f + 0.35f*turn), 0.3f);

    m_low -= dt;
    if (scene.rover_battery < 0.15f && m_low <= 0.0f) {
        m_low = scene.rover_battery < 0.05f ? 4.0f : 9.0f;
        voices.play(Sfx::RoverLow, hear_self(Ear{}, 1.0f, 1.0f));
    }
}

}  // namespace audio
