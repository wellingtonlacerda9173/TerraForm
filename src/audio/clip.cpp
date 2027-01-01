#include "audio/clip.h"

#include <atomic>
#include <fstream>
#include <iterator>

// So' as declaracoes: o codigo ja' vem compilado dentro da raylib.
#define STB_VORBIS_HEADER_ONLY
#include "external/stb_vorbis.c"

namespace audio {

namespace {
std::atomic<int> s_streams{0};
}

std::vector<uint8_t> read_file(const std::string& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) return {};
    std::vector<uint8_t> bytes((size_t)file.tellg());
    file.seekg(0);
    file.read((char*)bytes.data(), (std::streamsize)bytes.size());
    return file ? bytes : std::vector<uint8_t>{};
}

bool decode(const std::vector<uint8_t>& ogg, Clip& out) {
    stb_vorbis* decoder = ogg.empty() ? nullptr : stb_vorbis_open_memory(ogg.data(), (int)ogg.size(), nullptr, nullptr);
    if (!decoder) return false;
    const stb_vorbis_info info = stb_vorbis_get_info(decoder);
    const bool fits = info.sample_rate == (unsigned)kRate && (info.channels == 1 || info.channels == 2);
    if (fits) {
        out.channels = info.channels;
        out.samples.resize((size_t)stb_vorbis_stream_length_in_samples(decoder)*(size_t)info.channels);
        out.frames = stb_vorbis_get_samples_short_interleaved(decoder, info.channels, out.samples.data(), (int)out.samples.size());
        out.samples.resize((size_t)out.frames*(size_t)info.channels);
    }
    stb_vorbis_close(decoder);
    return fits && out.frames > 0;
}

std::unique_ptr<Stream> Stream::open(const std::string& path) {
    std::unique_ptr<Stream> stream(new Stream);
    ++s_streams;
    stream->m_bytes = read_file(path);
    if (stream->m_bytes.empty()) return nullptr;
    stream->m_decoder = stb_vorbis_open_memory(stream->m_bytes.data(), (int)stream->m_bytes.size(), nullptr, nullptr);
    if (!stream->m_decoder || stb_vorbis_get_info(stream->m_decoder).sample_rate != (unsigned)kRate) return nullptr;
    stream->m_seconds = stb_vorbis_stream_length_in_seconds(stream->m_decoder);
    return stream;
}

Stream::~Stream() {
    if (m_decoder) stb_vorbis_close(m_decoder);
    --s_streams;
}

int Stream::read(float* stereo, int frames) {
    return stb_vorbis_get_samples_float_interleaved(m_decoder, 2, stereo, frames*2);
}

void Stream::rewind() { stb_vorbis_seek_start(m_decoder); }

int Stream::alive() { return s_streams; }

}  // namespace audio
