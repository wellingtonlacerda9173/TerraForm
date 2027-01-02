#include "audio/mixer.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <xmmintrin.h>

namespace audio {

namespace {

constexpr float kPi2 = 6.28318530718f;
constexpr float kCeiling = 0.89f;               // -1 dB: a placa do jogador ainda converte a taxa
constexpr float kDeclick = 0.985f;              // por quadro: uns 5 ms para o resto de um corte sumir
constexpr float kSlide = 0.09f;                 // por bloco: chega ao valor novo em uns 30 ms
constexpr float kDoze = 0.3f;                   // segundos para o som inteiro sumir, ou voltar, quando o jogo para
constexpr float kHoldFade = 0.05f;              // idem, para a voz que espera
constexpr int kLineFrames[4] = {1433, 1601, 1867, 2053};    // primos entre si: sem nota propria

// Passa-baixas de um polo: quanto a saida anda por amostra.
float pole(float cutoff) { return cutoff >= 18000.0f ? 1.0f : 1.0f - std::exp(-kPi2*std::max(cutoff, 20.0f)/(float)kRate); }

float fade_step(float seconds) { return 1.0f/(std::max(seconds, 0.004f)*(float)kRate); }

// Curva de quatro pontos: o motor muda de tom o tempo todo, e a reta entre duas amostras chiaria.
float curve(float a, float b, float c, float d, float t) {
    const float k0 = b, k1 = 0.5f*(c - a), k2 = a - 2.5f*b + 2.0f*c - 0.5f*d, k3 = 0.5f*(d - a) + 1.5f*(b - c);
    return ((k3*t + k2)*t + k1)*t + k0;
}

// Le a gravacao no tom pedido, um bloco por vez.
class Reader {
public:
    Reader(const Clip& clip, bool loop, double place, double step)
        : m_data(clip.samples.data()), m_channels(clip.channels), m_frames(clip.frames), m_loop(loop), m_place(place), m_step(step),
          m_inside(place >= 1.0 && place + step*kBlock + 3.0 < (double)clip.frames), m_straight(step == 1.0 && place == std::floor(place)) {}

    void read(float& left, float& right) const {
        const int at = (int)m_place;
        if (m_straight) {
            left = (float)m_data[at*m_channels]*kUnit;
            right = (float)m_data[at*m_channels + m_channels - 1]*kUnit;
            return;
        }
        const float t = (float)(m_place - at);
        int16_t edge[8];
        const int16_t* four = m_data + (at - 1)*m_channels;
        if (!m_inside) {
            for (int k = 0; k < 4; ++k)
                for (int s = 0; s < m_channels; ++s) edge[k*m_channels + s] = m_data[wrapped(at - 1 + k)*m_channels + s];
            four = edge;
        }
        left = curve(four[0], four[m_channels], four[2*m_channels], four[3*m_channels], t)*kUnit;
        right = m_channels == 1 ? left : curve(four[1], four[3], four[5], four[7], t)*kUnit;
    }

    // Falso: a gravacao acabou.
    bool advance() {
        m_place += m_step;
        if (m_place < m_frames) return true;
        if (m_loop) m_place = std::fmod(m_place, (double)m_frames);
        return m_loop;
    }
    double place() const { return m_place; }

private:
    static constexpr float kUnit = 1.0f/32768.0f;

    int wrapped(int i) const {
        if (!m_loop) return std::clamp(i, 0, m_frames - 1);
        if (i < 0) return i + m_frames;
        return i < m_frames ? i : i - m_frames;
    }

