#pragma once

#include "audio/clip.h"

#include <array>
#include <memory>
#include <mutex>
#include <vector>

// O mixer: soma vozes, musica e reverberacao num sinal estereo. O jogo da' ordens por uma thread e a placa de som
// puxa render() de outra; sem placa, os testes e a mistura de conferencia chamam render() direto e ouvem o mesmo.
namespace audio {

enum class Bus : uint8_t { Music, Effects, Ambience, Interface, Narration, Count };

constexpr int kOneShots = 24, kLoops = 24;      // vozes de um toque so' e lacos; os lacos vem depois nas casas
constexpr int kNarrator = kOneShots + kLoops;   // a casa da fala do radio, uma por vez
constexpr int kVoices = kNarrator + 1;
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
    static constexpr float kAlone = 0.5f;       // segundos de som sem send(): o jogo parou (janela minimizada)
    static constexpr float kStale = 0.25f;      // toque que esperou mais que isto pela placa perdeu a hora

    Mixer();

    // ---- Ordens. Valem a partir de send(). O clipe tem de viver mais que a voz. ----
    void play(int voice, const Clip* clip, Bus bus, const Shape& shape, bool loop, float fade_in, int from_frame = 0);
    void shape(int voice, const Shape& shape);
    void stop(int voice, float fade_out);
    void hold(int voice, bool on);              // a voz some, espera e continua de onde parou
    void narrate(std::unique_ptr<Clip> line);   // na casa kNarrator, no lugar da fala que estiver la'
    void music(int deck, std::unique_ptr<Stream> stream, float fade_in);
    void stop_music(int deck, float fade_out);
    void bus(Bus bus, float gain);
    void room(float seconds, float damping);    // tempo da reverberacao e quanto do agudo ela come, 0..1; zero a deixa morrer

    // Uma vez por quadro do jogo, mesmo sem ordem nenhuma: e' por aqui que o som sabe que o jogo anda.
    void send(float dt);

    // ---- Som ----
    void render(float* stereo, int frames);

    // Solta clipes e faixas. So' com a placa parada.
    void clear();

private:
    struct VoiceMail {
        bool play = false, shaped = false, stop = false, loop = false;
        bool held = false, hold = false;        // `held`: ha' ordem de parar (`hold`) ou de continuar
        Bus bus = Bus::Effects;
        const Clip* clip = nullptr;
        Shape first, wanted;
        float fade_in = 0.0f, fade_out = 0.0f;
        int from = 0;
        float at = 0.0f;                        // Mail::waited quando o toque foi pedido
    };
    struct DeckMail {
        bool play = false, stop = false;
        Stream* stream = nullptr;
        float fade_in = 0.0f, fade_out = 0.0f;
    };
    struct BusMail { bool set = false; float gain = 1.0f; };
    struct RoomMail { bool set = false; float seconds = 0.0f, damping = 0.0f; };

    // O que o jogo quer e o som ainda nao viu: so' a ultima vontade de cada voz, faixa e grupo. O tamanho e' fixo: com a
    // placa sumida, as ordens de uma hora cabem no mesmo lugar que as de um quadro.
    struct Mail {
        bool any = false;
        float waited = 0.0f;                    // segundos de jogo desde o primeiro send() ainda nao lido
        std::array<VoiceMail, kVoices> voice;
        std::array<DeckMail, kDecks> deck;
        std::array<BusMail, (size_t)Bus::Count> bus;
        RoomMail room;

        void add(const Mail& newer);
    };

    struct Voice {
        const Clip* clip = nullptr;
        Bus bus = Bus::Effects;
        bool loop = false, fresh = false, hold = false;
        double at = 0.0;
        Shape now, wanted;
        float fade = 0.0f, fade_step = 0.0f;    // por quadro de audio
        float low[4] = {};                      // filtro, dois estagios por lado
        float last[2] = {}, tail[2] = {};       // o que saiu por ultimo; o resto de quem foi cortado, sumindo
    };
    struct Deck {
        Stream* stream = nullptr;
        float fade = 0.0f, fade_step = 0.0f;
        float last[2] = {}, tail[2] = {};
    };
    struct Channel { float gain = 1.0f, wanted = 1.0f; };

    bool in_use(const Stream* stream) const;
    bool in_use(const Clip* line) const;
    void collect();
    void obey(const Mail& mail);
    void obey(Voice& voice, const VoiceMail& mail);
    void obey(Deck& deck, const DeckMail& mail);
    void obey(const RoomMail& mail);

    void mix_voice(Voice& voice, float (*mix)[kBlock*2], float* room);
    void play_block(Voice& voice, const Shape& from, float* out, float* room);
    void mix_deck(Deck& deck, float* out);
    void mix_channel(Channel& channel, const float* in, float* out);
    void mix_room(float* in, float* out);
    void reverberate(const float* in, float* out);
    void mix_block(float* stereo);
    void mix_awake(float* stereo);
    void next_block();

    // Lado do jogo
    Mail m_pending;
    std::vector<std::unique_ptr<Stream>> m_streams;     // toda faixa aberta; so' o jogo fecha
    std::vector<std::unique_ptr<Clip>> m_lines;         // idem, as falas

    std::mutex m_lock;                          // m_mail, m_playing e m_narrating
    Mail m_mail;
    std::array<const Stream*, kDecks> m_playing{};      // as que o som tem na mao
    const Clip* m_narrating = nullptr;

    // Lado do som
    Mail m_read;
    std::array<Voice, kVoices> m_voice;
    std::array<Deck, kDecks> m_deck;
    std::array<Channel, (size_t)Bus::Count> m_channel;
    std::array<std::vector<float>, 4> m_line;   // linhas de atraso da reverberacao
    std::array<int, 4> m_line_at{};
    std::array<float, 4> m_line_low{};
    bool m_room_open = false;
    float m_room_in = 0.0f;                     // porta da reverberacao: 1 deixa o som entrar nela
    float m_room_gain = 0.0f, m_room_damping = 0.4f;
    int m_room_left = 0;                        // quadros ate' o ultimo eco morrer, depois de fechada
    int m_alone = 0;                            // quadros de som desde o ultimo send()
    float m_awake = 1.0f;                       // volume geral: desce a zero com o jogo parado
    float m_late[kBlock*2] = {};                // o limitador enxerga um bloco adiante
    float m_ready[kBlock*2] = {};
    int m_ready_at = kBlock;
    float m_limit = 1.0f;
};

}  // namespace audio
