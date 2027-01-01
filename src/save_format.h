#pragma once

// ============================================================================
// FORMATO DO SAVE (v13)
// ============================================================================
//   "TF3D" | versao | largura | altura | semente          cabecalho, igual desde a v2
//   [4 letras][tamanho u32][dados]  ...                   blocos, em qualquer ordem
//   "SOMA"  8  soma de tudo o que veio antes              sempre o ultimo
// Bloco desconhecido e' pulado; bloco ausente (ou mais curto) deixa o valor padrao. Acrescentar dado
// novo nao muda a versao. Ver a tabela em save_blocks.cpp.

#include <cstdint>
#include <cstring>
#include <string>

constexpr uint32_t kSaveVersion = 13;
constexpr size_t kSaveTrailerSize = 4 + 4 + 8;
constexpr uint32_t kMaxSaveSide = 4096;   // maior mundo aceito, em tiles

struct SaveHeader {
    uint32_t version = 0, w = 0, h = 0, seed = 0;
};

class SaveWriter {
public:
    std::string bytes;

    void put_bytes(const void* data, size_t size) { bytes.append(static_cast<const char*>(data), size); }
    template <class T>
    void put(const T& value) { put_bytes(&value, sizeof(value)); }

    void begin_block(const char* tag);
    void end_block();
    void finish();   // acrescenta a soma

private:
    size_t m_block = 0;
};

// Leitura com limite: o que nao cabe no que resta nao e' lido, o destino fica como estava e ok() passa
// a ser falso.
class SaveReader {
public:
    SaveReader(const char* data, size_t size) : m_data(data), m_left(size) {}

    size_t left() const { return m_left; }
    bool ok() const { return m_ok; }
    void fail() { m_ok = false; m_left = 0; }

    bool get_bytes(void* out, size_t size) {
        const char* from = take(size);
        if (from && size) std::memcpy(out, from, size);
        return from != nullptr;
    }
    template <class T>
    bool get(T& value) { return get_bytes(&value, sizeof(value)); }
    template <class T>
    T read(T value = T{}) {
        get(value);
        return value;
    }

    // Os proximos `size` bytes como um leitor proprio.
    SaveReader slice(size_t size) {
        const char* from = take(size);
        return from ? SaveReader(from, size) : SaveReader(nullptr, 0);
    }

private:
    const char* take(size_t size) {
        if (!m_ok || size > m_left) {
            fail();
            return nullptr;
        }
        const char* from = m_data;
        m_data += size;
        m_left -= size;
        return from;
    }

    const char* m_data;
    size_t m_left;
    bool m_ok = true;
};

// Falso se a assinatura ou as dimensoes nao forem de um save.
bool read_save_header(SaveReader& in, SaveHeader& header);

uint64_t save_checksum(const char* data, size_t size);

// O arquivo termina no bloco SOMA e a soma confere.
bool save_checksum_matches(const std::string& bytes);

// Vazio se o arquivo nao existir, nao abrir ou for grande demais para um save.
std::string read_save_bytes(const std::string& path);

// O que a lista de mundos mostra, sem abrir o mundo inteiro.
struct SaveSummary {
    float day_time = 0.0f;
    float terraform = 0.0f;
    int objective = -1;   // meta da colonia; -1 = o save nao diz
    int mission = -1;     // missao da historia; -1 = jogo livre
};
bool read_save_summary(const std::string& path, SaveSummary& summary);
