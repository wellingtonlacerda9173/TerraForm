#include "audio/clip.h"

#include <atomic>
#include <fstream>
#include <iterator>

// So' as declaracoes: o codigo ja' vem compilado dentro da raylib.
#define STB_VORBIS_HEADER_ONLY
#include "external/stb_vorbis.c"

namespace audio {

namespace {

constexpr std::streamoff kMaxFileBytes = 32 << 20;      // a maior faixa tem 2 MB

std::atomic<int> s_streams{0};

struct Close { void operator()(stb_vorbis* decoder) const { stb_vorbis_close(decoder); } };

// Quadros que o arquivo diz ter; 0 = passa de `seconds`, ou nao diz. O numero vem da ultima pagina do OGG: num arquivo
// estragado ele chega a 4 bilhoes, que seriam 17 GB de amostras.
size_t stated_frames(stb_vorbis* decoder, int seconds, int rate) {
    const size_t frames = stb_vorbis_stream_length_in_samples(decoder);
    return frames <= (size_t)seconds*(size_t)rate ? frames : 0;
}

}  // namespace

std::vector<uint8_t> read_file(const std::string& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const std::streamoff size = file ? (std::streamoff)file.tellg() : 0;
    if (size <= 0 || size > kMaxFileBytes) return {};
    std::vector<uint8_t> bytes((size_t)size);
    file.seekg(0);
    file.read((char*)bytes.data(), (std::streamsize)bytes.size());
    return file ? bytes : std::vector<uint8_t>{};
}

bool decode(const std::vector<uint8_t>& ogg, Clip& out, int rate) {
    if (ogg.empty()) return false;
    const std::unique_ptr<stb_vorbis, Close> decoder(stb_vorbis_open_memory(ogg.data(), (int)ogg.size(), nullptr, nullptr));
    if (!decoder) return false;
    const stb_vorbis_info info = stb_vorbis_get_info(decoder.get());
    const size_t frames = stated_frames(decoder.get(), kMaxClipSeconds, rate);
    if (info.sample_rate != (unsigned)rate || info.channels < 1 || info.channels > 2 || frames == 0) return false;
    out.rate = rate;
    out.channels = info.channels;
    out.samples.resize(frames*(size_t)info.channels);
    out.frames = stb_vorbis_get_samples_short_interleaved(decoder.get(), info.channels, out.samples.data(), (int)out.samples.size());
    out.samples.resize((size_t)out.frames*(size_t)info.channels);
    return out.frames > 0;
}

std::unique_ptr<Stream> Stream::open(const std::string& path) {
    std::unique_ptr<Stream> stream(new Stream);
    ++s_streams;
    stream->m_bytes = read_file(path);
    if (stream->m_bytes.empty()) return nullptr;
    stream->m_decoder = stb_vorbis_open_memory(stream->m_bytes.data(), (int)stream->m_bytes.size(), nullptr, nullptr);
    if (!stream->m_decoder || stb_vorbis_get_info(stream->m_decoder).sample_rate != (unsigned)kRate) return nullptr;
    stream->m_seconds = (float)stated_frames(stream->m_decoder, kMaxTrackSeconds, kRate)/(float)kRate;
    if (stream->m_seconds <= 0.0f) return nullptr;      // tamanho absurdo deixaria o diretor calado por um dia
    return stream;
}

Stream::~Stream() {
    if (m_decoder) stb_vorbis_close(m_decoder);
    --s_streams;
}

int Stream::read(float* stereo, int frames) {
    return stb_vorbis_get_samples_float_interleaved(m_decoder, 2, stereo, frames*2);
}

int Stream::alive() { return s_streams; }

}  // namespace audio
