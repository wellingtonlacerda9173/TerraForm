#pragma once

#include "audio/clip.h"

#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

// O mixer: soma vozes, musica e reverberacao num sinal estereo. O jogo da' ordens por uma thread e a placa de som
// puxa render() de outra; sem placa, os testes e a mistura de conferencia chamam render() direto e ouvem o mesmo.
namespace audio {

enum class Bus : uint8_t { Music, Effects, Ambience, Interface, Count };

constexpr int kOneShots = 24, kLoops = 24;      // vozes de um toque so' e lacos; os lacos vem depois nas casas
constexpr int kVoices = kOneShots + kLoops;
constexpr int kDecks = 2;                       // a faixa que entra e a que sai
constexpr int kBlock = 64;                      // quadros de audio por vez: os ajustes andam de bloco em bloco

// Como uma voz soa agora. Mudar nao estala: o mixer desliza ate' o valor novo.
struct Shape {
    float left = 1.0f, right = 1.0f;
    float pitch = 1.0f;
    float cutoff = 20000.0f;                    // Hz: acima disto o som some (parede, capacete, distancia)
    float room = 0.0f;                          // quanto vai para a reverberacao
};

class Mixer {
public:
    Mixer();

    // ---- Ordens. Valem a partir de send(). O clipe tem de viver mais que a voz. ----
    void play(int voice, const Clip* clip, Bus bus, const Shape& shape, bool loop, float fade_in, int from_frame = 0);
    void shape(int voice, const Shape& shape);
    void stop(int voice, float fade_out);
    void music(int deck, std::unique_ptr<Stream> stream, float fade_in);
    void stop_music(int deck, float fade_out);
    void bus(Bus bus, float gain, float cutoff = 20000.0f);
    void room(float seconds, float damping);    // tempo da reverberacao e quanto do agudo ela come, 0..1
    void send();

    // ---- Som ----
    void render(float* stereo, int frames);

    // Solta clipes e faixas. So' com a placa parada.
    void clear();

private:
    struct Order {
        enum class Kind : uint8_t { Play, Shape, Stop, Music, StopMusic, Bus, Room } kind;
        uint8_t index = 0;
        Bus bus = Bus::Effects;
        bool loop = false;
        const Clip* clip = nullptr;
        Stream* stream = nullptr;
        Shape shape;
        float a = 0.0f, b = 0.0f;
        int from = 0;
    };
    struct Voice {
        const Clip* clip = nullptr;
        Bus bus = Bus::Effects;
        bool loop = false, fresh = false;
        double at = 0.0;
        Shape now, wanted;
        float fade = 0.0f, fade_step = 0.0f;    // por quadro de audio
        float low[4] = {};                      // filtro, dois estagios por lado
        float last[2] = {}, tail[2] = {};       // o que saiu por ultimo; o resto de quem foi cortado, sumindo
    };
    struct Deck {
        Stream* stream = nullptr;
        float fade = 0.0f, fade_step = 0.0f;
    };
    struct Channel { float gain = 1.0f, wanted = 1.0f, cutoff = 20000.0f, wanted_cutoff = 20000.0f, low[4] = {}; };
    struct Retired { std::unique_ptr<Stream> stream; uint32_t batch; };

    void obey(const Order& order);
    void mix_voice(Voice& voice, float (*mix)[kBlock*2], float* room);
    void play_block(Voice& voice, const Shape& from, float* out, float* room);
    void mix_deck(Deck& deck, float* out);
    void mix_channel(Channel& channel, const float* in, float* out);
    void mix_block(float* stereo);
    void reverberate(const float* in, float* out);
    void next_block();

    // Lado do jogo
    std::vector<Order> m_pending;
    std::array<std::unique_ptr<Stream>, kDecks> m_owned;
    std::vector<Retired> m_retired;
    uint32_t m_sent = 0;

    std::mutex m_lock;                          // so' para trocar a lista de ordens
    std::vector<Order> m_inbox;
    uint32_t m_inbox_batch = 0;
    std::atomic<uint32_t> m_obeyed{0};

    // Lado do som
    std::vector<Order> m_orders;
    std::array<Voice, kVoices> m_voice;
    std::array<Deck, kDecks> m_deck;
    std::array<Channel, (size_t)Bus::Count> m_channel;
    std::array<std::vector<float>, 4> m_line;   // linhas de atraso da reverberacao
    std::array<int, 4> m_line_at{};
    std::array<float, 4> m_line_low{};
    float m_room_gain = 0.0f, m_room_damping = 0.4f;
    float m_late[kBlock*2] = {};                // o limitador enxerga um bloco adiante
    float m_ready[kBlock*2] = {};
    int m_ready_at = kBlock;
    float m_limit = 1.0f;
};

}  // namespace audio
