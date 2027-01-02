#include "audio/ambience.h"

#include <algorithm>
#include <cmath>

namespace audio {

namespace {

constexpr Loop kBeds[] = {Loop::WindLow, Loop::WindHigh, Loop::Storm, Loop::RainSoft, Loop::RainHard, Loop::BaseHum, Loop::Night, Loop::Alive};
struct Place { Loop loop; Source Scene::* source; Reach reach; };
constexpr Place kPlaces[] = {
    {Loop::Water, &Scene::water, {3.0f, 26.0f}},
    {Loop::River, &Scene::water, {4.0f, 30.0f}},
    {Loop::Lava, &Scene::lava, {4.0f, 30.0f}},
    {Loop::Volcano, &Scene::volcano, {40.0f, 420.0f}},
    {Loop::Machine, &Scene::machine, {2.0f, 16.0f}},
};

float soft(float from, float to, float x) {
    const float t = std::clamp((x - from)/(to - from), 0.0f, 1.0f);
    return t*t*(3.0f - 2.0f*t);
}

// O laco de fora como chega ao ouvido: pela parede da base, pelo ar ralo ou pela cabine do rover.
Shape from_outside(const Scene& scene, Loop loop, Shape shape) {
    const auto muffle = [&](float gain, float cutoff) {
        shape.left *= gain;
        shape.right *= gain;
        shape.cutoff = std::min(shape.cutoff, cutoff);
    };
    const bool air_borne = loop == Loop::WindLow || loop == Loop::WindHigh || loop == Loop::Storm;
    if (scene.in_base) muffle(kWallGain, kWallCutoff);
    else if (air_borne) muffle(1.0f, kThinAirCutoff + 12000.0f*scene.atmosphere);
    if (scene.driving) muffle(0.7f, 2600.0f);
    return shape;
}

}  // namespace

Levels ambience_levels(const Scene& s) {
    Levels out{};
    auto at = [&](Loop loop) -> float& { return out[(size_t)loop]; };
    if (s.title) {
        at(Loop::WindLow) = 0.45f;
        return out;
    }
    if (s.paused || s.dead) return out;

    // O vento de Marte nunca para de todo: e' o som do vazio. Com ar mais denso ele ganha corpo.
    const float blow = std::max(s.wind, 0.85f*s.storm_near);
    at(Loop::WindLow) = (0.30f + 0.15f*s.atmosphere + 0.45f*blow)*(1.0f - 0.5f*s.storm);
    at(Loop::WindHigh) = soft(0.15f, 0.9f, blow)*(1.0f - 0.4f*s.storm);
    at(Loop::Storm) = soft(0.02f, 0.8f, s.storm) + 0.25f*soft(0.3f, 1.0f, s.storm_near)*(1.0f - s.storm);
    at(Loop::RainSoft) = soft(0.02f, 0.4f, s.rain)*(1.0f - 0.6f*soft(0.5f, 1.0f, s.rain));
    at(Loop::RainHard) = soft(0.45f, 1.0f, s.rain);

    const float calm_air = 1.0f - std::max({0.8f*s.wind, s.storm, 0.8f*s.rain});
    at(Loop::Night) = s.night && !s.alive ? 0.5f*calm_air : 0.0f;
    at(Loop::Alive) = s.life*calm_air;
    at(Loop::Water) = s.water.on ? 1.0f - 0.9f*s.flow : 0.0f;
    at(Loop::River) = s.water.on ? s.flow : 0.0f;
    at(Loop::Lava) = s.lava.on ? 1.0f : 0.0f;
    at(Loop::Volcano) = s.volcano.on ? 1.0f : 0.0f;
    at(Loop::Machine) = s.machine.on ? 1.0f : 0.0f;

    if (s.in_base) {
        at(Loop::BaseHum) = 1.0f;
        at(Loop::Night) = at(Loop::Alive) = 0.0f;
    }
    return out;
}

void Ambience::update(float dt, const Scene& scene, Voices& voices) {
    if (scene.paused || scene.dead) {           // System ja' mandou tudo sumir: seguir daqui religaria o vento no mesmo quadro
        m_now = {};
        return;
    }
    const Levels wanted = ambience_levels(scene);
    beds(dt, scene, wanted, voices);
    places(dt, scene, wanted, voices);
    if (scene.title) return;
    gusts(dt, scene, voices);
    thunder(dt, scene, voices);
}

void Ambience::beds(float dt, const Scene& scene, const Levels& wanted, Voices& voices) {
    for (const Loop loop : kBeds) {
        const float goal = wanted[(size_t)loop];
        float& now = m_now[(size_t)loop];
        now += (goal - now)*std::min(1.0f, dt/(goal > now ? 1.2f : 1.8f));
        Shape shape = hear_self(scene.ear, now, 1.0f);
        shape.room = 0.0f;
        voices.loop(loop, loop == Loop::BaseHum ? shape : from_outside(scene, loop, shape), 0.1f);
    }
}

void Ambience::places(float dt, const Scene& scene, const Levels& wanted, Voices& voices) {
    for (const Place& place : kPlaces) {
        const Source& from = scene.*place.source;
        float& now = m_now[(size_t)place.loop];
        now += (wanted[(size_t)place.loop] - now)*std::min(1.0f, dt/0.8f);
        const bool outside = place.loop != Loop::Machine || !scene.in_base;
        voices.loop(place.loop, from.on ? hear(scene.ear, from.x, from.y, from.z, place.reach, outside, now, 1.0f) : hear_self(scene.ear, 0.0f, 1.0f), 0.1f);
    }
}

void Ambience::gusts(float dt, const Scene& scene, Voices& voices) {
    const float blow = std::max(scene.wind, scene.storm);
    m_gust -= dt*(0.4f + blow);
    if (m_gust > 0.0f) return;
    m_gust = m_dice.between(5.0f, 14.0f);
    const float level = (0.25f + 0.75f*blow)*(scene.in_base ? kWallGain : 1.0f);
    Shape shape = hear_self(scene.ear, level*m_dice.between(0.6f, 1.0f), m_dice.between(0.85f, 1.1f));
    const float side = m_dice.between(-0.35f, 0.35f);
    shape.left *= 1.0f - side;
    shape.right *= 1.0f + side;
    if (scene.in_base) shape.cutoff = kWallCutoff;
    voices.play(Sfx::Gust, shape);
}

// Chuva forte, ou descarga seca dentro da tempestade de poeira.
void Ambience::thunder(float dt, const Scene& scene, Voices& voices) {
    const float electric = std::max(soft(0.5f, 1.0f, scene.rain), 0.6f*soft(0.5f, 1.0f, scene.storm));
    if (electric <= 0.0f) return;
    m_thunder -= dt*electric;
    if (m_thunder > 0.0f) return;
    m_thunder = m_dice.between(9.0f, 26.0f);
    const float far_away = m_dice.between(0.0f, 1.0f);
    Shape shape = hear_self(scene.ear, (1.0f - 0.65f*far_away)*(scene.in_base ? kWallGain*1.6f : 1.0f), m_dice.between(0.85f, 1.05f));
    shape.cutoff = scene.in_base ? kWallCutoff : 7000.0f - 5500.0f*far_away;
    voices.play(Sfx::Thunder, shape);
}

}  // namespace audio
