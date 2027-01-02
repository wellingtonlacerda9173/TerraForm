#pragma once

#include "anim/gait.h"
#include "anim/ik.h"
#include "anim/skeleton.h"
#include "anim/spring.h"

// Animação por código de quem anda sobre duas pernas, com os ossos de tools/characters (jogador e inimigos
// humanoides). A cada quadro: diga o que o corpo está fazendo em BipedInput, chame update() e desenhe
// bones(). Golpes entram uma vez por recoil(), strike() e hurt().
//
// O tempo só corre por `dt` e nada é sorteado: a mesma sequência de entradas dá a mesma pose.
namespace anim {

enum class Hands { Free, OneHanded, TwoHanded };    // o que a mão direita segura

struct BipedInput {
    Vector3 position{};                     // entre os pés, no mundo
    float yaw = 0.0f;                       // graus; 0 olha para +Z e 90 para +X
    float vertical_speed = 0.0f;
    bool grounded = true;
    bool flying = false;                    // propulsor empurrando
    bool braking = false;                   // propulsor freando a queda
    // Quem voa com inércia diz para onde se inclina, aceso ou apagado. Sem isto a inclinação sai da velocidade.
    bool in_flight = false;
    Vector3 lean{};                         // no mundo, em graus
    float thrust = 1.0f;                    // 0..1
    bool swimming = false;
    bool sliding = false;                   // escorregando sem andar
    Hands hands = Hands::Free;
    bool raised = false;                    // arma ou ferramenta apontada para `target`
    Vector3 target{};
    bool dead = false;
    GroundHeight ground = nullptr;
};

class Biped {
public:
    bool setup(const Skeleton& skeleton);   // falso: falta algum osso
    void reset();                           // próximo update() começa do zero, sem transição
    void update(float dt, const BipedInput& input);

    void recoil(float strength);            // tiro
    void strike(float strength);            // a ferramenta bateu
    void hurt(Vector3 direction, float strength);       // direção do golpe no mundo

    // Um por osso, em volta de origin(), já com o giro do corpo.
    const Joint* bones() const { return m_world; }
    Vector3 origin() const { return m_origin; }
    float yaw() const { return m_yaw; }
    Joint socket(const char* name) const;   // no mundo
    float raised() const { return m_raised; }           // 0..1
    const Gait& gait() const { return m_gait; }
    // Quanto o alvo ficou além do alcance da perna no último quadro, em metros (para testes).
    float leg_shortfall(int side) const { return m_shortfall[side]; }

private:
    struct Side {
        Limb arm, leg;
        int clavicle, fingers, thumb, toe;
        Quaternion foot_rest, toe_rest;     // no espaço do personagem
        Vector3 ankle_from_ball;
    };
    void update_states(float dt, const BipedInput& input);
    void update_yaw(float dt, const BipedInput& input);
    void pose_ground(float dt);
    void update_flight(float dt, const BipedInput& input);
    void pose_air(const BipedInput& input);
    void pose_flight(Pose& air, const BipedInput& input) const;
    void pose_water(const BipedInput& input);
    void pose_death();
    void place_body(const BipedInput& input);
    void place_legs();
    void hold(const BipedInput& input);
    Vector3 hip(int side) const { return m_world[m_side[side].leg.upper].position; }

    const Skeleton* m_skeleton = nullptr;
    Side m_side[2];                         // 0 esquerda, 1 direita
    int m_pelvis = -1, m_spine = -1, m_chest = -1, m_neck = -1, m_head = -1, m_backpack = -1;
    float m_ball_height = 0.0f;
    Joint m_grip;                           // da mão direita para o cabo
    Mask m_arms;
    Pose m_stand, m_rise, m_fall, m_hover, m_brake, m_float, m_glide, m_kneel, m_fallen, m_carry;

    Gait m_gait;
    Pose m_pose;
    Joint m_world[kMaxBones];
    Vector3 m_origin{}, m_last_position{}, m_velocity{};
    float m_yaw = 0.0f, m_turn_rate = 0.0f, m_time = 0.0f;
    bool m_fresh = true;
    float m_slide = 0.0f, m_air = 0.0f, m_air_time = 0.0f, m_fly = 0.0f, m_brake_level = 0.0f, m_swim = 0.0f, m_raised = 0.0f;
    float m_two_handed = 0.0f, m_carrying = 0.0f, m_stroke = 0.0f, m_dead_time = 0.0f, m_fall_speed = 0.0f;
    float m_flight = 0.0f, m_thrust = 0.0f;
    Spring m_crouch, m_lean, m_bank, m_aim_yaw, m_aim_pitch, m_kick, m_hit_pitch, m_hit_roll, m_pack, m_lag;
    // Voando: o tronco segue a inclinação pedida, as pernas vêm atrasadas.
    Spring m_tilt, m_roll, m_legs_tilt, m_legs_roll, m_look;
    float m_shortfall[2] = {};
};

}  // namespace anim
