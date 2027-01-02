#pragma once

#include "math_core.h"

#include <optional>

// Foco no alvo (ajuste "Foco no alvo"), com mouse ou controle e a pistola na mão. Ao mirar, a vista gira até a criatura
// à vista mais perto da mira; no Forte ela acompanha a criatura até o jogador soltar a mira, perdê-la de vista ou se
// afastar. O tiro sai sempre para o centro da tela: a bala nunca curva.
//
// Quem decide quando se mira é aim_camera.cpp; aqui mora só quem está em foco e para onde a vista vai por causa dele.
enum class FocusLevel { Off, Turn, Follow };    // só aproxima; vira uma vez; vira e acompanha
FocusLevel target_focus_level();

// No instante de mirar. Devolve onde está a criatura escolhida; nada = nenhuma por perto.
std::optional<Vec3> target_focus_begin(const Vec3& eye, const Vec3& ray);
void target_focus_end();
bool target_focus_held();                       // há uma criatura em foco
bool target_focus_leads();                      // e é ela quem leva a vista: colada no jogador, a vista é dele

// Metros do jogador, na horizontal. A linha da vista passa ao lado do ombro: mais perto que isso não há giro que leve a
// mira até o ponto, e a vista rodaria sem parar atrás dele.
constexpr float kNearestAim = 1.0f;

// Direção da vista com este giro e esta inclinação, em graus, na convenção da câmera.
Vec3 view_direction(float yaw, float pitch);

// Giro que o jogador pediu, em graus, na convenção da câmera: com alvo, anda com a mira dentro do corpo dele.
void target_focus_nudge(float yaw, float pitch);
// Movimento forte, com x para a direita e y para cima: passa à próxima criatura daquele lado.
void target_focus_fling(const Vec2& way);

void target_focus_update(float dt);             // uma vez por quadro, mirando
void target_focus_apply();                      // última palavra de update_camera_for_frame() sobre a vista

// Quanto do giro do analógico vale agora: perto de uma criatura, sem mirar, a câmera pesa mais.
float target_focus_friction(const Vec3& eye, const Vec3& view);

struct FocusMark {
    Vec3 at;
    float radius;                               // metros
    bool weak;                                  // o tiro, agora, acerta o ponto fraco
};
std::optional<FocusMark> target_focus_mark();   // para a interface
