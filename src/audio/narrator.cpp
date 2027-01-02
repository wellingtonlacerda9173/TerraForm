#include "audio/narrator.h"

#include "audio/bank.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <exception>

namespace audio {

namespace {

constexpr float kCut = 0.08f;                   // quem e' interrompido some em vez de estalar

// Sem o arquivo a fala fica so' com a legenda. Uma excecao daqui sairia por get(), no meio do quadro do jogo.
std::unique_ptr<Clip> load_line(const std::string& path) {
    try {
        auto line = std::make_unique<Clip>();
        if (decode(read_file(path), *line, kLineRate)) return line;
    } catch (const std::exception&) {
    }
    return nullptr;
}

template <class T>
bool loading(const std::future<T>& line) { return line.wait_for(std::chrono::seconds(0)) == std::future_status::timeout; }

}  // namespace

std::string line_file(const std::string& who, const std::string& text) {
    uint64_t hash = 0xCBF29CE484222325u;
    for (const char c : text) hash = (hash ^ (uint8_t)c)*0x100000001B3u;
    char digits[17];
    std::snprintf(digits, sizeof(digits), "%016llx", (unsigned long long)hash);
    return "voz/" + who + "_" + digits;
}

Narrator::Take Narrator::take(const std::string& file) const {
    return {file, std::async(m_wait ? std::launch::deferred : std::launch::async, load_line, sound_path(file))};
}

void Narrator::drop(Take& take) {
    if (take.line.valid()) m_dropped.push_back(std::move(take.line));
    take = {};
}

void Narrator::enable(bool on) {
    m_on = on;
    if (on) return;
    cut();
    drop(m_next);
}

void Narrator::say(const std::string& file) {
    cut();
    if (!m_on) return;
    if (m_next.file == file) m_now = std::move(m_next);
    else m_now = take(file);
    drop(m_next);
    m_lead = kLead;
}

void Narrator::prepare(const std::string& file) {
    if (!m_on || m_next.file == file) return;
    drop(m_next);
    m_next = take(file);
}

void Narrator::cut() {
    if (m_left > 0.0f) m_mixer.stop(kNarrator, kCut);
    m_left = 0.0f;
    drop(m_now);
}

bool Narrator::update(float dt, bool held) {
    m_dropped.erase(std::remove_if(m_dropped.begin(), m_dropped.end(), [](const Loading& line) { return !loading(line); }), m_dropped.end());
    if (held != m_held && m_left > 0.0f) m_mixer.hold(kNarrator, held);
    m_held = held;
    if (held) return false;
    if (m_left > 0.0f) {
        m_left = std::max(0.0f, m_left - dt);
        // Com a placa sumida a fala ficou para tras: ela nao volta, atrasada, quando a placa voltar.
        if (m_left <= 0.0f) m_mixer.stop(kNarrator, kCut);
    }
    m_lead -= dt;
    if (!m_now.line.valid() || m_lead > 0.0f || loading(m_now.line)) return false;
    std::unique_ptr<Clip> line = m_now.line.get();
    if (!line) return false;
    m_left = line->seconds() + kBreath;
    m_mixer.narrate(std::move(line));
    return true;
}

}  // namespace audio
