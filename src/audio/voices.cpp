#include "audio/voices.h"

#include <algorithm>

namespace audio {

namespace {
constexpr float kInaudible = 0.004f;            // -48 dB: nem comeca
constexpr float kLoopLinger = 2.0f;             // mudo por isto, o laco solta a voz
}

void Voices::update(float dt) {
    for (Slot& s : m_slots) {
        s.left -= dt;
        if (s.left <= 0.0f) s = Slot{};
    }
    for (float& w : m_wait) w = std::max(0.0f, w - dt);
    for (size_t i = 0; i < m_loop_release.size(); ++i) {
        if (m_loop_release[i] <= 0.0f) continue;
        m_loop_release[i] -= dt;
        if (m_loop_release[i] <= 0.0f) m_loop_used[i] = false;
    }
    for (size_t i = 0; i < m_loop_voice.size(); ++i) {
        if (m_loop_voice[i] < 0 || m_loop_quiet[i] <= 0.0f) continue;
        m_loop_quiet[i] += dt;
        if (m_loop_quiet[i] < kLoopLinger) continue;
        const int voice = m_loop_voice[i];
        m_mixer.stop(voice, 0.1f);
        m_loop_release[(size_t)(voice - kOneShots)] = 0.2f;
        m_loop_voice[i] = -1;
        m_loop_quiet[i] = 0.0f;
    }
}

// Voz livre; cheias, a do som menos importante, e entre iguais a mais baixa. -1 = o novo e' que fica de fora.
int Voices::free_slot(int priority, float level) const {
    int worst = -1;
    for (int i = 0; i < kOneShots; ++i) {
        const Slot& s = m_slots[(size_t)i];
        if (s.sound == Sfx::Count) return i;
        if (worst < 0) { worst = i; continue; }
        const Slot& w = m_slots[(size_t)worst];
        const int a = info(s.sound).priority, b = info(w.sound).priority;
        if (a < b || (a == b && s.level < w.level)) worst = i;
    }
    const Slot& w = m_slots[(size_t)worst];
    const int lowest = info(w.sound).priority;
    return lowest < priority || (lowest == priority && w.level < level) ? worst : -1;
}

bool Voices::play(Sfx sound, const Shape& shape) {
    const SfxInfo& about = info(sound);
    const float level = std::max(shape.left, shape.right);
    if (level < kInaudible || m_wait[(size_t)sound] > 0.0f) return false;

    int same = 0, quietest = -1;
    for (int i = 0; i < kOneShots; ++i) {
        const Slot& s = m_slots[(size_t)i];
        if (s.sound != sound) continue;
        ++same;
        if (quietest < 0 || s.level < m_slots[(size_t)quietest].level) quietest = i;
    }
    int voice = -1;
    if (same < about.limit) voice = free_slot(about.priority, level);
    else if (m_slots[(size_t)quietest].level < level) voice = quietest;
    if (voice < 0) return false;

    // Variacao diferente da ultima.
    int pick = about.variations > 1 ? m_dice.below(about.variations - (m_last[(size_t)sound] ? 1 : 0)) : 0;
    if (about.variations > 1 && m_last[(size_t)sound] && pick >= m_last[(size_t)sound] - 1) ++pick;
    const Clip* clip = m_bank.clip(sound, pick);
    if (!clip) return false;
    m_last[(size_t)sound] = pick + 1;

    Shape varied = shape;
    varied.pitch *= 1.0f + m_dice.between(-about.jitter, about.jitter);
    const float breath = 1.0f + m_dice.between(-about.jitter, about.jitter);
    varied.left *= about.gain*breath;
    varied.right *= about.gain*breath;
    m_mixer.play(voice, clip, about.bus, varied, false, 0.0f);
    m_slots[(size_t)voice] = {sound, clip->seconds()/std::max(varied.pitch, 0.05f), level};
    m_wait[(size_t)sound] = about.gap;
    return true;
}

void Voices::loop(Loop loop, const Shape& shape, float fade_seconds) {
    int& voice = m_loop_voice[(size_t)loop];
    const LoopInfo& about = info(loop);
    Shape scaled = shape;
    scaled.left *= about.gain;
    scaled.right *= about.gain;
    const bool quiet = std::max(scaled.left, scaled.right) < kInaudible;
    if (voice < 0) {
        const Clip* clip = quiet ? nullptr : m_bank.clip(loop);
        if (!clip) return;
        const auto free = std::find(m_loop_used.begin(), m_loop_used.end(), false);
        if (free == m_loop_used.end()) return;
        *free = true;
        voice = kOneShots + (int)(free - m_loop_used.begin());
        m_mixer.play(voice, clip, about.bus, scaled, true, fade_seconds, m_dice.below(clip->frames));
    } else {
        m_mixer.shape(voice, scaled);
    }
    float& silent = m_loop_quiet[(size_t)loop];
    silent = quiet ? std::max(silent, 0.001f) : 0.0f;
}

void Voices::stop_all(float fade_seconds) {
    for (int i = 0; i < kOneShots; ++i) {
        Slot& s = m_slots[(size_t)i];
        if (s.sound == Sfx::Count || info(s.sound).bus == Bus::Interface) continue;
        m_mixer.stop(i, fade_seconds);
        s.left = std::min(s.left, fade_seconds);
    }
    for (size_t i = 0; i < m_loop_voice.size(); ++i) {
        if (m_loop_voice[i] < 0) continue;
        m_mixer.stop(m_loop_voice[i], fade_seconds);
        m_loop_release[(size_t)(m_loop_voice[i] - kOneShots)] = fade_seconds + 0.1f;
        m_loop_voice[i] = -1;
        m_loop_quiet[i] = 0.0f;
    }
}

int Voices::playing() const { return (int)std::count_if(m_slots.begin(), m_slots.end(), [](const Slot& s) { return s.sound != Sfx::Count; }); }

int Voices::playing(Sfx sound) const { return (int)std::count_if(m_slots.begin(), m_slots.end(), [&](const Slot& s) { return s.sound == sound; }); }

}  // namespace audio
