#pragma once

#include "audio/bank.h"
#include "audio/dice.h"

#include <array>

// Quem toca em que voz do mixer. Roda no lado do jogo, pelo relogio do jogo: da' o mesmo resultado sem placa de som.
namespace audio {

class Voices {
public:
    Voices(Mixer& mixer, const Bank& bank) : m_mixer(mixer), m_bank(bank) {}

    void update(float dt);

    // Falso: recusado (longe demais, repetido cedo demais, sem voz ou sem arquivo).
    bool play(Sfx sound, const Shape& shape);

    // Liga, ajusta ou desliga um laco. Volume zero por um tempo solta a voz.
    void loop(Loop loop, const Shape& shape, float fade_seconds = 0.6f);
    void stop_all(float fade_seconds);                      // tudo menos a interface

    int playing() const;
    int playing(Sfx sound) const;
    bool playing(Loop loop) const { return m_loop_voice[(size_t)loop] >= 0; }
    int last_variation(Sfx sound) const { return m_last[(size_t)sound]; }

private:
    struct Slot { Sfx sound = Sfx::Count; float left = 0.0f, level = 0.0f; };
    int free_slot(int priority, float level) const;

    Mixer& m_mixer;
    const Bank& m_bank;
    Dice m_dice;
    std::array<Slot, kOneShots> m_slots{};
    std::array<float, (size_t)Sfx::Count> m_wait{};         // ate' poder tocar o mesmo de novo
    std::array<int, (size_t)Sfx::Count> m_last{};           // ultima variacao + 1; 0 = nenhuma
    std::array<int, (size_t)Loop::Count> m_loop_voice = filled();
    std::array<float, (size_t)Loop::Count> m_loop_quiet{};
    std::array<bool, kLoops> m_loop_used{};
    std::array<float, kLoops> m_loop_release{};             // a voz so' volta a servir depois de sumir

    static std::array<int, (size_t)Loop::Count> filled() {
        std::array<int, (size_t)Loop::Count> none{};
        none.fill(-1);
        return none;
    }
};

}  // namespace audio
