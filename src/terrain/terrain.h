#pragma once

#include "gfx/gfx.h"

struct World;
enum class Block : uint8_t;

// Desenho do solo do planeta. Um quadro é: update() antes dos passes e draw() em cada um.
//
//   block.h      um bloco de 32x32 colunas em vértices e mapas (só contas)
//   workers.h    threads que montam blocos a partir de uma cópia das colunas
//   schedule.h   quais blocos faltam e em que ordem
//   materials.h  texturas e shaders
//   terrain.cpp  sobe os blocos à placa, escolhe o nível de cada um e desenha
//
// Perto da câmera há malha de detalhe (0,5 m a 2 m); a malha distante cobre o mundo inteiro e entra em
// todo bloco que ainda não tem a outra: nunca há buraco. Além da borda, o mapa se repete espelhado.
namespace terrain {

struct Look {
    int quality = 1;            // 0 baixa, 1 média, 2 alta
    float thaw = 0.0f;          // 0 planeta congelado, 1 terraformado
};

void update(const World& world, Vector3 eye, const Look& look);
void draw(gfx::Pass pass);
void shutdown();

// Minério e pedra são parte do solo: quem desenha os outros blocos pula estes.
bool draws(Block block);

// Até onde há relevo desenhado: é o que a névoa e a projeção usam.
constexpr float kHorizon = 2200.0f;

struct Stats {
    int waiting = 0;            // blocos que ainda não estão na placa como deviam
    int drawn = 0, triangles = 0;       // no passe opaco
    int built = 0;              // blocos recebidos desde o início
    size_t gpu_bytes = 0;
    double cpu_ms = 0.0;        // no quadro: atualizar e enviar os três passes
};
const Stats& stats();

// Medianas por quadro desde a última leitura, em ms.
struct Timings { double cpu, shadow_ground, shadow_rocks, ground, rocks, water; };
Timings take_timings();

}  // namespace terrain
