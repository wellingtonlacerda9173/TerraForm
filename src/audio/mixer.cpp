#include "audio/mixer.h"

#include <algorithm>
#include <cmath>
#include <xmmintrin.h>

namespace audio {

namespace {

constexpr float kPi2 = 6.28318530718f;
constexpr float kCeiling = 0.89f;               // -1 dB: a placa do jogador ainda converte a taxa
constexpr float kDeclick = 0.985f;              // por quadro: uns 5 ms para o resto de um corte sumir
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

void slide(Shape& now, const Shape& wanted) {
    constexpr float kSlide = 0.09f;             // por bloco: chega ao valor novo em uns 30 ms
    now.left += (wanted.left - now.left)*kSlide;
    now.right += (wanted.right - now.right)*kSlide;
    now.pitch += (wanted.pitch - now.pitch)*kSlide;
    now.cutoff *= std::pow(wanted.cutoff/now.cutoff, kSlide);
    now.room += (wanted.room - now.room)*kSlide;
}

double step_of(const Shape& shape) { return std::clamp((double)shape.pitch, 0.05, 8.0); }

}  // namespace

Mixer::Mixer() {
    for (size_t i = 0; i < m_line.size(); ++i) m_line[i].assign((size_t)kLineFrames[i], 0.0f);
    m_pending.reserve(128);
    m_inbox.reserve(256);
    m_orders.reserve(256);
}

// ============= Ordens =============
void Mixer::play(int voice, const Clip* clip, Bus bus, const Shape& shape, bool loop, float fade_in, int from_frame) {
    Order o{Order::Kind::Play};
    o.index = (uint8_t)voice;
    o.clip = clip;
    o.bus = bus;
    o.shape = shape;
    o.loop = loop;
    o.a = fade_in;
    o.from = from_frame;
    m_pending.push_back(o);
}

void Mixer::shape(int voice, const Shape& shape) {
    Order o{Order::Kind::Shape};
    o.index = (uint8_t)voice;
    o.shape = shape;
    m_pending.push_back(o);
}

void Mixer::stop(int voice, float fade_out) {
    Order o{Order::Kind::Stop};
    o.index = (uint8_t)voice;
    o.a = fade_out;
    m_pending.push_back(o);
}

void Mixer::music(int deck, std::unique_ptr<Stream> stream, float fade_in) {
    Order o{Order::Kind::Music};
    o.index = (uint8_t)deck;
    o.stream = stream.get();
    o.a = fade_in;
    m_pending.push_back(o);
    if (m_owned[(size_t)deck]) m_retired.push_back({std::move(m_owned[(size_t)deck]), m_sent + 1});
    m_owned[(size_t)deck] = std::move(stream);
}

void Mixer::stop_music(int deck, float fade_out) {
    Order o{Order::Kind::StopMusic};
    o.index = (uint8_t)deck;
    o.a = fade_out;
    m_pending.push_back(o);
}

void Mixer::bus(Bus bus, float gain, float cutoff) {
    Order o{Order::Kind::Bus};
    o.bus = bus;
    o.a = gain;
    o.b = cutoff;
    m_pending.push_back(o);
}

void Mixer::room(float seconds, float damping) {
    Order o{Order::Kind::Room};
    o.a = seconds;
    o.b = damping;
    m_pending.push_back(o);
}

void Mixer::send() {
    // A faixa antiga so' e' solta depois que o som confirmou ter largado dela.
    const uint32_t obeyed = m_obeyed;
    m_retired.erase(std::remove_if(m_retired.begin(), m_retired.end(), [&](const Retired& r) { return (int32_t)(obeyed - r.batch) >= 0; }), m_retired.end());
    if (m_pending.empty()) return;
    const std::lock_guard<std::mutex> hold(m_lock);
    m_inbox.insert(m_inbox.end(), m_pending.begin(), m_pending.end());
    m_pending.clear();
    m_inbox_batch = ++m_sent;
}

void Mixer::clear() {
    m_pending.clear();
    m_inbox.clear();
    for (Voice& v : m_voice) v = Voice{};
    for (Deck& d : m_deck) d = Deck{};
    for (auto& stream : m_owned) stream.reset();
    m_retired.clear();
}

// ============= Som =============
void Mixer::obey(const Order& o) {
    switch (o.kind) {
        case Order::Kind::Play: {
            Voice& v = m_voice[o.index];
            Voice next;
            next.clip = o.clip;
            next.bus = o.bus;
            next.loop = o.loop;
            next.fresh = true;
            next.now = next.wanted = o.shape;
            next.at = o.clip && o.clip->frames > 0 ? (double)(o.from % o.clip->frames) : 0.0;
            next.fade = o.a > 0.0f ? 0.0f : 1.0f;
            next.fade_step = o.a > 0.0f ? fade_step(o.a) : 0.0f;
            for (int s = 0; s < 2; ++s) next.tail[s] = v.tail[s] + v.last[s];   // quem estava aqui some em vez de estalar
            v = next;
            break;
        }
        case Order::Kind::Shape: m_voice[o.index].wanted = o.shape; break;
        case Order::Kind::Stop: m_voice[o.index].fade_step = -fade_step(o.a); break;
        case Order::Kind::Music: {
            Deck& d = m_deck[o.index];
            d.stream = o.stream;
            d.fade = o.a > 0.0f ? 0.0f : 1.0f;
            d.fade_step = o.a > 0.0f ? fade_step(o.a) : 0.0f;
            break;
        }
        case Order::Kind::StopMusic: m_deck[o.index].fade_step = -fade_step(o.a); break;
        case Order::Kind::Bus: {
            Channel& c = m_channel[(size_t)o.bus];
            c.wanted = o.a;
            c.wanted_cutoff = o.b;
            break;
        }
        case Order::Kind::Room:
            m_room_gain = o.a <= 0.0f ? 0.0f : std::pow(0.001f, (float)kLineFrames[1]/(o.a*(float)kRate));
            m_room_damping = o.b;
            break;
    }
}

void Mixer::mix_voice(Voice& v, float (*mix)[kBlock*2], float* room) {
    float* out = mix[(size_t)v.bus];
    mix_tail(v.tail, out);
    if (!v.clip || v.clip->frames < 4) return;

    const Shape from = v.now;
    if (!v.fresh) slide(v.now, v.wanted);
    v.fresh = false;
    if (!v.loop || v.fade_step < 0.0f || from.left + from.right + v.now.left + v.now.right >= 2e-4f) {
        play_block(v, from, out, room);
        return;
    }
    // Mudo: anda sem gastar conta.
    v.at = std::fmod(v.at + step_of(v.now)*kBlock, (double)v.clip->frames);
    v.fade = std::min(1.0f, v.fade + v.fade_step*(float)kBlock);
    std::fill(std::begin(v.low), std::end(v.low), 0.0f);
}

void Mixer::play_block(Voice& v, const Shape& from, float* out, float* room) {
    // Copias locais: escrever na mistura nao pode obrigar a reler o estado da voz a cada amostra.
    Reader reader(*v.clip, v.loop, v.at, step_of(v.now));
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
        if (!reader.advance() || (fade <= 0.0f && fade_by < 0.0f)) v.clip = nullptr;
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

void Mixer::mix_deck(Deck& d, float* out) {
    if (!d.stream) return;
    float piece[kBlock*2] = {};
    const int got = d.stream->read(piece, kBlock);
    for (int i = 0; i < got; ++i) {
        d.fade = std::clamp(d.fade + d.fade_step, 0.0f, 1.0f);
        out[2*i] += piece[2*i]*d.fade;
        out[2*i + 1] += piece[2*i + 1]*d.fade;
    }
    if (got < kBlock || (d.fade <= 0.0f && d.fade_step < 0.0f)) d.stream = nullptr;
}

void Mixer::mix_channel(Channel& c, const float* in, float* out) {
    const float before = c.gain;
    c.gain += (c.wanted - c.gain)*0.03f;
    c.cutoff *= std::pow(c.wanted_cutoff/c.cutoff, 0.03f);
    const float a = pole(c.cutoff), slope = (c.gain - before)/(float)kBlock;
    float gain = before;
    if (a >= 1.0f) {                            // sem filtro, que e' quase sempre
        for (int i = 0; i < kBlock; ++i) {
            gain += slope;
            out[2*i] += in[2*i]*gain;
            out[2*i + 1] += in[2*i + 1]*gain;
        }
        for (int s = 0; s < 2; ++s) c.low[s] = c.low[2 + s] = in[2*kBlock - 2 + s];
        return;
    }
    for (int i = 0; i < kBlock; ++i) {
        gain += slope;
        for (int s = 0; s < 2; ++s) {
            c.low[s] += (in[2*i + s] - c.low[s])*a;
            c.low[2 + s] += (c.low[s] - c.low[2 + s])*a;
            out[2*i + s] += c.low[2 + s]*gain;
        }
    }
}

void Mixer::mix_block(float* stereo) {
    float mix[(size_t)Bus::Count][kBlock*2] = {};
    float room[kBlock] = {};
    for (Voice& v : m_voice) mix_voice(v, mix, room);
    if (m_room_gain > 0.0f) reverberate(room, mix[(size_t)Bus::Effects]);
    for (Deck& d : m_deck) mix_deck(d, mix[(size_t)Bus::Music]);
    std::fill_n(stereo, kBlock*2, 0.0f);
    for (size_t b = 0; b < m_channel.size(); ++b) mix_channel(m_channel[b], mix[b], stereo);
}

// O bloco anterior sai agora, ja' descendo para caber no pico deste: o limitador nunca corta a onda.
void Mixer::next_block() {
    float fresh[kBlock*2];
    mix_block(fresh);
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
    uint32_t batch = 0;
    {
        const std::lock_guard<std::mutex> hold(m_lock);
        m_orders.swap(m_inbox);
        batch = m_inbox_batch;
    }
    for (const Order& o : m_orders) obey(o);
    m_orders.clear();
    m_obeyed = batch;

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
