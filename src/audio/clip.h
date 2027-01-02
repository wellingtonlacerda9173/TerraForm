#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

struct stb_vorbis;

namespace audio {

constexpr int kRate = 44100;                // da saida e de todo arquivo de assets/sounds, menos as falas
constexpr int kLineRate = 24000;            // de assets/sounds/voz
constexpr int kMaxClipSeconds = 60, kMaxTrackSeconds = 900;     // mais que isto e' arquivo estragado: nem abre

// Som curto, inteiro na memoria.
struct Clip {
    std::vector<int16_t> samples;           // intercaladas
    int channels = 1;
    int frames = 0;
    int rate = kRate;

    float seconds() const { return (float)frames/(float)rate; }
};

std::vector<uint8_t> read_file(const std::string& path);        // vazio = nao abriu
bool decode(const std::vector<uint8_t>& ogg, Clip& out, int rate = kRate);      // falso: nao e' OGG de `rate` com 1 ou 2 canais, ou esta' estragado

// Faixa longa: o arquivo comprimido fica na memoria e e' decodificado aos poucos por quem toca.
class Stream {
public:
    static std::unique_ptr<Stream> open(const std::string& path);   // nullptr = nao abriu
    ~Stream();
    Stream(const Stream&) = delete;
    Stream& operator=(const Stream&) = delete;

    int read(float* stereo, int frames);    // menos que o pedido = acabou
    float seconds() const { return m_seconds; }

    static int alive();                     // abertas agora, no programa inteiro

private:
    Stream() = default;
    std::vector<uint8_t> m_bytes;
    stb_vorbis* m_decoder = nullptr;
    float m_seconds = 0.0f;
};

}  // namespace audio
