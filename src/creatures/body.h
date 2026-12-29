#pragma once

#include "anim/gait.h"
#include "anim/skeleton.h"
#include "anim/spring.h"
#include "creatures/rig.h"

// Corpo animado de uma criatura de 2, 4 ou 6 pernas. A cada quadro: diga o que ela esta' fazendo em
// BodyInput, chame update() e desenhe bones(). Marcha pela distancia andada (anim::Gait), pe' preso ao
// chao por IK, corpo que segue a encosta, e por cima as poses de golpe, dor e morte.
// O tempo so' corre por `dt` e nada e' sorteado: a mesma sequencia de entradas da' a mesma pose.
namespace creatures {

// Golpe em curso. Cada tipo tem a pose dele para cada um.
enum class Act : uint8_t {
    None,
    Strike,     // de perto: dentada, laminas, cabecada
    Rush,       // bote do Rastejador, ariete do Bruto, investida do Alfa e do Guardiao
    Shoot,      // dardo do Espreitador, carga em arco do Bruto
    Howl,       // uivo do Alfa, rugido do Guardiao
    Stomp,      // pisao do Guardiao
    Sweep,      // cauda do Guardiao
    Beam,       // feixe do Guardiao
};

struct BodyInput {
    Vector3 position{};                 // no chao, entre os pes
    float yaw = 0.0f;                   // graus, na convencao de anim: 0 olha para +Z e 90 para +X
    float hop = 0.0f;                   // metros acima do chao, no salto
    bool looking = false;
    Vector3 look{};                     // o que a cabeca acompanha
    Act act = Act::None;
    float wind = 0.0f, hit = 0.0f, rest = 0.0f;     // 0..1 de cada tempo do golpe: preparar, bater, recompor
    float alert = 0.0f;                 // 0 vagando, 1 em combate
    float guard = 0.0f;                 // Bruto atras dos paveses, Espreitador abaixado na pedra
    int side = 0;                       // pata do pisao (0 ou 1), lado da cauda (0 ou 1)
    Vector3 target{};                   // onde a pata do pisao desce
    float open = 0.0f;                  // petalas do Guardiao
    unsigned lost_plates = 0;           // bit por placa ja' solta
    float buried = 0.0f;                // 1 = ainda enterrado (entrada do Guardiao)
    bool dead = false;
    anim::GroundHeight ground = nullptr;
};

class Body {
public:
    void reset(EnemyType type);
    void update(float dt, const BodyInput& input);
    // Tranco no corpo; `bone` e' o osso atingido (-1 = o corpo todo).
    void hurt(Vector3 direction, float strength, int bone);

    bool ready() const { return m_rig && m_rig->ready && m_posed; }
    const Rig* rig() const { return m_rig; }
    const anim::Joint* bones() const { return m_world; }        // em volta de origin(), ja' com o giro
    Vector3 origin() const { return m_origin; }
    void carry(Vector3 by) { m_origin.x += by.x; m_origin.y += by.y; m_origin.z += by.z; }     // a pose inteira, para outro lugar
    anim::Joint at(const anim::Socket* socket) const;           // no mundo
    const anim::Gait& gait() const { return m_gait; }
    int landed() const { return m_landed; }                     // bit por pe' que pousou neste quadro
    float shortfall(int leg) const { return m_shortfall[leg]; } // quanto faltou para o pe' alcancar o apoio
    bool settled() const { return m_settled; }                  // morto e ja' assentado no chao

private:
    void walk(float dt, const BodyInput& input);
    void compose(float dt, const BodyInput& input);
    void pose_crawler(const BodyInput& input);
    void pose_stalker(const BodyInput& input);
    void pose_brute(const BodyInput& input);
    void pose_alpha(const BodyInput& input);
    void pose_guardian(const BodyInput& input);
    void place(const BodyInput& input);
    void place_legs(const BodyInput& input);
    void fall(float dt, const BodyInput& input);
    void flex(int bone, float x, float y = 0.0f, float z = 0.0f) { anim::rotate(m_pose, bone, {x, y, z}); }
    void jaws(float open, float drop = 0.0f);

    const Rig* m_rig = nullptr;
    int m_type = 0;
    bool m_fresh = true, m_posed = false, m_settled = false;
    anim::Gait m_gait;
    anim::Pose m_pose;
    anim::Joint m_world[anim::kMaxBones];
    Vector3 m_origin{}, m_last{}, m_velocity{};
    float m_yaw = 0.0f, m_turn = 0.0f, m_accel = 0.0f, m_time = 0.0f, m_air = 0.0f;
    float m_antic = 0.0f, m_blow = 0.0f, m_alert = 0.0f, m_guard = 0.0f, m_open = 0.0f;
    // Somados a cada quadro pela pose do golpe e aplicados no corpo inteiro.
    float m_pitch = 0.0f, m_roll = 0.0f, m_twist = 0.0f;
    Vector3 m_shift{};
    anim::Spring m_lift, m_slope, m_bank, m_lean, m_press, m_hurt_pitch, m_hurt_roll, m_head_yaw, m_head_pitch, m_head_snap, m_tail;
    anim::Spring m_leg_give[anim::kMaxFeet];
    int m_landed = 0;
    float m_shortfall[anim::kMaxFeet] = {};

    // Tombo.
    static constexpr int kGrid = 7;
    float m_fall_time = -1.0f, m_fall_side = 1.0f, m_fall_push = 0.0f;
    anim::Pose m_fall_pose;
    anim::Joint m_fall_root;
    float m_fall_y = 0.0f, m_fall_grid[kGrid*kGrid] = {}, m_fall_cell = 1.0f;
    Vector3 m_fall_normal{0.0f, 1.0f, 0.0f};
};

}  // namespace creatures
