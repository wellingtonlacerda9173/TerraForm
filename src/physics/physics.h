#pragma once

#include "math_core.h"

#include <cstdint>
#include <vector>

// ============================================================================
// CORPOS RIGIDOS
// ============================================================================
// Fachada da Jolt Physics: so' os arquivos de src/physics/ conhecem a biblioteca (tests/test_fontes.cpp
// reprova outro que a inclua). Unidades: metro, quilo, segundo; +Y para cima.
//
//   physics.h     corpos, juntas, raio, explosao
//   vehicle.h     veiculo com rodas
//   simulation.h  liga isto ao jogo: relevo, agua, jogador e o passo por quadro
//
// O passo e' fixo (60 Hz) e numa thread so': a mesma sequencia de chamadas da' o mesmo resultado, bit a
// bit. Trocar de mundo descarta todos os corpos (generation() muda); quem guarda um Body confere isso.
namespace physics {

struct Quat { float x = 0.0f, y = 0.0f, z = 0.0f, w = 1.0f; };
struct Pose { Vec3 position; Quat rotation; };

Vec3 rotate(const Quat& q, const Vec3& v);
Quat multiply(const Quat& a, const Quat& b);              // aplica b, depois a
Quat conjugate(const Quat& q);
Quat turn(const Vec3& axis, float radians);
Quat slerp(const Quat& a, const Quat& b, float t);
Vec3 to_world(const Pose& pose, const Vec3& local);

using Body = uint32_t;
constexpr Body kNone = 0xFFFFFFFFu;

constexpr float kStep = 1.0f / 60.0f;
constexpr float kGravity = 12.0f;       // entre a da Terra e a do pulo do jogador: cai com peso

enum class Layer : uint8_t {
    Ground,     // relevo, construcoes, rocha: nao se mexe
    Solid,      // caixa, barril, corpo de criatura: o jogador empurra e nao atravessa
    Small,      // pedra e estilhaco: o jogador chuta
    Vehicle,
    Player,
    Count
};

struct Shape {
    enum Kind : uint8_t { Box, Sphere, Cylinder, Capsule, Hull } kind = Box;
    Vec3 half{0.5f, 0.5f, 0.5f};        // caixa: meias medidas; as demais: x = raio, y = meia altura (reta)
    std::vector<Vec3> points;           // Hull
};

struct BodyDef {
    Shape shape;
    Pose pose;
    Layer layer = Layer::Solid;
    float mass = 10.0f;
    float friction = 0.75f, bounce = 0.05f;
    float linear_damping = 0.05f, angular_damping = 0.25f;
    Vec3 velocity, spin;
    float float_factor = 0.5f;          // empuxo na agua: abaixo de 1 afunda, acima boia
    bool asleep = false;
};

Body create(const BodyDef& def);
void destroy(Body body);                // tambem desfaz as juntas dele
bool alive(Body body);
bool awake(Body body);
void wake(Body body);
void wake_area(const Vec3& low, const Vec3& high);

Pose pose(Body body);                   // no ultimo passo
Pose render_pose(Body body);            // entre os dois ultimos passos, para o desenho
void place(Body body, const Pose& pose);
Vec3 velocity(Body body);
Vec3 spin(Body body);
void set_velocity(Body body, const Vec3& linear, const Vec3& angular);
void impulse(Body body, const Vec3& newton_seconds, const Vec3& at);
float mass(Body body);

// ---- Cenario imovel ----
Body create_mesh(const Vec3& origin, const std::vector<Vec3>& vertices, const std::vector<uint32_t>& triangles);
struct Box { Vec3 center, half; };
Body create_boxes(const std::vector<Box>& boxes, const std::vector<Shape>& hulls = {});   // em coordenadas do mundo

// ---- Corpo articulado ----
// Capsulas de `a` a `b`, cada uma presa ao pai no ponto `a`. pose() de cada corpo: centro da capsula, com o
// eixo Y local de a para b. Destruir um corpo solta as juntas dele.
struct Bone {
    int parent = -1;                    // indice anterior na lista; -1 = raiz
    Vec3 a, b;
    float radius = 0.1f, mass = 5.0f;
    float swing = 0.7f, twist = 0.4f;   // folga da junta, em radianos
};
std::vector<Body> ragdoll_spawn(const std::vector<Bone>& bones, const Vec3& velocity);

// ---- Consultas e forcas ----
struct RayHit { Vec3 point, normal; Body body = kNone; float fraction = 1.0f; };
bool raycast(const Vec3& from, const Vec3& to, RayHit& hit);

// Empurra o que estiver em volta, mais forte no centro. `force` em newton-segundo sobre cada corpo.
void explosion(const Vec3& center, float radius, float force);

// Corpos de `layer` que uma capsula em pe' atravessa: direcao e quanto ELA teria de andar para sair.
struct Overlap { Body body; Vec3 out; Vec3 point; };
std::vector<Overlap> overlaps(const Vec3& foot, float radius, float height, Layer layer);

// ---- Passo ----
int advance(float frame_dt);            // passos que cabem neste quadro; atualiza o alpha do desenho
void tick();                            // um passo de kStep
const std::vector<Body>& active();      // corpos moveis acordados, sem o jogador
void buoyancy(Body body, float surface_y, float factor, float drag);
void move_player(bool present, const Vec3& foot, float radius, float height);

void reset();
uint32_t generation();
int body_count();                       // moveis e imoveis

}  // namespace physics
