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
    if (fresh.size() > 1) fresh.erase(std::remove(fresh.begin(), fresh.end(), m_last), fresh.end());
    const int chosen = fresh[(size_t)m_dice.below((int)fresh.size())];
    heard |= 1u << chosen;
    return chosen;
}

MusicOrder MusicDirector::start(Mood mood, int track, float fade_in, float fade_out) {
    m_mood = mood;
    m_track = m_last = track;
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
    const float wanted = (now.speaking ? kSpeechGain : 1.0f)*(now.paused ? kPauseGain : 1.0f);
    m_gain = toward(m_gain, wanted, dt/(wanted < m_gain ? 0.5f : 2.0f));

    if (now.title && !kMusicOnTitle) {
        m_fighting = false;
        m_threat = 0.0f;
        m_cue = -1;
        const MusicOrder quiet = silence(2.0f);
        m_quiet = kFirstWait;
        return quiet;
    }

    // Perigo: conta depois de durar um pouco; depois de contar, qualquer resto dele segura a luta.
    const bool danger = now.threat >= 1.0f || (m_fighting && now.threat > 0.0f);
    if (!now.paused) m_threat = toward(m_threat, danger ? 1.0f : 0.0f, dt/(danger ? kThreatRise : kThreatFall));
    if (m_threat >= 1.0f) m_fighting = true;
    if (m_threat <= 0.0f) m_fighting = false;

    const Mood place = now.in_base ? Mood::Base : now.alive ? Mood::Alive : now.night ? Mood::Night : Mood::Explore;
    if (place != m_new_place) {
        m_new_place = place;
        m_place_time = 0.0f;
    }
    m_place_time += dt;
    m_silent_for = m_track >= 0 ? 0.0f : m_silent_for + dt;
    if (m_place_time >= kPlaceHold && m_place != m_new_place) {
        m_place = m_new_place;
        // Visita 'a base costuma ser curta: ela nao espera o sorteio, so' o silencio minimo.
        if (m_place == Mood::Base) m_quiet = std::min(m_quiet, std::max(kHomeWait, kQuietMin - m_silent_for));
    }

    if (m_track >= 0) {
        m_left -= dt;
        if (m_left <= 0.0f) silence(0.0f);      // acabou sozinha: nada a mandar
    }

    if (now.dead) {
        m_fighting = false;
        m_threat = 0.0f;
        return m_track >= 0 ? silence(2.0f) : MusicOrder{};
    }
    const bool small_cue = m_cue >= 0 && tracks()[(size_t)m_cue].cue == MusicCue::MissionDone;
    if (m_cue >= 0 && !now.boss && !(small_cue && m_fighting)) {
        const int track = m_cue;
        m_cue = -1;
        return start(Mood::Milestone, track, 0.05f, 2.0f);
    }
    const bool big_moment = m_mood == Mood::Milestone && m_track >= 0 && tracks()[(size_t)m_track].cue != MusicCue::MissionDone;
    if (big_moment && !now.boss) return {};

    const Mood fight = now.boss ? Mood::Boss : m_fighting ? Mood::Tension : Mood::Silent;
    if (fight != Mood::Silent) {
        if (m_mood != fight) return start(fight, pick(fight), kFightIn, kFightIn);
        if (m_left < kHandOver) return start(fight, pick(fight), kHandOver, kHandOver);
        return {};
    }
    if (m_mood == Mood::Tension || m_mood == Mood::Boss) return silence(kFightOut);
    // O dia do jogo tem quatro minutos: a virada da noite deixa a faixa terminar. So' a porta da base a interrompe:
    // quem entra passa de uma musica 'a outra; quem sai volta ao vento.
    if (calm(m_mood) && (m_mood == Mood::Base) != (m_place == Mood::Base))
        return m_place == Mood::Base ? start(m_place, pick(m_place), kCalmOut, kCalmOut) : silence(kCalmOut);
    if (m_track >= 0 || now.paused) return {};
    m_quiet -= dt;
    if (m_quiet > 0.0f) return {};
    return start(m_place, pick(m_place), 0.05f, 0.0f);
}

}  // namespace audio
