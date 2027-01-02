#pragma once

#include <cstdint>
#include <string>

enum class Rumble : uint8_t;

// ============= Audio =============
// O que o resto do jogo usa. Sem placa de som (testes, --verify) toda chamada e' aceita e nada toca.
// Os modulos ficam em src/audio/: mixer, clipes, vozes, audicao, diretor da musica e ambiente.

void init_game_audio();                 // abre a placa; os arquivos de assets/sounds carregam em segundo plano
void shutdown_game_audio();
void update_game_audio(float dt);       // uma vez por quadro, em qualquer tela

// Volumes de 0 a 1. `sfx` vale para efeitos, ambiente e interface.
void apply_audio_settings(float music_volume, bool music_enabled, float sfx_volume, bool sfx_enabled, float narration_volume,
                          bool narration_enabled);

// ============= Musica e fala =============
// Marcos da historia. Entram na hora, por cima da faixa em curso; numa luta com chefe, esperam ela acabar.
enum class MusicCue : uint8_t { None, MissionDone, Beacon, FirstRain, Credits };
void play_music_cue(MusicCue cue);

// O tema da primeira chuva DESTE mundo. Quem chama garante que e' a primeira, e chama uma vez so', no quadro em que grava
// isso no save: o som e o clima nao guardam nada de um mundo para o outro.
void audio_first_rain();

// Comecou uma fala de `seconds`: a musica abaixa ate' ela terminar. `radio`: abre com o toque do comunicador.
void audio_speech(float seconds, bool radio);

// ============= Narracao =============
// Uma fala da campanha: `voice` e' "lia", "helena" ou "aurora", e `text` o texto exato da legenda. So' uma por vez: a nova
// corta a anterior. Sem gravacao, ou com a narracao desligada, nada toca e a legenda segue pelo tempo de leitura.
void play_voice_line(const std::string& voice, const std::string& text);
void prepare_voice_line(const std::string& voice, const std::string& text);     // a seguinte: carrega antes da vez dela
void stop_voice_line();
bool voice_line_playing();              // verdadeiro tambem com ela em espera, na pausa ou numa escolha

// ============= Interface =============
enum class UiSound : uint8_t { Focus, Confirm, Back, Denied, Warning, MissionNew, MissionDone, Checkpoint, Scan, Count };
void play_ui_sound(UiSound sound);
void play_feel_sound(Rumble event, float strength);     // chamada por rumble(): o que vibra tambem soa, com ou sem controle

// ============= Mundo =============
// Enquanto viver, todo som pedido sai de (x, z): distancia, lado e parede entram na conta.
//     SoundFrom here(c.x, c.z);
//     play_creature_howl_sound(1.0f);
class SoundFrom {
public:
    SoundFrom(float x, float z);
    ~SoundFrom();
    SoundFrom(const SoundFrom&) = delete;
    SoundFrom& operator=(const SoundFrom&) = delete;

    const float x, z;

private:
    const SoundFrom* m_before;
};

enum class WorldSound : uint8_t {
    Explosion,          // meteoro, mina, carga
    Rumble,             // tremor: terra roncando
    RockBreak, RockFall, IceCrack, MetalHit, MetalBreak,
    Steam, Spark, Splash,
    Build, BuildDone,   // peca posta; modulo que entra em servico
    Airlock,
    Gust, Thunder,
    FuseBeep,           // um bipe da contagem de um explosivo
    Count
};
void play_world_sound(WorldSound sound, float strength = 1.0f);

void play_laser_fire_sound();           // o timbre segue o nivel da pistola
void play_laser_impact_sound();

// Tiro carregado. Este e' o unico ponto de contato com o som, e quem chama e' so' o gatilho (creatures/combat.cpp):
// Start uma vez, Level a cada quadro enquanto segura, e no fim Release (disparou) ou Cancel. `level` vai de 0 a 1.
enum class ChargeSound { Start, Level, Release, Cancel };
void laser_charge_sound(ChargeSound event, float level);

void play_meteor_impact_sound();
void play_steam_hiss_sound();

// ============= Criaturas =============
// `pitch` vem de EnemyArchetype::sound_pitch: grave nos pesados, agudo nos leves. `volume` de 0 a 1.
void play_creature_hit_light_sound(float pitch, float volume = 1.0f);    // corpo mole
void play_creature_hit_armored_sound(float pitch, float volume = 1.0f);  // carapaca
void play_creature_hit_weak_sound(float pitch, float volume = 1.0f);     // ponto fraco
void play_creature_death_sound(float pitch, float volume = 1.0f);
void play_creature_windup_sound(float pitch, float volume = 1.0f);       // vai atacar
void play_creature_attack_hit_sound(float pitch, float volume = 1.0f);   // acertou o jogador
void play_creature_howl_sound(float pitch, float volume = 1.0f);         // uivo do Alfa, rugido do Guardiao
void play_creature_stomp_sound(float pitch, float volume = 1.0f);        // pata pesada, pisao, corpo que cai
