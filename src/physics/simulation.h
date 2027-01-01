#pragma once

#include "physics/physics.h"

#include <functional>

struct World;

// ============================================================================
// O MUNDO DO JOGO NA FISICA
// ============================================================================
// Relevo em blocos de 8 m, so' em volta do que se mexe, com os mesmos vertices e as mesmas diagonais de
// terrain_surface.h. Sobre ele, uma caixa por coluna ocupada: casca da base, modulos, pilhas, afloramentos
// e pedras grandes, com a altura que o jogador ja' encontra. As bordas do mapa sao paredes, no limite do
// jogador: o relevo espelhado que se ve depois delas nao se pisa.
namespace physics {

// Uma vez por quadro, com o jogo rodando. `before_step` roda antes de cada passo de 1/60 s.
void update(World& world, float frame_dt, const std::function<void(World&)>& before_step = {});

// Mundo novo descarta tudo. update() ja' chama; quem cria corpo antes do primeiro quadro chama tambem.
void prepare(const World& world);

// Antes de trocar ou recarregar o mundo: nenhum corpo e nenhum bloco de relevo sobrevive.
void forget_world();

// O solo, um bloco ou uma pilha mudou (terrain_mesh_mark_dirty).
void ground_changed(int tile_x, int tile_z);

// Garante o relevo em volta do ponto ja', para um raio ou para pousar algo.
void require_ground(const World& world, const Vec3& center, float reach);

// Cenario redondo que nao esta' na grade de blocos (objetos da campanha).
struct Pillar { Vec3 foot; float radius, height; };
void set_pillars(const std::vector<Pillar>& pillars);

// O jogador fora do mundo dos corpos: dentro do rover, morto, num interior.
void set_player_present(bool present);

// blocks_built: montados ou refeitos no ultimo quadro. blocks_waiting: a fila dos que mudaram.
struct Stats { int ground_blocks = 0, blocks_built = 0, blocks_waiting = 0, bodies_awake = 0; };
Stats stats();

}  // namespace physics
