#pragma once

#include "audio/mixer.h"

#include <future>
#include <memory>
#include <string>
#include <vector>

// A voz do radio: acha a gravacao de cada fala, carrega em segundo plano e toca uma por vez. Conta o tempo pelo relogio do
// jogo, como as outras vozes: da' o mesmo resultado sem placa de som.
namespace audio {

// Arquivo da fala em assets/sounds, sem extensao: de quem e' a voz e o FNV-1a de 64 bits do texto exato, com os {botoes}.
// A mesma conta de tools/audio/voz.py: mudar uma virgula do texto pede outra gravacao (docs/design/narracao.md).
std::string line_file(const std::string& who, const std::string& text);

class Narrator {
public:
    static constexpr float kLead = 0.15f;       // do toque do comunicador ate' a primeira silaba
    static constexpr float kBreath = 0.35f;     // da ultima silaba ate' poder vir outra fala

    explicit Narrator(Mixer& mixer) : m_mixer(mixer) {}

    void start(bool wait) { m_wait = wait; }    // `wait`: carrega na hora, sem segundo plano
    void enable(bool on);                       // desligada, nenhuma fala toca; a que estiver tocando para

    void say(const std::string& file);          // corta a que estiver tocando
    void prepare(const std::string& file);      // a seguinte: na vez dela ja' esta' na memoria
    void cut();

    // `held`: jogo parado, painel aberto ou escolha na tela. A voz espera e continua de onde parou.
    // Verdadeiro: a fala comecou neste quadro.
    bool update(float dt, bool held);

    bool busy() const { return m_now.line.valid() || m_left > 0.0f; }   // carregando ou falando
    float left() const { return m_left; }       // segundos, com o respiro do fim

private:
    using Loading = std::future<std::unique_ptr<Clip>>;     // nulo = sem gravacao
    struct Take {
        std::string file;
        Loading line;
    };
    Take take(const std::string& file) const;
    void drop(Take& take);

    Mixer& m_mixer;
    Take m_now, m_next;
    std::vector<Loading> m_dropped;             // trocadas antes de carregar: destruir uma delas faria o quadro esperar o disco
    float m_lead = 0.0f, m_left = 0.0f;
    bool m_wait = false, m_on = true, m_held = false;
};

}  // namespace audio
