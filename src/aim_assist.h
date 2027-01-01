#pragma once

#include "math_core.h"

// Ajuda de mira, só no controle e com a pistola na mão (ajuste "Ajuda de mira": desligada, leve ou forte). A câmera pesa
// mais sobre uma criatura à vista; puxar o gatilho de mira leva a vista até ela, uma vez; e, na forte, a mira acompanha
// parte do movimento dela. O tiro sai sempre para o centro da tela: a bala nunca curva.
struct AimAssist {
    float friction = 1.0f;                  // multiplica o giro pedido
    float yaw = 0.0f, pitch = 0.0f;         // graus a somar na câmera neste quadro
};
AimAssist aim_assist(const Vec3& eye, const Vec3& view, bool aiming);           // uma vez por quadro

// Onde a vista deve parar ao puxar o gatilho de mira. Falso = nada perto o bastante do centro.
bool aim_assist_pull(const Vec3& eye, const Vec3& view, Vec3& at);
