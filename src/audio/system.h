#pragma once

#include "audio/ambience.h"
#include "audio/foley.h"
#include "audio/music.h"
#include "audio/narrator.h"
#include "audio/scene.h"
#include "audio/voices.h"

#include <future>
#include <memory>

enum class Rumble : uint8_t;

// O som inteiro do jogo, menos a placa. O jogo liga render() 'a placa; os testes e a mistura de conferencia o chamam
// direto e ouvem exatamente a mesma coisa.
namespace audio {

class System {
public:
    ~System();

    // `wait`: carrega e abre faixas na hora, sem segundo plano; da' sempre o mesmo resultado.
    void start(bool wait);
    void volumes(float music, float sfx, float narration);      // 0..1; zero e' desligado
    void update(float dt, const Scene& scene);
    void render(float* stereo, int frames) { m_mixer.render(stereo, frames); }

    // `from` nulo: colado no jogador.
    bool play(Sfx sound, float strength = 1.0f, float pitch = 1.0f, const Source* from = nullptr);
    void charge(float level) { m_foley.charge(level); }         // a pistola carregando, 0..1; zero cala
    void cue(MusicCue cue) { m_music.cue(cue); }
    void speech(float seconds, bool radio);
    void stop_speech();
    Narrator& narrator() { return m_narrator; }

    const Ear& ear() const { return m_scene.ear; }
    const Bank& bank() const { return m_bank; }
    const Voices& voices() const { return m_voices; }
    const MusicDirector& music() const { return m_music; }
    float bus_gain(Bus bus) const { return m_gain[(size_t)bus]; }

private:
    void notice(const Scene& before, const Scene& now);     // o que se ouve por ter mudado
    bool speaking(float dt);
    void follow(const MusicOrder& order);
    void set_bus(Bus bus, float gain);

    Bank m_bank;
    Mixer m_mixer;
    Voices m_voices{m_mixer, m_bank};
    Narrator m_narrator{m_mixer};
    Ambience m_ambience;
    Foley m_foley;
    MusicDirector m_music;
    Scene m_scene;

    std::future<std::unique_ptr<Stream>> m_opening;
    float m_fade_in = 0.0f;
    int m_deck = 0;
    float m_music_volume = 0.6f, m_sfx_volume = 0.8f, m_narration_volume = 0.8f, m_speech = 0.0f;
    std::array<float, (size_t)Bus::Count> m_gain{};
    bool m_wait = false, m_in_room = false, m_silent_world = false;
};

// A raylib mistura cada som com uma lei de lado que, no meio, da' 0,5*0,5*(3 - 0,25) = 0,6875 (MixAudioFrames, raudio.c):
// sem devolver isso o jogo inteiro sai 3 dB abaixo do que foi misturado. O pico continua no teto do limitador.
constexpr float kCardGain = 1.0f/0.6875f;

// O som do jogo inteiro sem abrir a placa, para os testes ouvirem o que o resto do jogo pede por audio.h.
// shutdown_game_audio() o fecha.
System& start_without_card();

// Que gravacao atende cada pedido antigo de criatura, e em que tom: pura, para os testes.
struct Pick { Sfx sound; float pitch; };
float throat(float pitch);                      // EnemyArchetype::sound_pitch -> tom da gravacao, que nao aguenta extremos
Pick howl_of(float pitch);                      // abaixo de 0,6 quem ruge e' o Guardiao
Pick stomp_of(float pitch);                     // de 1,5 em diante e' so' a pata de um bicho andando
Pick laser_of(int weapon_level);
Pick charged_laser_of(float charge, float& volume);     // quanto mais carga, mais grave e mais alto
bool feel_of(Rumble event, float strength, Pick& out, float& volume);   // o que a vibracao tambem faz soar

}  // namespace audio
