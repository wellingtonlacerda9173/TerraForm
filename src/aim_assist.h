#pragma once

#include "math_core.h"

// Ajuda de mira, só para quem joga com controle e pode ser desligada. Perto de um alvo à vista o giro pesa mais
// (atrito) e a vista acompanha um pouco o alvo (atração). Nunca mira sozinha: a atração só existe enquanto o jogador
// mexe na câmera ou anda, e some fora de poucos graus.
struct AimAssist {
    float friction = 1.0f;                  // multiplica o giro pedido
    float yaw = 0.0f, pitch = 0.0f;         // graus a somar na câmera neste quadro
};
AimAssist aim_assist(const Vec3& eye, float yaw, float pitch, bool steering, float dt);
