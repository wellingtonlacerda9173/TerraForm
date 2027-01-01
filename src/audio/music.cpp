#include "audio/music.h"

#include <algorithm>

namespace audio {

namespace {

constexpr float kFirstWait = 20.0f;             // ao comecar a jogar: o mundo fala primeiro
constexpr float kHomeWait = 6.0f;               // da porta da base ate' a musica dela
constexpr float kCalmOut = 5.0f;                // o lugar mudou no meio da faixa
constexpr float kHandOver = 3.0f;               // de uma faixa de luta para a seguinte
constexpr float kSpeechGain = 0.40f, kPauseGain = 0.55f;

float toward(float value, float wanted, float step) { return value < wanted ? std::min(wanted, value + step) : std::max(wanted, value - step); }

bool calm(Mood mood) { return mood == Mood::Explore || mood == Mood::Night || mood == Mood::Base || mood == Mood::Alive; }

// Farol, primeira chuva e creditos: nada menor que um chefe passa por cima.
bool big(int track) {
    if (track < 0) return false;
    const Track& t = tracks()[(size_t)track];
    return t.mood == Mood::Milestone && t.cue != MusicCue::MissionDone;
}

Mood place_of(const Moment& now) {
    if (now.in_base) return Mood::Base;
    if (now.alive) return Mood::Alive;
    return now.night ? Mood::Night : Mood::Explore;
}

}  // namespace

// Piano e cordas, e so': Kimiko Ishizaka, o quarteto e a orquestra do Musopen (assets/CREDITS.md), todos na mesma sala.
// A Aria das Goldberg e' o tema da Aurora, sem nunca tocar o comeco famoso: dissolvida no planeta morto (explora_eco),
// a segunda metade dentro da base, e o fim dela a cada missao cumprida.
const std::vector<Track>& tracks() {
    static const std::vector<Track> all = {
        {"explora_estepes", Mood::Explore, MusicCue::None},
        {"explora_horizonte", Mood::Explore, MusicCue::None},
        {"explora_andantino", Mood::Explore, MusicCue::None},
        {"explora_vazio", Mood::Explore, MusicCue::None},
        {"explora_eco", Mood::Explore, MusicCue::None},
        {"noite_malinconia", Mood::Night, MusicCue::None},
        {"noite_canone", Mood::Night, MusicCue::None},
        {"noite_dissonancia", Mood::Night, MusicCue::None},
        {"base_aria", Mood::Base, MusicCue::None},
        {"base_variacao9", Mood::Base, MusicCue::None},
        {"base_variacao13", Mood::Base, MusicCue::None},
        {"vivo_lento", Mood::Alive, MusicCue::None},
        {"vivo_noturno", Mood::Alive, MusicCue::None},
        {"vivo_variacao24", Mood::Alive, MusicCue::None},
        {"tensao_quarteto1", Mood::Tension, MusicCue::None},
        {"tensao_quarteto2", Mood::Tension, MusicCue::None},
        {"chefe_brahms", Mood::Boss, MusicCue::None},
        {"chefe_marcha", Mood::Boss, MusicCue::None},
        {"marco_missao", Mood::Milestone, MusicCue::MissionDone},
        {"marco_farol", Mood::Milestone, MusicCue::Beacon},
        {"marco_chuva", Mood::Milestone, MusicCue::FirstRain},
        {"marco_creditos", Mood::Milestone, MusicCue::Credits},
    };
    return all;
}

std::vector<int> tracks_of(Mood mood) {
    std::vector<int> found;
    for (size_t i = 0; i < tracks().size(); ++i)
        if (tracks()[i].mood == mood) found.push_back((int)i);
    return found;
}

int track_for(MusicCue cue) {
    for (size_t i = 0; i < tracks().size(); ++i)
        if (cue != MusicCue::None && tracks()[i].cue == cue) return (int)i;
    return -1;
}

int MusicDirector::pick(Mood mood) {
    uint32_t& heard = m_heard[(size_t)mood];
    std::vector<int> all = tracks_of(mood), fresh;
    for (const int t : all)
        if (!(heard & 1u << t)) fresh.push_back(t);
    if (fresh.empty()) {
        heard = 0;
        fresh = all;
    }
    if (fresh.size() > 1) fresh.erase(std::remove(fresh.begin(), fresh.end(), m_last[(size_t)mood] - 1), fresh.end());
    const int chosen = fresh[(size_t)m_dice.below((int)fresh.size())];
    heard |= 1u << chosen;
    return chosen;
}

// O mesmo marco de novo nao recomeca a faixa (religar os tres postes tocaria o inicio tres vezes), e a missao cumprida nao
// corta nem apaga um marco maior.
void MusicDirector::cue(MusicCue cue) {
    const int track = track_for(cue);
    if (track < 0 || track == m_track) return;
    if (!big(track) && (big(m_track) || big(m_cue))) return;
    m_cue = track;
}

MusicOrder MusicDirector::start(Mood mood, int track, float fade_in, float fade_out) {
    m_mood = mood;
    m_track = track;
    m_last[(size_t)mood] = track + 1;
    m_left = 1e6f;                              // ate' length() dizer
    return {true, track, fade_in, fade_out};
}

MusicOrder MusicDirector::silence(float fade_out) {
    const bool sounding = m_track >= 0;
    m_track = -1;
    m_mood = Mood::Silent;
    m_quiet = m_dice.between(kQuietMin, kQuietMax);
    return {sounding, -1, 0.0f, fade_out};
}

MusicOrder MusicDirector::update(float dt, const Moment& now) {
    follow_gain(dt, now);
    if (now.title && !kMusicOnTitle) {
        calm_down();
        m_cue = -1;
        const MusicOrder quiet = silence(2.0f);
        m_quiet = kFirstWait;
        return quiet;
    }
    follow_danger(dt, now);
    follow_place(dt, now);
    if (m_track >= 0) {
        m_left -= dt;
        if (m_left <= 0.0f) silence(0.0f);      // acabou sozinha: nada a mandar
    }

    if (now.dead) {
        calm_down();
        return m_track >= 0 ? silence(2.0f) : MusicOrder{};
    }
    const bool held = now.boss || (!big(m_cue) && now.threat > 0.0f);
    if (m_cue >= 0 && !held) {
        const int track = m_cue;
        m_cue = -1;
        calm_down();                            // sem mais perigo a luta acabou: o resto dela nao passa por cima do marco
        return start(Mood::Milestone, track, 0.05f, 2.0f);
    }
    if (big(m_track) && !now.boss) return {};
    if (now.boss) return fight(Mood::Boss);
    if (m_fighting) return fight(Mood::Tension);
    if (m_mood == Mood::Tension || m_mood == Mood::Boss) return silence(kFightOut);
    return rest(dt, now);
}

void MusicDirector::calm_down() {
    m_fighting = false;
    m_threat = 0.0f;
}

void MusicDirector::follow_gain(float dt, const Moment& now) {
    const float wanted = (now.speaking ? kSpeechGain : 1.0f)*(now.paused ? kPauseGain : 1.0f);
    m_gain = toward(m_gain, wanted, dt/(wanted < m_gain ? 0.5f : 2.0f));
}

// Conta depois de durar um pouco; depois de contar, qualquer resto de perigo segura a luta.
void MusicDirector::follow_danger(float dt, const Moment& now) {
    const bool danger = now.threat >= 1.0f || (m_fighting && now.threat > 0.0f);
    if (!now.paused) m_threat = toward(m_threat, danger ? 1.0f : 0.0f, dt/(danger ? kThreatRise : kThreatFall));
    if (m_threat >= 1.0f) m_fighting = true;
    if (m_threat <= 0.0f) m_fighting = false;
}

void MusicDirector::follow_place(float dt, const Moment& now) {
    const Mood place = place_of(now);
    if (place != m_new_place) {
        m_new_place = place;
        m_place_time = 0.0f;
    }
    m_place_time += dt;
    m_silent_for = m_track >= 0 ? 0.0f : m_silent_for + dt;
    if (m_place_time < kPlaceHold || m_place == m_new_place) return;
    m_place = m_new_place;
    // Visita 'a base costuma ser curta: ela nao espera o sorteio, so' o silencio minimo.
    if (m_place == Mood::Base) m_quiet = std::min(m_quiet, std::max(kHomeWait, kQuietMin - m_silent_for));
}

MusicOrder MusicDirector::fight(Mood mood) {
    if (m_mood != mood) return start(mood, pick(mood), kFightIn, kFightIn);
    return m_left < kHandOver ? start(mood, pick(mood), kHandOver, kHandOver) : MusicOrder{};
}

// O dia do jogo tem quatro minutos: a virada da noite deixa a faixa terminar. So' a porta da base a interrompe:
// quem entra passa de uma musica 'a outra; quem sai volta ao vento.
MusicOrder MusicDirector::rest(float dt, const Moment& now) {
    if (calm(m_mood) && (m_mood == Mood::Base) != (m_place == Mood::Base))
        return m_place == Mood::Base ? start(m_place, pick(m_place), kCalmOut, kCalmOut) : silence(kCalmOut);
    if (m_track >= 0 || now.paused) return {};
    m_quiet -= dt;
    if (m_quiet > 0.0f) return {};
    return start(m_place, pick(m_place), 0.05f, 0.0f);
}

}  // namespace audio
