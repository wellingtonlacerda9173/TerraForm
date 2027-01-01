#pragma once

#include "anim/skeleton.h"

namespace anim {

// Membro de dois ossos (coxa+canela, braço+antebraço). `rest_pole` é para onde a dobra aponta na pose de
// repouso, no espaço do personagem: joelho para a frente, cotovelo para trás.
struct Limb {
    int upper = -1, lower = -1, end = -1;
    Vector3 rest_pole{0.0f, 0.0f, 1.0f};
    float length = 0.0f;                    // esticado
    Quaternion upper_bind, lower_bind;      // do referencial do membro para o osso
};
Limb make_limb(const Skeleton& skeleton, const char* upper, const char* lower, const char* end, Vector3 rest_pole);

// Leva a ponta do membro a `target`, com a dobra virada para `pole` (os dois no espaço do personagem).
// Alvo longe demais: o membro estica até quase reto e aponta para ele. Devolve quanto faltou, em metros.
// `world` entra e sai atualizado para este ramo.
float solve_limb(const Skeleton& skeleton, Pose& pose, Joint* world, const Limb& limb, Vector3 target, Vector3 pole);

// Orienta um osso no espaço do personagem, sem mexer no pai.
void set_rotation(const Skeleton& skeleton, Pose& pose, Joint* world, int bone, Quaternion rotation);

// Passa ao antebraço parte do giro que sobrou no punho: a manga torce por igual em vez de estrangular.
void share_twist(const Skeleton& skeleton, Pose& pose, Joint* world, const Limb& limb, float amount);

}  // namespace anim
