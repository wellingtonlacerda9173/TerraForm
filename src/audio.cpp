#include "audio.h"

#include "audio/system.h"
#include "creatures.h"
#include "raylib_platform.h"
#include "rumble.h"

#include <iterator>
#include <memory>

// Liga o som do jogo (src/audio/) 'a placa. O mixer entrega um sinal so'; a raylib so' o leva ate' o alto-falante.
namespace {

struct Output {
    audio::System system;
    AudioStream stream{};
    bool card = false;
};
std::unique_ptr<Output> s_output;               // nulo = sem som: nada toca

struct Volumes { float music = 0.6f, sfx = 0.8f, narration = 0.8f; };
Volumes s_volumes;

const SoundFrom* s_from = nullptr;              // o mais interno em curso

void feed(void* buffer, unsigned int frames) {
    if (s_output) s_output->system.render((float*)buffer, (int)frames);
}

void play(audio::Sfx sound, float strength = 1.0f, float pitch = 1.0f) {
    if (!s_output) return;
    if (!s_from) {
        s_output->system.play(sound, strength, pitch);
        return;
    }
    const audio::Source at{s_from->x, s_output->system.ear().y, s_from->z, true};
    s_output->system.play(sound, strength, pitch, &at);
}

void play(audio::Pick pick, float strength) { play(pick.sound, strength, pick.pitch); }

}  // namespace

static void start_system(bool wait) {
    s_output = std::make_unique<Output>();
    s_output->system.start(wait);
    s_output->system.volumes(s_volumes.music, s_volumes.sfx, s_volumes.narration);
}

void init_game_audio() {
    InitAudioDevice();
    if (!IsAudioDeviceReady()) return;
    start_system(false);
    s_output->card = true;
    s_output->stream = LoadAudioStream((unsigned)audio::kRate, 32, 2);
    SetAudioStreamVolume(s_output->stream, audio::kCardGain);
    SetAudioStreamCallback(s_output->stream, feed);
    PlayAudioStream(s_output->stream);
}

audio::System& audio::start_without_card() {
    start_system(true);
    return s_output->system;
}

void shutdown_game_audio() {
    if (!s_output) return;
    if (s_output->card) {
        UnloadAudioStream(s_output->stream);    // dai' em diante a placa nao chama mais feed()
        CloseAudioDevice();
    }
    s_output.reset();
}

void update_game_audio(float dt) {
    if (s_output) s_output->system.update(dt, audio::read_scene());
}

void apply_audio_settings(float music_volume, bool music_enabled, float sfx_volume, bool sfx_enabled, float narration_volume,
                          bool narration_enabled) {
    s_volumes = {music_enabled ? music_volume : 0.0f, sfx_enabled ? sfx_volume : 0.0f, narration_enabled ? narration_volume : 0.0f};
    if (s_output) s_output->system.volumes(s_volumes.music, s_volumes.sfx, s_volumes.narration);
}

void play_music_cue(MusicCue cue) {
    if (s_output) s_output->system.cue(cue);
}

void audio_first_rain() { play_music_cue(MusicCue::FirstRain); }

void audio_speech(float seconds, bool radio) {
    if (s_output) s_output->system.speech(seconds, radio);
}

void play_voice_line(const std::string& voice, const std::string& text) {
    if (s_output) s_output->system.narrator().say(audio::line_file(voice, text));
}

void prepare_voice_line(const std::string& voice, const std::string& text) {
    if (s_output) s_output->system.narrator().prepare(audio::line_file(voice, text));
}

void stop_voice_line() {
    if (s_output) s_output->system.stop_speech();
}

bool voice_line_playing() { return s_output && s_output->system.narrator().busy(); }

// ============= De onde vem =============
SoundFrom::SoundFrom(float from_x, float from_z) : x(from_x), z(from_z), m_before(s_from) { s_from = this; }
SoundFrom::~SoundFrom() { s_from = m_before; }

// ============= Interface e mundo =============
void play_ui_sound(UiSound sound) {
    using audio::Sfx;
    constexpr Sfx kSounds[] = {Sfx::UiFocus, Sfx::UiConfirm, Sfx::UiBack, Sfx::UiDenied, Sfx::UiWarning, Sfx::UiMissionNew, Sfx::UiMissionDone, Sfx::UiCheckpoint, Sfx::UiScan};
    static_assert(std::size(kSounds) == (size_t)UiSound::Count);
    if (s_output) s_output->system.play(kSounds[(size_t)sound]);
}

void play_feel_sound(Rumble event, float strength) {
    audio::Pick pick{};
    float volume = 1.0f;
    if (audio::feel_of(event, strength, pick, volume)) play(pick, volume);
}

void play_world_sound(WorldSound sound, float strength) {
    using audio::Sfx;
    constexpr Sfx kSounds[] = {Sfx::Explosion, Sfx::Rumble, Sfx::RockBreak, Sfx::RockFall, Sfx::IceCrack, Sfx::MetalHit, Sfx::MetalBreak, Sfx::Steam, Sfx::Spark, Sfx::Splash, Sfx::Build, Sfx::BuildDone, Sfx::Airlock, Sfx::Gust, Sfx::Thunder, Sfx::FuseBeep};
    static_assert(std::size(kSounds) == (size_t)WorldSound::Count);
    play(kSounds[(size_t)sound], strength);
}

void play_laser_fire_sound() { play(audio::laser_of(weapon_level()), 1.0f); }
void play_laser_impact_sound() { play(audio::Sfx::LaserHit); }

void laser_charge_sound(ChargeSound event, float level) {
    if (!s_output) return;
    const bool holding = event == ChargeSound::Start || event == ChargeSound::Level;
    s_output->system.charge(holding ? level : 0.0f);
    if (event != ChargeSound::Release) return;
    float volume = 1.0f;
    const audio::Pick shot = audio::charged_laser_of(level, volume);
    play(shot, volume);
}

void play_meteor_impact_sound() { play(audio::Sfx::Explosion); }
void play_steam_hiss_sound() { play(audio::Sfx::Steam); }

// ============= Criaturas =============
// Criatura sempre tem lugar (sound_at). Sem lugar, quem pede e' a campanha, que tomou estes sons emprestados quando nao
// havia outros: o golpe no ponto fraco e' o gelo que racha, o aviso e' o bipe da carga, o acerto e' o jogador ferido.
void play_creature_hit_light_sound(float pitch, float volume) { play(audio::Sfx::CreatureHitSoft, volume, audio::throat(pitch)); }
void play_creature_hit_armored_sound(float pitch, float volume) { play(audio::Sfx::CreatureHitHard, volume, audio::throat(pitch)); }
void play_creature_hit_weak_sound(float pitch, float volume) {
    if (s_from) play(audio::Sfx::CreatureHitWeak, volume, audio::throat(pitch));
    else play(audio::Sfx::IceCrack, volume, 0.45f + pitch);
}
void play_creature_death_sound(float pitch, float volume) { play(audio::Sfx::CreatureDeath, volume, audio::throat(pitch)); }
void play_creature_windup_sound(float pitch, float volume) {
    if (s_from) play(audio::Sfx::CreatureAlert, volume, audio::throat(pitch));
    else play(audio::Sfx::FuseBeep, volume);
}
void play_creature_attack_hit_sound(float pitch, float volume) { play(s_from ? audio::Sfx::CreatureAttack : audio::Sfx::Hurt, volume, audio::throat(pitch)); }
void play_creature_howl_sound(float pitch, float volume) { play(audio::howl_of(pitch), volume); }
void play_creature_stomp_sound(float pitch, float volume) { play(audio::stomp_of(pitch), volume); }
