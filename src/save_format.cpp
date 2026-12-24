#include "save_format.h"
#include "save_data.h"

#include <cstdio>
#include <filesystem>
#include <fstream>

void SaveWriter::begin_block(const char* tag) {
    put_bytes(tag, 4);
    m_block = bytes.size();
    put(uint32_t{0});
}

void SaveWriter::end_block() {
    const uint32_t size = (uint32_t)(bytes.size() - m_block - sizeof(uint32_t));
    std::memcpy(bytes.data() + m_block, &size, sizeof(size));
}

void SaveWriter::finish() {
    const uint64_t sum = save_checksum(bytes.data(), bytes.size());
    begin_block("SOMA");
    put(sum);
    end_block();
}

bool read_save_header(SaveReader& in, SaveHeader& header) {
    char magic[4] = {};
    in.get(magic);
    // TF2D = versoes antigas
    if (magic[0] != 'T' || magic[1] != 'F' || (magic[2] != '2' && magic[2] != '3') || magic[3] != 'D') return false;
    in.get(header.version);
    in.get(header.w);
    in.get(header.h);
    in.get(header.seed);
    return in.ok() && header.version > 0 && header.w > 0 && header.h > 0 && header.w <= kMaxSaveSide &&
           header.h <= kMaxSaveSide;
}

// FNV-1a de 8 em 8 bytes: byte a byte custaria dezenas de ms num mundo inteiro. Cada passo e' reversivel,
// entao uma palavra trocada sempre muda o resultado.
uint64_t save_checksum(const char* data, size_t size) {
    constexpr uint64_t kPrime = 1099511628211ull;
    uint64_t hash = 1469598103934665603ull;
    size_t i = 0;
    for (; i + 8 <= size; i += 8) {
        uint64_t word;
        std::memcpy(&word, data + i, 8);
        hash = (hash ^ word) * kPrime;
    }
    for (; i < size; ++i) hash = (hash ^ (uint8_t)data[i]) * kPrime;
    return hash;
}

bool save_checksum_matches(const std::string& bytes) {
    if (bytes.size() < kSaveTrailerSize) return false;
    const size_t body = bytes.size() - kSaveTrailerSize;
    SaveReader in(bytes.data() + body, kSaveTrailerSize);
    char tag[4] = {};
    in.get(tag);
    const auto size = in.read<uint32_t>();
    const auto sum = in.read<uint64_t>();
    return std::memcmp(tag, "SOMA", 4) == 0 && size == sizeof(sum) && sum == save_checksum(bytes.data(), body);
}

std::string read_save_bytes(const std::string& path) {
    // Um mundo 4096x4096 com todas as pilhas cheias fica abaixo disto.
    constexpr uintmax_t kMaxFileSize = 700u << 20;
    std::error_code error;
    const uintmax_t size = std::filesystem::file_size(path, error);
    if (error || size > kMaxFileSize) return {};
    // fread e nao ifstream: o filebuf do MSVC leva o triplo do tempo num save inteiro.
    std::FILE* file = nullptr;
    if (fopen_s(&file, path.c_str(), "rb") != 0) return {};
    std::string bytes((size_t)size, '\0');
    const bool complete = std::fread(bytes.data(), 1, bytes.size(), file) == bytes.size();
    std::fclose(file);
    return complete ? bytes : std::string{};
}

bool read_save_summary(const std::string& path, SaveSummary& summary) {
    std::ifstream file(path, std::ios::binary);
    char raw[20] = {};
    if (!file.read(raw, sizeof(raw))) return false;
    SaveReader in(raw, sizeof(raw));
    SaveHeader header;
    if (!read_save_header(in, header)) return false;
    return header.version >= kSaveVersion ? read_block_summary(file, summary)
                                          : read_legacy_summary(file, header, summary);
}
