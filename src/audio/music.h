#pragma once

#include "audio.h"
#include "audio/dice.h"

#include <array>
#include <vector>

// Quando a musica entra, qual e como sai. So' decide: nao conhece placa de som, arquivo nem o resto do jogo.
namespace audio {

// Pedido do jogador: nada de musica na tela de titulo, so' o vento. Trocar aqui muda isso no jogo inteiro.
constexpr bool kMusicOnTitle = false;

enum class Mood : uint8_t { Silent, Explore, Night, Base, Alive, Tension, Boss, Milestone };

struct Track {
    const char* file;                       // em assets/sounds/music, sem extensao
    Mood mood;
    MusicCue cue;                           // so' em Mood::Milestone
};
const std::vector<Track>& tracks();
std::vector<int> tracks_of(Mood mood);
int track_for(MusicCue cue);

// O que se passa no jogo neste quadro.
struct Moment {
    bool title = false, dead = false, paused = false;
    bool in_base = false, night = false, alive = false;
    bool boss = false;
    float threat = 0.0f;                    // soma do perigo em volta; a partir de 1 e' luta
    bool speaking = false;
};

// Uma ordem por quadro, no maximo. `track` -1 = so' silenciar.
struct MusicOrder { bool change = false; int track = -1; float fade_in = 0.0f, fade_out = 0.0f; };

class MusicDirector {
public:
    static constexpr float kQuietMin = 60.0f, kQuietMax = 180.0f;   // silencio entre faixas calmas, em segundos
    static constexpr float kFightIn = 1.0f, kFightOut = 8.0f;
    static constexpr float kThreatRise = 0.8f, kThreatFall = 12.0f; // quanto o perigo dura ate' contar, e ate' deixar de contar
    static constexpr float kPlaceHold = 6.0f;                       // quanto o lugar novo dura ate' mandar na musica

    MusicOrder update(float dt, const Moment& now);
    void length(float seconds) { m_left = seconds; }    // da faixa que update() mandou tocar, assim que ela abrir
    void cue(MusicCue cue);

    int playing() const { return m_track; }
    Mood mood() const { return m_mood; }
    bool fighting() const { return m_fighting; }
    float gain() const { return m_gain; }   // 1 = volume cheio; cai na fala e na pausa

private:
    void follow_gain(float dt, const Moment& now);
    void follow_danger(float dt, const Moment& now);
    void follow_place(float dt, const Moment& now);
    MusicOrder fight(Mood mood);                        // mantem ou emenda a musica de luta
    MusicOrder rest(float dt, const Moment& now);       // sem luta nem marco: o lugar e o silencio decidem
    MusicOrder start(Mood mood, int track, float fade_in, float fade_out);
    MusicOrder silence(float fade_out);
    void calm_down();
    int pick(Mood mood);

    Dice m_dice{0x1A57BEEFu};
    Mood m_mood = Mood::Silent, m_place = Mood::Explore, m_new_place = Mood::Explore;
    int m_track = -1, m_cue = -1;
    float m_left = 0.0f;                    // da faixa em curso
    float m_quiet = 20.0f;                  // ate' a proxima faixa calma
    float m_silent_for = 0.0f;              // desde a ultima nota
    float m_place_time = 0.0f, m_threat = 0.0f, m_gain = 1.0f;
    bool m_fighting = false;
    std::array<uint32_t, 8> m_heard{};      // por clima: o que ja' tocou desta volta
    std::array<int, 8> m_last{};            // por clima: a ultima, mais 1; 0 = nenhuma
};

}  // namespace audio
