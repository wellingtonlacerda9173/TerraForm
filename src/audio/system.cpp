#include "audio/system.h"

#include "rumble.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <exception>

namespace audio {

namespace {
constexpr float kMissingTrack = 30.0f;          // faixa que nao abriu conta como silencio, e nao como nova tentativa por quadro
constexpr float kSpeechAmbience = 0.75f, kSpeechEffects = 0.75f;        // os efeitos, so' com voz por cima deles
constexpr float kNarrationGain = 1.6f;          // as gravacoes estao em -18 LUFS: no volume de fabrica (80%) saem assim
constexpr float kRoomSeconds = 1.3f, kRoomDamping = 0.45f;

// Uma excecao daqui sairia por m_opening.get(), no meio do quadro do jogo.
std::unique_ptr<Stream> open_track(const std::string& path) {
    try {
        return Stream::open(path);
    } catch (const std::exception&) {
        return nullptr;
    }
}
}  // namespace

System::~System() {
    if (m_opening.valid()) m_opening.wait();
    m_mixer.clear();
    m_bank.unload();
}

void System::start(bool wait) {
    m_wait = wait;
    m_gain.fill(-1.0f);
    m_scene.title = true;
    m_narrator.start(wait);
    if (wait) m_bank.load();
    else m_bank.load_in_background();
}

void System::volumes(float music, float sfx, float narration) {
    m_music_volume = std::clamp(music, 0.0f, 1.0f);
    m_sfx_volume = std::clamp(sfx, 0.0f, 1.0f);
    m_narration_volume = std::clamp(narration, 0.0f, 1.0f);
    m_narrator.enable(m_narration_volume > 0.0f);
}

void System::set_bus(Bus bus, float gain) {
    float& now = m_gain[(size_t)bus];
    if (std::fabs(now - gain) < 1e-4f) return;
    now = gain;
    m_mixer.bus(bus, gain);
}

void System::notice(const Scene& before, const Scene& now) {
    const bool playing = !(before.title || before.paused || before.dead || now.title || now.paused || now.dead);
    if (!playing) return;                       // entre dois mundos, a diferenca nao e' acontecimento
    if (now.in_base != before.in_base) play(Sfx::Airlock);
    if (now.panel != before.panel) play(now.panel ? Sfx::UiConfirm : Sfx::UiBack, 0.6f);
    if (now.posts == before.posts + 1) cue(MusicCue::Beacon);
}

// O texto da fala para com o jogo parado, um painel aberto ou uma escolha na tela (ui/hud.cpp): a voz e a conta daqui param
// junto, e o resto da fala volta a abaixar a musica quando ele voltar.
bool System::speaking(float dt) {
    if (m_scene.title) stop_speech();
    const bool held = m_scene.paused || m_scene.dead || m_scene.panel || m_scene.choosing;
    if (m_narrator.update(dt, held)) m_speech = m_narrator.left();      // com gravacao, vale a duracao dela
    if (held) return false;
    m_speech = std::max(0.0f, m_speech - dt);
    return m_speech > 0.0f;
}

void System::update(float dt, const Scene& scene) {
    const Scene before = m_scene;
    m_scene = scene;
    m_voices.update(dt);
    notice(before, scene);

    const bool silent_world = scene.paused || scene.dead, speech = speaking(dt);
    if (silent_world && !m_silent_world) m_voices.stop_all(0.35f);
    m_silent_world = silent_world;
    if (scene.in_base != m_in_room) {
        m_in_room = scene.in_base;
        m_mixer.room(m_in_room ? kRoomSeconds : 0.0f, kRoomDamping);
    }
    m_foley.update(dt, scene, m_voices);
    m_ambience.update(dt, scene, m_voices);
    follow(m_music.update(dt, moment_of(scene, speech)));

    // O ouvido nao e' linear: meio controle tem de soar como metade.
    const float music = m_music_volume*m_music_volume, sfx = m_sfx_volume*m_sfx_volume, narration = m_narration_volume*m_narration_volume;
    set_bus(Bus::Music, 1.6f*music*m_music.gain());
    set_bus(Bus::Effects, 1.3f*sfx*(speech && m_narrator.left() > 0.0f ? kSpeechEffects : 1.0f));
    set_bus(Bus::Ambience, 1.3f*sfx*(speech ? kSpeechAmbience : 1.0f));
    set_bus(Bus::Interface, 1.3f*sfx);
    set_bus(Bus::Narration, kNarrationGain*narration);
    m_mixer.send(dt);
}

void System::follow(const MusicOrder& order) {
    if (order.change) {
        m_mixer.stop_music(m_deck, std::max(order.fade_out, 0.05f));
        if (m_opening.valid()) m_opening.wait();
        m_opening = {};
        if (order.track >= 0) {
            const std::string path = sound_path(std::string("music/") + tracks()[(size_t)order.track].file);
            m_fade_in = order.fade_in;
            m_opening = std::async(m_wait ? std::launch::deferred : std::launch::async, open_track, path);
        }
    }
    if (!m_opening.valid()) return;
    if (!m_wait && m_opening.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    std::unique_ptr<Stream> stream = m_opening.get();
    m_music.length(stream ? stream->seconds() : kMissingTrack);
    if (!stream) return;
    m_deck = (m_deck + 1) % kDecks;
    m_mixer.music(m_deck, std::move(stream), m_fade_in);
}

bool System::play(Sfx sound, float strength, float pitch, const Source* from) {
    const SfxInfo& about = info(sound);
    // A interface sai da tela, e nao do mundo: sem lugar, sem sala e sem agua no meio.
    if (about.bus == Bus::Interface) return m_voices.play(sound, hear_self(Ear{}, strength, pitch));
    if (m_silent_world) return false;
    // Os interiores ficam longe do mundo de fora: o que alcanca quem esta' la' dentro tambem e' de dentro, sem parede no meio.
    const Shape shape = from ? hear(m_scene.ear, from->x, from->y, from->z, about.reach, !m_scene.in_base, strength, pitch)
                             : hear_self(m_scene.ear, strength, pitch);
    return m_voices.play(sound, shape);
}

void System::speech(float seconds, bool radio) {
    m_speech = std::max(m_speech, seconds);
    if (radio) play(Sfx::Radio);
}

void System::stop_speech() {
    m_narrator.cut();
    m_speech = 0.0f;
}

// ============= Escolhas =============
float throat(float pitch) { return std::pow(std::max(pitch, 0.05f), 0.6f); }

Pick howl_of(float pitch) { return pitch < 0.6f ? Pick{Sfx::GuardianRoar, pitch/0.45f} : Pick{Sfx::CreatureHowl, pitch}; }

Pick stomp_of(float pitch) { return pitch < 1.5f ? Pick{Sfx::GuardianStep, 0.7f + 0.3f*pitch} : Pick{Sfx::CreatureStep, pitch/1.8f}; }

Pick laser_of(int weapon_level) {
    constexpr Sfx kByLevel[] = {Sfx::Laser1, Sfx::Laser2, Sfx::Laser3};
    return {kByLevel[std::clamp(weapon_level, 1, 3) - 1], 1.0f};
}

Pick charged_laser_of(float charge, float& volume) {
    volume = 0.7f + 0.3f*charge;
    return {Sfx::LaserCharged, 1.2f - 0.2f*charge};
}

bool feel_of(Rumble event, float strength, Pick& out, float& volume) {
    volume = 1.0f;
    switch (event) {
        case Rumble::Dig: out = {Sfx::ToolHit, 1.0f}; return true;
        case Rumble::Break: out = {Sfx::RockBreak, 1.0f}; return true;
        case Rumble::Done: out = {Sfx::UiConfirm, 1.0f}; return true;
        case Rumble::Denied: out = {Sfx::UiDenied, 1.0f}; return true;
        case Rumble::LowAir: out = {Sfx::UiWarning, 1.0f}; return true;
        case Rumble::Crash:
            out = {Sfx::RoverCrash, 1.1f - 0.2f*strength};
            volume = 0.3f + 0.7f*strength;
            return true;
        case Rumble::Quake:
            out = {Sfx::Rumble, 1.0f};
            volume = strength;
            return strength > 0.35f;            // tranco pequeno de tiro ou pouso nao e' terremoto
        default: return false;                  // tiro, carga, golpe, pouso e jato ja' tem som proprio
    }
}

}  // namespace audio
