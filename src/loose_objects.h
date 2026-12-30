#pragma once

#include "gfx/gfx.h"
#include "physics/physics.h"

struct World;

// ============================================================================
// OBJETOS SOLTOS
// ============================================================================
// Pedras pequenas pelo planeta, caixas em volta da base e destrocos perto da Aurora: rolam quando o rover, o
// jogador, um tiro ou uma explosao os toca, e dormem quando param. Nascem do mundo (mesma semente, mesmos
// lugares) em volta do jogador e somem longe dele; nao vao para o save.
namespace loose {

enum class Kind : uint8_t { Rock, Crate, Debris };

constexpr int kMost = 64;
constexpr int kMostBirths = 2;                          // por quadro: o resto espera os proximos

void update(World& world, float dt);                    // depois da fisica do quadro
void reset();
void clear_around(float x, float z, float radius);      // o rover nao pousa em cima de pedra
int count();

// Raio da pistola: encurta `reach` ate' o objeto e o empurra. Falso = nada solto no caminho.
bool shoot(const Vec3& from, const Vec3& way, float& reach, float push);

physics::Body spawn(Kind kind, const Vec3& at, float size, float turn);      // fora do sorteio (testes, cenas)

void draw(gfx::Pass pass);                              // loose_objects_draw.cpp

struct Object {
    physics::Body body = physics::kNone;
    Kind kind = Kind::Rock;
    Vec3 half;                                          // meias medidas
    uint32_t look = 0;                                  // variacao de cor e forma
    int cell_x = 0, cell_z = 0;
    int slot = -1;                                      // lugar dentro da celula; -1 = posto a mao
};
const std::vector<Object>& objects();
const std::vector<Vec3>& rock_points(uint32_t look);    // pedra de meias medidas 1: a mesma forma que colide

}  // namespace loose
