#pragma once

#include "anim/ik.h"

#include <cstdint>
#include <vector>

enum class EnemyType : uint8_t;

// Esqueleto e medidas de cada tipo de criatura, tirados do proprio modelo uma vez so'. Nada aqui usa a
// placa de video: os testes rodam a criatura inteira sem janela.
namespace creatures {

// O que o tiro acertou.
enum class Part : uint8_t { Body, Head, Leg, Tail, Shield, Core };

struct RigLeg {
    anim::Limb limb;
    int hip = -1, foot = -1, toe = -1;
    Vector3 contact{};              // onde a sola toca o chao, no repouso
    float ball = 0.0f;              // altura da junta dos dedos; 0 para quem nao tem dedos
    Vector3 ankle{};                // da junta dos dedos (ou da sola) ao osso do pe'
    Vector3 pole{};                 // para onde o joelho aponta no repouso
};

// Caixa da pele presa a um osso, no referencial dele. Serve para o tiro; os pontos extremos, para o tombo.
struct RigBox {
    int bone = 0;
    Vector3 low{}, high{};
    Part part = Part::Body;
};
struct RigPoint {
    int bone = 0;
    Vector3 at{};
    bool leg = false;
};

struct Rig {
    bool ready = false;
    anim::Skeleton skeleton;
    anim::Joint rest[anim::kMaxBones];
    std::vector<RigLeg> legs;
    std::vector<RigBox> boxes;
    std::vector<RigPoint> points;
    int root = 0, pelvis = -1, spine0 = -1, spine1 = -1, neck = -1, neck1 = -1, head = -1, jaw_l = -1, jaw_r = -1;
    std::vector<int> tail;
    const anim::Socket *muzzle = nullptr, *core = nullptr, *hit = nullptr;
    std::vector<const anim::Socket*> eyes;
    float core_radius = 0.1f, hit_radius = 0.5f;
    float height = 1.0f, length = 1.0f, hips = 1.0f;    // hips: altura do corpo sobre as pernas

    int bone(const char* name) const { return skeleton.bone(name); }
};

// Le o modelo na primeira vez. Se o arquivo faltar, ready fica falso e a criatura anda sem corpo animado.
const Rig& rig_of(EnemyType type);
const char* model_name(EnemyType type);

}  // namespace creatures