    const int16_t* m_data;
    int m_channels, m_frames;
    bool m_loop;
    double m_place, m_step;
    bool m_inside;              // longe das pontas: os quatro vizinhos sao lidos direto
    bool m_straight;            // no tom original (todo laco de ambiente) a amostra e' a propria gravacao, sem curva
};

// O resto de quem foi cortado, sumindo em vez de estalar.
void mix_tail(float (&tail)[2], float* out) {
    for (int i = 0; i < kBlock && (std::fabs(tail[0]) + std::fabs(tail[1])) > 1e-5f; ++i) {
        for (int s = 0; s < 2; ++s) {
            out[2*i + s] += tail[s];
            tail[s] *= kDeclick;
        }
    }
}

void leave_tail(float (&last)[2], float (&tail)[2]) {
    for (int s = 0; s < 2; ++s) {
        tail[s] += last[s];
        last[s] = 0.0f;
    }
}

// O bloco inteiro multiplicado por um volume que vai de `from` a `to` ao longo dele.
void ramp(float* samples, int channels, float from, float to) {
    for (int i = 0; i < kBlock; ++i) {
        const float gain = from + (to - from)*(float)(i + 1)*(1.0f/(float)kBlock);
        for (int s = 0; s < channels; ++s) samples[i*channels + s] *= gain;
    }
}

void slide(Shape& now, const Shape& wanted) {
    now.left += (wanted.left - now.left)*kSlide;
    now.right += (wanted.right - now.right)*kSlide;
    now.pitch += (wanted.pitch - now.pitch)*kSlide;
    now.cutoff *= std::pow(wanted.cutoff/now.cutoff, kSlide);
    now.room += (wanted.room - now.room)*kSlide;
}

// Quanto a leitura da gravacao anda a cada quadro de audio da saida.
double step_of(const Shape& shape, const Clip& clip) { return std::clamp((double)shape.pitch, 0.05, 8.0)*clip.rate/kRate; }

// Tira de `all` o que o som ja' nao usa.
template <class T, class InUse>
std::vector<std::unique_ptr<T>> let_go(std::vector<std::unique_ptr<T>>& all, InUse in_use) {
    const auto loose = std::partition(all.begin(), all.end(), [&](const std::unique_ptr<T>& one) { return in_use(one.get()); });
    std::vector<std::unique_ptr<T>> gone(std::make_move_iterator(loose), std::make_move_iterator(all.end()));
    all.erase(loose, all.end());
    return gone;
}

}  // namespace

Mixer::Mixer() {
    for (size_t i = 0; i < m_line.size(); ++i) m_line[i].assign((size_t)kLineFrames[i], 0.0f);
}

// ============= Ordens =============
void Mixer::play(int voice, const Clip* clip, Bus bus, const Shape& shape, bool loop, float fade_in, int from_frame) {
    VoiceMail& v = m_pending.voice[(size_t)voice] = {};
    v.play = true;
    v.clip = clip;
    v.bus = bus;
    v.first = shape;
    v.loop = loop;
    v.fade_in = fade_in;
    v.from = from_frame;
}

void Mixer::shape(int voice, const Shape& shape) {
    VoiceMail& v = m_pending.voice[(size_t)voice];
    v.shaped = true;
    v.wanted = shape;
}

void Mixer::stop(int voice, float fade_out) {
    VoiceMail& v = m_pending.voice[(size_t)voice];
    v.stop = true;
    v.fade_out = fade_out;
}

void Mixer::hold(int voice, bool on) {
    VoiceMail& v = m_pending.voice[(size_t)voice];
    v.held = true;
    v.hold = on;
}

void Mixer::narrate(std::unique_ptr<Clip> line) {
    play(kNarrator, line.get(), Bus::Narration, Shape{}, false, 0.0f);
    m_lines.push_back(std::move(line));
}

void Mixer::music(int deck, std::unique_ptr<Stream> stream, float fade_in) {
    DeckMail& d = m_pending.deck[(size_t)deck] = {};
    d.play = true;
    d.stream = stream.get();
    d.fade_in = fade_in;
    m_streams.push_back(std::move(stream));
}

void Mixer::stop_music(int deck, float fade_out) {
    DeckMail& d = m_pending.deck[(size_t)deck];
    d.stop = true;
    d.fade_out = fade_out;
}

void Mixer::bus(Bus bus, float gain) { m_pending.bus[(size_t)bus] = {true, gain}; }

void Mixer::room(float seconds, float damping) { m_pending.room = {true, seconds, damping}; }

// Um toque novo apaga o que se queria da voz antes dele; sem toque novo, vale o ultimo ajuste e a ultima parada.
void Mixer::Mail::add(const Mail& newer) {
    for (size_t i = 0; i < voice.size(); ++i) {
        VoiceMail& mine = voice[i];
        const VoiceMail& now = newer.voice[i];
        if (now.play) {
            mine = now;
            mine.at = waited;
            continue;
        }
        if (now.shaped) {
            mine.shaped = true;
            mine.wanted = now.wanted;
        }
        if (now.stop) {
            mine.stop = true;
            mine.fade_out = now.fade_out;
        }
        if (now.held) {
            mine.held = true;
            mine.hold = now.hold;
        }
    }
    for (size_t i = 0; i < deck.size(); ++i) {
        const DeckMail& now = newer.deck[i];
        if (now.play) deck[i] = now;
        else if (now.stop) {
            deck[i].stop = true;
            deck[i].fade_out = now.fade_out;
        }
    }
    for (size_t i = 0; i < bus.size(); ++i)
        if (newer.bus[i].set) bus[i] = newer.bus[i];
    if (newer.room.set) room = newer.room;
}

bool Mixer::in_use(const Stream* stream) const {
    for (size_t i = 0; i < m_playing.size(); ++i)
        if (m_playing[i] == stream || m_mail.deck[i].stream == stream) return true;
    return false;
}

bool Mixer::in_use(const Clip* line) const { return m_narrating == line || m_mail.voice[kNarrator].clip == line; }

void Mixer::send(float dt) {
    std::vector<std::unique_ptr<Stream>> old_tracks;        // soltas so' depois da trava: o som nao espera por isso
    std::vector<std::unique_ptr<Clip>> old_lines;
    {
        const std::lock_guard<std::mutex> hold(m_lock);
        m_mail.waited = m_mail.any ? m_mail.waited + dt : 0.0f;
        m_mail.any = true;
        m_mail.add(m_pending);
        old_tracks = let_go(m_streams, [this](const Stream* stream) { return in_use(stream); });
        old_lines = let_go(m_lines, [this](const Clip* line) { return in_use(line); });
    }
    m_pending = Mail{};
}

void Mixer::clear() {
    m_pending = m_mail = Mail{};
    for (Voice& v : m_voice) v = Voice{};
    for (Deck& d : m_deck) d = Deck{};
    m_playing = {};
    m_narrating = nullptr;
    m_streams.clear();
    m_lines.clear();
}

// ============= Som =============
void Mixer::collect() {
    {
        const std::lock_guard<std::mutex> hold(m_lock);
        for (size_t i = 0; i < m_deck.size(); ++i) {
            if (m_mail.deck[i].play) m_playing[i] = m_mail.deck[i].stream;
            else if (!m_deck[i].stream) m_playing[i] = nullptr;
        }
        if (m_mail.voice[kNarrator].play) m_narrating = m_mail.voice[kNarrator].clip;
        else if (!m_voice[kNarrator].clip) m_narrating = nullptr;
        if (!m_mail.any) return;
        m_read = m_mail;
        m_mail = Mail{};
    }
    m_alone = 0;
    obey(m_read);
}

void Mixer::obey(const Mail& mail) {
    for (int i = 0; i < kVoices; ++i) {
        const VoiceMail& order = mail.voice[(size_t)i];
        // A placa sumiu por um tempo: o passo e o tiro de antes nao soam agora, todos juntos. Laco e' estado, e volta; da
        // fala quem cuida e' o narrador, que a para quando o tempo dela acaba.
        const bool in_time = mail.waited <= kStale || (order.play && mail.waited - order.at <= kStale);
        if (i >= kOneShots || in_time) obey(m_voice[(size_t)i], order);
        else m_voice[(size_t)i].fade_step = -fade_step(0.05f);
    }
    for (size_t i = 0; i < m_deck.size(); ++i) obey(m_deck[i], mail.deck[i]);
    for (size_t i = 0; i < m_channel.size(); ++i)
        if (mail.bus[i].set) m_channel[i].wanted = mail.bus[i].gain;
    obey(mail.room);
}

void Mixer::obey(Voice& v, const VoiceMail& order) {
    if (order.play) {
        Voice next;
        next.clip = order.clip;
        next.bus = order.bus;
        next.loop = order.loop;
        next.fresh = true;
        next.now = next.wanted = order.first;
        next.at = order.clip && order.clip->frames > 0 ? (double)(order.from % order.clip->frames) : 0.0;
        next.fade = order.fade_in > 0.0f ? 0.0f : 1.0f;
        next.fade_step = order.fade_in > 0.0f ? fade_step(order.fade_in) : 0.0f;
        for (int s = 0; s < 2; ++s) next.tail[s] = v.tail[s] + v.last[s];   // quem estava aqui some em vez de estalar
        v = next;
    }
    if (order.shaped) v.wanted = order.wanted;
    if (order.held) {
        v.hold = order.hold;
        v.fade_step = v.hold ? -fade_step(kHoldFade) : fade_step(kHoldFade);
    }
    if (order.stop) {
        v.hold = false;
        v.fade_step = -fade_step(order.fade_out);
    }
}

void Mixer::obey(Deck& d, const DeckMail& order) {
    if (order.play) {
        leave_tail(d.last, d.tail);
        d.stream = order.stream;
        d.fade = order.fade_in > 0.0f ? 0.0f : 1.0f;
        d.fade_step = order.fade_in > 0.0f ? fade_step(order.fade_in) : 0.0f;
    }
    if (order.stop) d.fade_step = -fade_step(order.fade_out);
}

void Mixer::obey(const RoomMail& order) {
    if (!order.set) return;
    m_room_open = order.seconds > 0.0f;
    if (!m_room_open) return;
    m_room_gain = std::pow(0.001f, (float)kLineFrames[1]/(order.seconds*(float)kRate));
    m_room_damping = order.damping;
    m_room_left = (int)(2.0f*order.seconds*(float)kRate);
}

void Mixer::mix_voice(Voice& v, float (*mix)[kBlock*2], float* room) {
    float* out = mix[(size_t)v.bus];
    mix_tail(v.tail, out);
    if (!v.clip || v.clip->frames < 4 || (v.hold && v.fade <= 0.0f)) return;

    const Shape from = v.now;
    if (!v.fresh) slide(v.now, v.wanted);
    v.fresh = false;
    if (!v.loop || v.fade_step < 0.0f || from.left + from.right + v.now.left + v.now.right >= 2e-4f) {
        play_block(v, from, out, room);
        return;
    }
    // Mudo: anda sem gastar conta.
    v.at = std::fmod(v.at + step_of(v.now, *v.clip)*kBlock, (double)v.clip->frames);
    v.fade = std::min(1.0f, v.fade + v.fade_step*(float)kBlock);
    std::fill(std::begin(v.low), std::end(v.low), 0.0f);
}

void Mixer::play_block(Voice& v, const Shape& from, float* out, float* room) {
    // Copias locais: escrever na mistura nao pode obrigar a reler o estado da voz a cada amostra.
    Reader reader(*v.clip, v.loop, v.at, step_of(v.now, *v.clip));
    const float a = pole(v.now.cutoff), inv = 1.0f/(float)kBlock, send = 0.5f*v.now.room;
    const float dl = (v.now.left - from.left)*inv, dr = (v.now.right - from.right)*inv, fade_by = v.fade_step;
    float gl = from.left, gr = from.right, sl = 0.0f, sr = 0.0f, fade = v.fade;
    float low0 = v.low[0], low1 = v.low[1], low2 = v.low[2], low3 = v.low[3];
    for (int i = 0; i < kBlock && v.clip; ++i) {
        float l, r;
        reader.read(l, r);
        low0 += (l - low0)*a;
        low1 += (r - low1)*a;
        low2 += (low0 - low2)*a;
        low3 += (low1 - low3)*a;
        gl += dl;
        gr += dr;
        if (fade_by != 0.0f) fade = std::clamp(fade + fade_by, 0.0f, 1.0f);
        sl = low2*gl*fade;
        sr = low3*gr*fade;
        out[2*i] += sl;
        out[2*i + 1] += sr;
        room[i] += (sl + sr)*send;
        if (!reader.advance() || (fade <= 0.0f && fade_by < 0.0f && !v.hold)) v.clip = nullptr;
    }
    v.at = reader.place();
    v.fade = fade;
    if (fade >= 1.0f && fade_by > 0.0f) v.fade_step = 0.0f;
    v.low[0] = low0;
    v.low[1] = low1;
    v.low[2] = low2;
    v.low[3] = low3;
    v.last[0] = v.clip ? sl : 0.0f;
    v.last[1] = v.clip ? sr : 0.0f;
}

// Quatro linhas de atraso que se realimentam trocadas: um salao de metal, barato.
void Mixer::reverberate(const float* in, float* out) {
    for (int i = 0; i < kBlock; ++i) {
        float tap[4], sum = 0.0f;
        for (size_t k = 0; k < 4; ++k) {
            tap[k] = m_line[k][(size_t)m_line_at[k]];
            m_line_low[k] += (tap[k] - m_line_low[k])*(1.0f - m_room_damping);
            sum += m_line_low[k];
        }
        for (size_t k = 0; k < 4; ++k) {
            m_line[k][(size_t)m_line_at[k]] = in[i] + m_room_gain*(m_line_low[k] - 0.5f*sum);
            if (++m_line_at[k] == kLineFrames[k]) m_line_at[k] = 0;
        }
        out[2*i] += 0.6f*(tap[0] + tap[2]);
        out[2*i + 1] += 0.6f*(tap[1] + tap[3]);
    }
}

// Porta fechada: nada mais entra, e o que ja' ecoava morre no proprio tempo. Depois as linhas ficam limpas, senao o resto
// de hoje soaria na proxima visita.
void Mixer::mix_room(float* in, float* out) {
    if (m_room_left <= 0) return;
    const float before = m_room_in;
    m_room_in += ((m_room_open ? 1.0f : 0.0f) - before)*kSlide;
    ramp(in, 1, before, m_room_in);
    reverberate(in, out);
    if (m_room_open) return;
    m_room_left -= kBlock;
    if (m_room_left > 0) return;
    for (std::vector<float>& line : m_line) std::fill(line.begin(), line.end(), 0.0f);
    m_line_low = {};
    m_room_in = 0.0f;
}

void Mixer::mix_deck(Deck& d, float* out) {
    mix_tail(d.tail, out);
    if (!d.stream) return;
    float piece[kBlock*2] = {};
    const int got = d.stream->read(piece, kBlock);
    for (int i = 0; i < got; ++i) {
        d.fade = std::clamp(d.fade + d.fade_step, 0.0f, 1.0f);
        for (int s = 0; s < 2; ++s) out[2*i + s] += d.last[s] = piece[2*i + s]*d.fade;
    }
    if (got == kBlock && (d.fade > 0.0f || d.fade_step >= 0.0f)) return;
    d.stream = nullptr;
    leave_tail(d.last, d.tail);
}

void Mixer::mix_channel(Channel& c, const float* in, float* out) {
    const float before = c.gain;
    c.gain += (c.wanted - c.gain)*0.03f;
    const float slope = (c.gain - before)/(float)kBlock;
    float gain = before;
    for (int i = 0; i < kBlock; ++i) {
        gain += slope;
        out[2*i] += in[2*i]*gain;
        out[2*i + 1] += in[2*i + 1]*gain;
    }
}

void Mixer::mix_block(float* stereo) {
    float mix[(size_t)Bus::Count][kBlock*2] = {};
    float room[kBlock] = {};
    for (Voice& v : m_voice) mix_voice(v, mix, room);
    mix_room(room, mix[(size_t)Bus::Effects]);
    for (Deck& d : m_deck) mix_deck(d, mix[(size_t)Bus::Music]);
    std::fill_n(stereo, kBlock*2, 0.0f);
    for (size_t b = 0; b < m_channel.size(); ++b) mix_channel(m_channel[b], mix[b], stereo);
}

// Minimizado, o laco do jogo para dentro da raylib e a placa continua pedindo som. Tudo desce junto e fica onde esta':
// nem voz nem faixa andam ate' o jogo voltar, e a musica segue do ponto em que o diretor pensa que ela esta'.
void Mixer::mix_awake(float* stereo) {
    constexpr float kStep = (float)kBlock/(kDoze*(float)kRate);
    const bool alone = m_alone > (int)(kAlone*(float)kRate);
    const float before = m_awake;
    m_awake = std::clamp(before + (alone ? -kStep : kStep), 0.0f, 1.0f);
    if (before <= 0.0f && m_awake <= 0.0f) {
        std::fill_n(stereo, kBlock*2, 0.0f);
        return;
    }
    mix_block(stereo);
    if (before < 1.0f || m_awake < 1.0f) ramp(stereo, 2, before, m_awake);
}

// O bloco anterior sai agora, ja' descendo para caber no pico deste: o limitador nunca corta a onda.
void Mixer::next_block() {
    float fresh[kBlock*2];
    mix_awake(fresh);
    float peak = 0.0f;
    for (const float s : fresh) peak = std::max(peak, std::fabs(s));
    const float fits = peak > kCeiling ? kCeiling/peak : 1.0f;
    const float next = std::min(fits, m_limit + (1.0f - m_limit)*0.008f), slope = (next - m_limit)/(float)kBlock;
    for (int i = 0; i < kBlock; ++i) {
        const float gain = m_limit + slope*(float)(i + 1);
        for (int s = 0; s < 2; ++s) m_ready[2*i + s] = std::clamp(m_late[2*i + s]*gain, -1.0f, 1.0f);
    }
    m_limit = next;
    std::copy(std::begin(fresh), std::end(fresh), std::begin(m_late));
    m_ready_at = 0;
}

void Mixer::render(float* stereo, int frames) {
    collect();
    m_alone = std::min(m_alone + frames, kRate);

    // Caudas que somem viram numeros minusculos, dezenas de vezes mais caros de somar: aqui dentro eles valem zero.
    const unsigned int float_mode = _mm_getcsr();
    _mm_setcsr(float_mode | 0x8040);

    for (int done = 0; done < frames;) {
        if (m_ready_at == kBlock) next_block();
        const int n = std::min(kBlock - m_ready_at, frames - done);
        std::copy_n(m_ready + 2*m_ready_at, 2*n, stereo + 2*done);
        m_ready_at += n;
        done += n;
    }
    _mm_setcsr(float_mode);
}

}  // namespace audio
