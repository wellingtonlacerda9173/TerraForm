#pragma once

#include <stdexcept>
#include <vector>

// ============================================================================
// CENAS DO MODO DE VERIFICACAO
// ============================================================================
// Para acrescentar uma cena: em verify_scenes.cpp, escreva a funcao de preparo e some uma linha na
// tabela do fim do arquivo. O preparo recebe um mundo recem-criado (base montada, jogador na frente
// da eclusa, manha) e so' precisa mudar o que interessa a foto. Regras para a imagem sair sempre
// igual:
//   - lugar achado por busca no mundo, nunca coordenada escrita a mao;
//   - nada de rand() nem relogio: use rng_next_f01() e game_time();
//   - estado novo do jogo (global ou `static`) registrado com SESSION_STATE.

// O mundo nao tem o que a cena precisa, ou o jogo nao chegou ao estado esperado.
struct SceneError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct VerifyScene {
    const char* name;                 // nome da imagem e o que se passa em --verify
    const char* shows;                // o que a imagem tem que mostrar
    void (*prepare)();
    void (*step)() = nullptr;         // antes de cada passo: entrada simulada do jogador
    bool (*ready)() = nullptr;        // so' fotografa quando devolver true
    int warmup_steps = 75;
    bool in_world = true;             // false = tela que existe antes de qualquer mundo
    int film_frames = 0;              // percurso a filmar depois da foto, para medir o que pisca ou salta
    int sweep_frames = 0;             // quadros de varredura depois da foto: so' se conferem os pixels
    void (*sweep)(int frame) = nullptr;     // poe o jogador e a camera no lugar do quadro
    bool stain = false;               // depois da foto, estraga pixels da cena e confere que a tela sai limpa
};

const std::vector<VerifyScene>& verify_scenes();
