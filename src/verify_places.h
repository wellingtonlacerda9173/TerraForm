#pragma once

#include "blocks.h"

#include <vector>

// ============================================================================
// ONDE FOTOGRAFAR (modo de verificacao)
// ============================================================================
// Busca no mundo gerado o lugar que cada cena precisa. Nada de coordenada escrita a mao: a geracao do
// terreno vai mudar, e uma cena de lago apontada para um numero passaria a fotografar um deserto sem
// ninguem perceber. Quando o mundo nao tem o que se procura, a busca lanca SceneError.

struct Spot {
    int x = 0;
    int z = 0;
};

struct Viewpoint {
    Spot stand;             // onde o jogador fica
    float heading = 0.0f;   // para onde se olha, em graus, na convencao de Player::rotation:
                            // 0 = +z (sul), 90 = +x (leste)
};

struct ViewRules {
    float min_distance = 0.0f;       // do jogador ao centro do assunto, em tiles
    float max_distance = 0.0f;
    int clearance = 4;               // tiles livres e quase planos em volta do jogador
    Block stand_on = Block::Air;     // Air = qualquer chao seco
};

// De onde se ve mais tiles do assunto, com chao livre para o jogador e para a camera atras dele.
Viewpoint find_viewpoint(const std::vector<Spot>& subject, const ViewRules& rules);

// Mancha continua deste solo (lago, lava, areia...) mais perto da base, com pelo menos `min_tiles`.
std::vector<Spot> nearest_patch(Block ground, size_t min_tiles);

// A montanha que mais toma o ceu de quem olha, sem contar vulcoes. `heading` e `tolerance` (graus)
// limitam a direcao do olhar.
Viewpoint find_mountain_view(float heading = 0.0f, float tolerance = 180.0f);

// Da borda de um canion para a parede em frente.
Viewpoint find_canyon_view();

// De fora da borda para o fundo de uma cratera.
Viewpoint find_crater_view();

// Afloramento com mais tipos de minerio juntos.
std::vector<Spot> richest_ore_outcrop();

// Chao livre e quase plano mais perto de `from`, com este raio.
Spot nearest_open_ground(Spot from, int radius);

// Direcao de um ponto a outro, na convencao de Viewpoint::heading.
float heading_between(Spot from, Spot to);
