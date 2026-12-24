#pragma once

#include "raylib_platform.h"

#include <initializer_list>
#include <string>
#include <vector>

// Esqueleto e pose, sem nada de placa de vídeo. Um quadro de animação é:
//
//     anim::Pose pose = parado;                     // cópia barata, sem alocação
//     anim::blend(pose, correndo, 0.6f, tronco);    // camada por cima, só nos ossos da máscara
//     anim::rotate(pose, cabeca, {10, 0, 0});       // ajuste em graus, no eixo do próprio osso
//     anim::Joint world[anim::kMaxBones];
//     anim::to_model(skeleton, pose, world);        // cada osso no espaço do personagem
//
// Convenção dos ossos (tools/characters): Y ao longo do osso, X é o eixo de flexão. X positivo leva braço
// e coxa para a frente, dobra o cotovelo, inclina o tronco à frente e levanta a ponta do pé; o joelho
// dobra com X negativo.
namespace anim {

constexpr int kMaxBones = 64;               // o mesmo limite de assets/shaders/skinned.glsl

// Rotação e posição, sem escala.
struct Joint {
    Quaternion rotation{0.0f, 0.0f, 0.0f, 1.0f};
    Vector3 position{};
};
Joint operator*(const Joint& parent, const Joint& child);
Joint inverse(const Joint& joint);
Vector3 transform(const Joint& joint, Vector3 point);
Matrix to_matrix(const Joint& joint);

struct Pose {
    int count = 0;
    Joint local[kMaxBones];                 // em relação ao pai
};

struct Mask {
    float weight[kMaxBones] = {};
};

struct Socket {
    std::string name;
    int bone = 0;
    Joint offset;
};

struct Skeleton {
    std::vector<std::string> names;
    std::vector<int> parents;               // sempre menor que o próprio índice; -1 na raiz
    std::vector<Joint> inverse_bind;
    std::vector<Socket> sockets;
    Pose rest;

    int count() const { return (int)names.size(); }
    int bone(const char* name) const;       // -1 se não existir
    const Socket* socket(const char* name) const;
};

// Peso `weight` em `root` e em tudo que pende dele.
void add_branch(const Skeleton& skeleton, Mask& mask, const char* root, float weight);

struct BoneAngles {
    const char* bone;
    Vector3 degrees;
};
// Pose de repouso com ângulos por cima: é assim que se escreve uma pose à mão.
Pose make_pose(const Skeleton& skeleton, std::initializer_list<BoneAngles> angles);

Quaternion from_degrees(Vector3 degrees);
Quaternion blend(Quaternion a, Quaternion b, float t);          // pelo caminho curto, sempre unitário
void blend(Pose& pose, const Pose& over, float t);
void blend(Pose& pose, const Pose& over, float t, const Mask& mask);
void rotate(Pose& pose, int bone, Vector3 degrees);

void to_model(const Skeleton& skeleton, const Pose& pose, Joint* out);
// Só `bone` e os que vêm depois dele: basta depois de mexer num membro.
void to_model(const Skeleton& skeleton, const Pose& pose, Joint* out, int bone);

}  // namespace anim
