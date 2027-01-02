#include "anim/biped.h"

#include "raymath.h"

namespace anim {
namespace {

constexpr float kTeleport = 1.5f;
constexpr float kStandDrop = 0.012f;        // ninguém fica de pé com o joelho travado
constexpr float kLegReach = 0.985f;         // parcela da perna esticada que o quadril pode exigir
constexpr float kDeathKneel = 0.55f, kDeathFall = 1.25f;    // segundos

float smooth(float edge0, float edge1, float x) {
    const float t = std::clamp((x - edge0)/(edge1 - edge0), 0.0f, 1.0f);
    return t*t*(3.0f - 2.0f*t);
}
float mix(float a, float b, float t) { return a + (b - a)*t; }

Vector3 heading(float yaw) { return {std::sin(yaw*DEG2RAD), 0.0f, std::cos(yaw*DEG2RAD)}; }
Quaternion turn_y(float degrees) { return QuaternionFromAxisAngle({0, 1, 0}, degrees*DEG2RAD); }
Quaternion turn_x(float degrees) { return QuaternionFromAxisAngle({1, 0, 0}, degrees*DEG2RAD); }
Quaternion turn_z(float degrees) { return QuaternionFromAxisAngle({0, 0, 1}, degrees*DEG2RAD); }

// Base com Y em `y` e Z o mais perto possível de `z`.
Quaternion facing(Vector3 y, Vector3 z) {
    y = Vector3Normalize(y);
    const Vector3 x = Vector3Normalize(Vector3CrossProduct(y, z));
    z = Vector3CrossProduct(x, y);
    Matrix m = MatrixIdentity();
    m.m0 = x.x; m.m1 = x.y; m.m2 = x.z;
    m.m4 = y.x; m.m5 = y.y; m.m6 = y.z;
    m.m8 = z.x; m.m9 = z.y; m.m10 = z.z;
    return QuaternionNormalize(QuaternionFromMatrix(m));
}

}  // namespace

bool Biped::setup(const Skeleton& skeleton) {
    m_skeleton = nullptr;
    m_pelvis = skeleton.bone("pelvis");
    m_spine = skeleton.bone("spine");
    m_chest = skeleton.bone("chest");
    m_neck = skeleton.bone("neck");
    m_head = skeleton.bone("head");
    m_backpack = skeleton.bone("backpack");     // só o jogador tem
    if (m_pelvis < 0 || m_spine < 0 || m_chest < 0 || m_neck < 0 || m_head < 0) return false;

    Joint rest[kMaxBones];
    to_model(skeleton, skeleton.rest, rest);
    GaitSpec spec;
    for (int i = 0; i < 2; ++i) {
        const std::string s = i == 0 ? "_l" : "_r";
        Side& side = m_side[i];
        side.arm = make_limb(skeleton, ("upperarm" + s).c_str(), ("forearm" + s).c_str(), ("hand" + s).c_str(), {0, 0, -1});
        side.leg = make_limb(skeleton, ("thigh" + s).c_str(), ("shin" + s).c_str(), ("foot" + s).c_str(), {0, 0, 1});
        side.clavicle = skeleton.bone(("clavicle" + s).c_str());
        side.fingers = skeleton.bone(("fingers" + s).c_str());
        side.thumb = skeleton.bone(("thumb" + s).c_str());
        side.toe = skeleton.bone(("toe" + s).c_str());
        if (side.arm.length <= 0.0f || side.leg.length <= 0.0f || side.toe < 0) return false;
        const Joint foot = rest[side.leg.end], toe = rest[side.toe];
        side.foot_rest = foot.rotation;
        side.toe_rest = toe.rotation;
        side.ankle_from_ball = Vector3Subtract(foot.position, toe.position);
        spec.home[i] = {toe.position.x, 0.0f, toe.position.z};
        spec.offset[i] = 0.5f*(float)i;
        m_ball_height = toe.position.y;
        add_branch(skeleton, m_arms, ("clavicle" + s).c_str(), 1.0f);
    }
    spec.leg = m_side[0].leg.length;
    spec.heel = 0.247f*spec.leg;
    spec.toe = 0.16f*spec.leg;
    m_gait.setup(spec);

    const Socket* grip = skeleton.socket("socket_weapon_r");
    m_grip = grip ? grip->offset : Joint{};

    m_stand = make_pose(skeleton, {
        {"upperarm_l", {3, 0, -21}}, {"forearm_l", {17, 0, 0}}, {"fingers_l", {26, 0, 0}}, {"thumb_l", {12, 0, 0}},
        {"upperarm_r", {3, 0, 21}},  {"forearm_r", {17, 0, 0}}, {"fingers_r", {26, 0, 0}}, {"thumb_r", {12, 0, 0}}});
    m_carry = make_pose(skeleton, {
        {"upperarm_r", {4, 0, 19}}, {"forearm_r", {44, 0, 0}}, {"fingers_r", {74, 0, 0}}, {"thumb_r", {26, 0, 0}}});
    m_rise = make_pose(skeleton, {
        {"pelvis", {4, 0, 0}}, {"spine", {5, 0, 0}}, {"chest", {4, 0, 0}}, {"head", {-9, 0, 0}},
        {"thigh_l", {46, 0, 0}}, {"shin_l", {-62, 0, 0}}, {"foot_l", {-16, 0, 0}},
        {"thigh_r", {2, 0, 0}},  {"shin_r", {-26, 0, 0}}, {"foot_r", {-34, 0, 0}}, {"toe_r", {-8, 0, 0}},
        {"upperarm_l", {-22, 0, -4}}, {"forearm_l", {52, 0, 0}}, {"fingers_l", {36, 0, 0}},
        {"upperarm_r", {34, 0, 6}},   {"forearm_r", {58, 0, 0}}, {"fingers_r", {36, 0, 0}}});
    m_fall = make_pose(skeleton, {
        {"pelvis", {6, 0, 0}}, {"spine", {7, 0, 0}}, {"chest", {6, 0, 0}}, {"head", {10, 0, 0}},
        {"thigh_l", {34, 0, 7}}, {"shin_l", {-46, 0, 0}}, {"foot_l", {-6, 0, 0}},
        {"thigh_r", {8, 0, -7}}, {"shin_r", {-44, 0, 0}}, {"foot_r", {-16, 0, 0}},
        {"upperarm_l", {14, 0, 24}}, {"forearm_l", {36, 0, 0}}, {"fingers_l", {12, 0, 0}},
        {"upperarm_r", {6, 0, -30}}, {"forearm_r", {30, 0, 0}}, {"fingers_r", {12, 0, 0}}});
    m_hover = make_pose(skeleton, {
        {"spine", {3, 0, 0}}, {"chest", {2, 0, 0}},
        {"thigh_l", {15, 0, 4}}, {"shin_l", {-30, 0, 0}}, {"foot_l", {-24, 0, 0}},
        {"thigh_r", {-3, 0, -5}}, {"shin_r", {-40, 0, 0}}, {"foot_r", {-30, 0, 0}},
        {"upperarm_l", {-8, 0, -2}}, {"forearm_l", {34, 0, 0}}, {"fingers_l", {30, 0, 0}},
        {"upperarm_r", {-8, 0, 2}},  {"forearm_r", {34, 0, 0}}, {"fingers_r", {30, 0, 0}}});
    m_brake = make_pose(skeleton, {
        {"pelvis", {-9, 0, 0}}, {"spine", {8, 0, 0}}, {"chest", {6, 0, 0}}, {"head", {12, 0, 0}},
        {"thigh_l", {40, 0, 8}}, {"shin_l", {-44, 0, 0}}, {"foot_l", {4, 0, 0}},
        {"thigh_r", {28, 0, -8}}, {"shin_r", {-40, 0, 0}}, {"foot_r", {2, 0, 0}},
        {"upperarm_l", {8, 0, 20}}, {"forearm_l", {30, 0, 0}}, {"fingers_l", {8, 0, 0}},
        {"upperarm_r", {8, 0, -20}}, {"forearm_r", {30, 0, 0}}, {"fingers_r", {8, 0, 0}}});
    m_float = make_pose(skeleton, {
        {"pelvis", {8, 0, 0}}, {"spine", {4, 0, 0}}, {"head", {-10, 0, 0}},
        {"thigh_l", {30, 0, 9}}, {"shin_l", {-52, 0, 0}}, {"foot_l", {-24, 0, 0}},
        {"thigh_r", {30, 0, -9}}, {"shin_r", {-52, 0, 0}}, {"foot_r", {-24, 0, 0}},
        {"upperarm_l", {16, 0, 12}}, {"forearm_l", {46, 0, 0}},
        {"upperarm_r", {16, 0, -12}}, {"forearm_r", {46, 0, 0}}});
    m_glide = make_pose(skeleton, {
        {"spine", {-5, 0, 0}}, {"chest", {-6, 0, 0}}, {"neck", {-22, 0, 0}}, {"head", {-30, 0, 0}},
        {"thigh_l", {2, 0, 0}}, {"shin_l", {-12, 0, 0}}, {"foot_l", {-46, 0, 0}},
        {"thigh_r", {2, 0, 0}}, {"shin_r", {-12, 0, 0}}, {"foot_r", {-46, 0, 0}}});
    m_kneel = make_pose(skeleton, {
        {"pelvis", {6, 0, 0}}, {"spine", {16, 0, 0}}, {"chest", {18, 0, 0}}, {"neck", {12, 0, 0}}, {"head", {18, 0, 0}},
        {"thigh_l", {14, 0, 3}}, {"shin_l", {-112, 0, 0}}, {"foot_l", {-40, 0, 0}},
        {"thigh_r", {6, 0, -3}}, {"shin_r", {-104, 0, 0}}, {"foot_r", {-40, 0, 0}},
        {"upperarm_l", {12, 0, -16}}, {"forearm_l", {20, 0, 0}}, {"upperarm_r", {6, 0, 18}}, {"forearm_r", {16, 0, 0}}});
    m_fallen = make_pose(skeleton, {
        {"spine", {-4, 6, 0}}, {"chest", {-3, 5, 0}}, {"neck", {-6, 0, 0}}, {"head", {-6, 24, 0}},
        {"thigh_l", {6, 0, 8}}, {"shin_l", {-20, 0, 0}}, {"foot_l", {-50, 0, 0}},
        {"thigh_r", {-2, 0, -5}}, {"shin_r", {-8, 0, 0}}, {"foot_r", {-52, 0, 0}},
        {"upperarm_l", {6, 0, 86}}, {"forearm_l", {22, 0, 0}}, {"upperarm_r", {-8, 0, 6}}, {"forearm_r", {10, 0, 0}}});
    m_skeleton = &skeleton;
    reset();
    return true;
}

void Biped::reset() { m_fresh = true; }

void Biped::recoil(float strength) { m_kick.velocity += 26.0f*strength; }

void Biped::strike(float strength) { m_kick.velocity += 17.0f*strength; }

void Biped::hurt(Vector3 direction, float strength) {
    const Vector3 front = heading(m_yaw);
    m_hit_pitch.velocity += 620.0f*strength*(direction.x*front.x + direction.z*front.z);
    m_crouch.velocity += 0.7f*strength;
    m_hit_roll.velocity += 520.0f*strength*(direction.z*front.x - direction.x*front.z);
}

Joint Biped::socket(const char* name) const {
    const Socket* socket = m_skeleton ? m_skeleton->socket(name) : nullptr;
    if (!socket) return {{0, 0, 0, 1}, m_origin};
    Joint joint = m_world[socket->bone]*socket->offset;
    joint.position = Vector3Add(joint.position, m_origin);
    return joint;
}

void Biped::update(float dt, const BipedInput& input) {
    if (!m_skeleton) return;
    dt = std::clamp(dt, 0.0f, 0.1f);
    if (m_fresh || Vector3Distance(input.position, m_last_position) > kTeleport) {
        m_fresh = false;
        m_last_position = input.position;
        m_yaw = input.yaw;
        m_velocity = {};
        m_turn_rate = m_time = m_dead_time = m_stroke = m_fall_speed = m_air_time = 0.0f;
        m_air = input.grounded || input.swimming ? 0.0f : 1.0f;
        m_fly = input.flying ? 1.0f : 0.0f;
        m_flight = input.in_flight ? 1.0f : 0.0f;
        m_thrust = m_brake_level = 0.0f;
        m_swim = input.swimming ? 1.0f : 0.0f;
        m_slide = 0.0f;
        m_raised = input.raised ? 1.0f : 0.0f;
        m_carrying = input.hands == Hands::OneHanded ? 1.0f : 0.0f;
        m_two_handed = input.hands == Hands::TwoHanded ? 1.0f : 0.0f;
        for (Spring* spring : {&m_crouch, &m_lean, &m_bank, &m_aim_yaw, &m_aim_pitch, &m_kick, &m_hit_pitch,
                               &m_hit_roll, &m_pack, &m_lag, &m_tilt, &m_roll, &m_legs_tilt, &m_legs_roll, &m_look}) spring->reset(0.0f);
        m_gait.reset(input.position, m_yaw, input.ground);
    }
    if (dt > 0.0f) {
        const Vector3 velocity = Vector3Scale(Vector3Subtract(input.position, m_last_position), 1.0f/dt);
        m_velocity = Vector3Lerp(m_velocity, velocity, ease_rate(0.03f, dt));
        m_last_position = input.position;
        m_time += dt;
        update_states(dt, input);
        update_yaw(dt, input);
        update_flight(dt, input);
        if (m_air < 0.5f && !input.swimming) m_gait.update(dt, input.position, m_yaw, input.ground, input.sliding);
    }
    m_pose = m_stand;
    pose_ground(dt);
    pose_air(input);
    pose_water(input);
    pose_death();
    place_body(input);
    place_legs();
    hold(input);
}

void Biped::update_states(float dt, const BipedInput& input) {
    const bool airborne = !input.grounded && !input.swimming;
    m_air_time = airborne ? m_air_time + dt : 0.0f;
    // Um quadro sem chão num degrau não é queda.
    const bool in_air = airborne && (m_air_time > 0.07f || input.vertical_speed > 2.0f || input.flying);
    if (in_air) m_fall_speed = std::max(-input.vertical_speed, 0.0f);
    if (!airborne && m_air > 0.5f) {
        m_gait.reset(input.position, m_yaw, input.ground);
        // O freio tira a velocidade antes do chão, mas as pernas ainda recebem o peso da queda.
        if (!input.swimming) m_crouch.velocity += std::min(0.42f*m_fall_speed + 2.4f*m_brake_level, 5.5f);
        m_fall_speed = 0.0f;
    }
    m_air = approach_value(m_air, in_air ? 1.0f : 0.0f, in_air ? 0.045f : 0.025f, dt);
    // Entre um toque e outro no propulsor o corpo continua voando; só uma queda de verdade desmancha a pose.
    const float flying = input.flying ? 1.0f : (input.in_flight ? smooth(-13.0f, -6.0f, input.vertical_speed) : 0.0f);
    m_fly = approach_value(m_fly, flying, 0.08f, dt);
    m_flight = approach_value(m_flight, input.in_flight ? 1.0f : 0.0f, 0.06f, dt);
    m_thrust = approach_value(m_thrust, input.flying ? input.thrust : 0.0f, 0.05f, dt);
    m_brake_level = approach_value(m_brake_level, input.braking ? 1.0f : 0.0f, 0.06f, dt);
    m_swim = approach_value(m_swim, input.swimming ? 1.0f : 0.0f, 0.10f, dt);
    m_slide = approach_value(m_slide, input.sliding ? 1.0f : 0.0f, 0.10f, dt);
    m_raised = approach_value(m_raised, input.raised && !input.dead ? 1.0f : 0.0f, 0.055f, dt);
    m_carrying = approach_value(m_carrying, input.hands == Hands::OneHanded ? 1.0f : 0.0f, 0.06f, dt);
    if (input.hands != Hands::Free) m_two_handed = approach_value(m_two_handed, input.hands == Hands::TwoHanded ? 1.0f : 0.0f, 0.05f, dt);
    m_dead_time = input.dead ? m_dead_time + dt : 0.0f;

    const float speed = std::hypot(m_velocity.x, m_velocity.z);
    m_stroke += dt*(0.45f + 0.30f*std::min(speed, 3.0f));
    m_crouch.update(std::max(input.raised ? 0.07f*m_two_handed : 0.0f, 0.09f*m_slide), 1.9f, 0.62f, dt);
    m_crouch.value = std::min(m_crouch.value, 0.36f);
    m_kick.update(0.0f, 5.0f, 0.55f, dt);
    m_hit_pitch.update(0.0f, 2.4f, 0.55f, dt);
    m_hit_roll.update(0.0f, 2.4f, 0.55f, dt);

    // O tronco atrasa em relação às pernas: inclina ao arrancar e joga para trás ao frear.
    const Vector3 front = heading(m_yaw);
    const float forward = m_velocity.x*front.x + m_velocity.z*front.z;
    m_lag.update(forward, 1.3f, 1.0f, dt);
    const float push = std::clamp(2.4f*(forward - m_lag.value), -11.0f, 13.0f);
    m_lean.update(push + m_gait.moving()*(2.5f + 8.5f*m_gait.run())*(forward > -0.5f ? 1.0f : -0.4f), 3.0f, 0.8f, dt);
    m_bank.update(std::clamp(0.012f*m_turn_rate*speed, -13.0f, 13.0f), 2.5f, 0.75f, dt);
    const float beat = std::cos(4.0f*PI*(m_gait.phase() - 0.5f*m_gait.duty()) - 1.2f);
    m_pack.update(m_gait.moving()*(1.0f + 2.0f*m_gait.run())*beat + 1.4f*m_crouch.velocity, 4.5f, 0.35f, dt);
}

void Biped::update_yaw(float dt, const BipedInput& input) {
    float target = input.yaw, half_life = 0.02f;
    float aim_yaw = 0.0f, aim_pitch = 0.0f;
    if (input.raised && !input.dead) {
        const Vector3 to = Vector3Subtract(input.target, Vector3Add(input.position, {0.0f, 1.4f, 0.0f}));
        const float aim = std::atan2(to.x, to.z)*RAD2DEG;
        // O quadril abre para o lado do movimento, até onde o tronco consegue torcer de volta para o alvo.
        float open = -12.0f;
        if (m_gait.moving() > 0.5f && m_air < 0.5f) {
            open = angle_delta(aim, std::atan2(m_velocity.x, m_velocity.z)*RAD2DEG);
            if (std::fabs(open) > 100.0f) open = angle_delta(0.0f, open + 180.0f);
            open = std::clamp(open, -48.0f, 48.0f);
        }
        target = aim + open;
        half_life = 0.06f;
        aim_yaw = std::clamp(angle_delta(m_yaw, aim), -75.0f, 75.0f);
        aim_pitch = std::clamp(std::atan2(to.y, std::hypot(to.x, to.z))*RAD2DEG, -60.0f, 60.0f);
    }
    const float turn = angle_delta(m_yaw, target)*ease_rate(half_life, dt);
    m_yaw = angle_delta(0.0f, m_yaw + turn);
    m_turn_rate = approach_value(m_turn_rate, turn/dt, 0.03f, dt);
    m_aim_yaw.update(aim_yaw, 5.0f, 1.0f, dt);
    m_aim_pitch.update(aim_pitch, 5.0f, 1.0f, dt);
}

void Biped::update_flight(float dt, const BipedInput& input) {
    const Vector3 front = heading(m_yaw);
    const float speed = std::hypot(m_velocity.x, m_velocity.z), still = 1.0f - smooth(1.0f, 5.0f, speed);
    // Parado no ar, um balanço de quem se equilibra: pouco mais de um grau.
    const float sway_x = 1.3f*still*std::sin(1.35f*m_time), sway_z = 1.1f*still*std::sin(0.95f*m_time + 1.0f);
    const float tilt = m_flight*(input.lean.x*front.x + input.lean.z*front.z + sway_x);
    const float roll = m_flight*(input.lean.x*front.z - input.lean.z*front.x + sway_z);
    m_tilt.update(tilt, 2.6f, 0.75f, dt);
    m_roll.update(roll, 2.6f, 0.75f, dt);
    m_legs_tilt.update(tilt, 1.2f, 0.55f, dt);
    m_legs_roll.update(roll, 1.2f, 0.55f, dt);
    // A cabeça vira antes do corpo, para onde ele vai.
    const float ahead = speed > 1.5f ? angle_delta(m_yaw, std::atan2(m_velocity.x, m_velocity.z)*RAD2DEG) : 0.0f;
    m_look.update(m_flight*std::clamp(0.10f*m_turn_rate + (std::fabs(ahead) < 100.0f ? 0.5f*ahead : 0.0f), -38.0f, 38.0f), 2.2f, 0.9f, dt);
}

// De pé, andando e correndo: tronco, braços e cabeça. As pernas ficam com place_legs().
void Biped::pose_ground(float) {
    const float moving = m_gait.moving(), run = m_gait.run(), still = 1.0f - moving;
    const float cycle = std::cos(2.0f*PI*m_gait.phase());                               // 1: pé esquerdo toca o chão
    const float weight = std::cos(2.0f*PI*(m_gait.phase() - 0.5f*m_gait.duty()));       // 1: peso todo no esquerdo

    const float hips = -moving*(5.0f + 4.0f*run)*cycle, shoulders = moving*(9.0f + 9.0f*run)*cycle;
    const float roll = moving*(2.4f + 1.2f*run)*weight - 0.6f*m_bank.value;
    rotate(m_pose, m_pelvis, {0.30f*m_lean.value, hips, roll});
    rotate(m_pose, m_spine, {0.35f*m_lean.value + 34.0f*m_crouch.value + 0.5f*m_hit_pitch.value, 0.4f*shoulders,
                             -0.7f*roll - 0.4f*m_bank.value + 0.5f*m_hit_roll.value});
    rotate(m_pose, m_chest, {0.35f*m_lean.value + 28.0f*m_crouch.value + 0.5f*m_hit_pitch.value, 0.6f*shoulders,
                             -0.5f*roll + 0.5f*m_hit_roll.value});
    rotate(m_pose, m_head, {-0.75f*m_lean.value - 42.0f*m_crouch.value - 0.8f*m_hit_pitch.value, -(hips + shoulders),
                            0.4f*m_bank.value});

    // Respiração e o desassossego de quem está parado.
    const float breath = std::sin(2.1f*m_time);
    const float look = still*(5.0f*std::sin(0.41f*m_time) + 3.0f*std::sin(0.23f*m_time + 1.0f));
    rotate(m_pose, m_chest, {-0.9f*breath, 0.25f*look, 0.0f});
    rotate(m_pose, m_head, {0.6f*breath + 1.6f*still*std::sin(0.53f*m_time), look, 0.0f});
    if (m_backpack >= 0) rotate(m_pose, m_backpack, {0.5f*m_pack.value, 0.0f, 0.0f});

    for (int i = 0; i < 2; ++i) {
        const Side& side = m_side[i];
        const float out = i == 0 ? 1.0f : -1.0f;
        const float swing = -out*cycle;                                                 // 1: este braço à frente
        const float amplitude = moving*(17.0f + 19.0f*run);
        const float elbow = moving*(10.0f + 52.0f*run) + moving*(7.0f + 3.0f*run)*swing + 30.0f*m_crouch.value;
        rotate(m_pose, side.clavicle, {moving*(3.0f + 4.0f*run)*swing, 0.0f, 0.0f});
        rotate(m_pose, side.arm.upper, {amplitude*swing - 9.0f*moving*run + 0.8f*breath, 0.0f,
                                        out*(3.0f*moving + 60.0f*m_crouch.value + 26.0f*m_slide + 0.5f*breath)});
        rotate(m_pose, side.arm.lower, {elbow, 0.0f, 0.0f});
        rotate(m_pose, side.fingers, {moving*run*26.0f, 0.0f, 0.0f});
    }

    // Arma na mão: esse braço quase não balança.
    if (m_carrying > 0.0f) {
        const Side& right = m_side[1];
        Pose carry = m_carry;
        rotate(carry, right.arm.upper, {0.3f*moving*(17.0f + 19.0f*run)*cycle, 0.0f, 0.0f});
        rotate(carry, right.arm.lower, {14.0f*moving*run, 0.0f, 0.0f});
        for (int bone : {right.arm.upper, right.arm.lower, right.arm.end, right.fingers, right.thumb})
            if (bone >= 0) m_pose.local[bone].rotation = blend(m_pose.local[bone].rotation, carry.local[bone].rotation, m_carrying);
    }
}

void Biped::pose_air(const BipedInput& input) {
    if (m_air <= 0.001f) return;
    Pose air = m_rise;
    blend(air, m_fall, smooth(4.0f, -5.0f, input.vertical_speed));
    Pose fly = m_hover;
    blend(fly, m_brake, m_brake_level);
    blend(air, fly, m_fly);

    // As pernas arrastam atrás do movimento e balançam, uma fora do compasso da outra.
    const Vector3 front = heading(m_yaw);
    const float forward = m_velocity.x*front.x + m_velocity.z*front.z;
    const float trail = -2.2f*std::clamp(forward, -4.0f, 8.0f)*m_fly*(1.0f - m_flight);
    for (int i = 0; i < 2; ++i) {
        const float drift = std::sin(2.3f*m_time + 1.9f*(float)i);
        rotate(air, m_side[i].leg.upper, {trail + 3.0f*drift, 0.0f, 0.0f});
        rotate(air, m_side[i].leg.lower, {-4.0f + 4.0f*std::sin(2.3f*m_time + 1.9f*(float)i - 0.9f), 0.0f, 0.0f});
        rotate(air, m_side[i].arm.upper, {0.5f*trail + 2.5f*std::sin(1.7f*m_time + 2.4f*(float)i), 0.0f, 0.0f});
    }
    if (m_flight > 0.001f) pose_flight(air, input);
    if (m_carrying > 0.0f) {
        const Side& right = m_side[1];
        for (int bone : {right.arm.lower, right.fingers, right.thumb})
            if (bone >= 0) air.local[bone].rotation = blend(air.local[bone].rotation, m_carry.local[bone].rotation, m_carrying);
    }
    rotate(air, m_spine, {0.6f*m_hit_pitch.value, 0.0f, 0.6f*m_hit_roll.value});
    blend(m_pose, air, m_air);
}

// Por cima da pose de voo: pernas que sobram para trás e chegam depois, braços que equilibram, cabeça no rumo.
void Biped::pose_flight(Pose& air, const BipedInput& input) const {
    const float w = m_flight*m_fly*(1.0f - 0.5f*m_brake_level), loose = 1.0f - m_thrust;
    const Vector3 front = heading(m_yaw);
    const float forward = m_velocity.x*front.x + m_velocity.z*front.z;
    const float swing = m_tilt.value - m_legs_tilt.value, sway = m_roll.value - m_legs_roll.value;     // o que falta para as pernas chegarem
    const float drag = -1.1f*std::clamp(forward, -6.0f, 13.0f);
    for (int i = 0; i < 2; ++i) {
        const Side& side = m_side[i];
        const float out = i == 0 ? 1.0f : -1.0f;
        rotate(air, side.leg.upper, {w*(std::clamp(1.1f*swing, -30.0f, 30.0f) + drag + 12.0f*loose), 0.0f, w*std::clamp(0.9f*sway, -14.0f, 14.0f)});
        rotate(air, side.leg.lower, {w*(-0.7f*std::fabs(drag) - 20.0f*loose - 0.35f*std::fabs(swing)), 0.0f, 0.0f});
        // O braço do lado que sobe abre mais, de contrapeso.
        const float open = 12.0f + 8.0f*loose + 0.45f*std::fabs(swing) + 0.6f*std::max(0.0f, -out*m_roll.value);
        rotate(air, side.arm.upper, {w*(-0.55f*m_tilt.value - 0.5f*swing), 0.0f, w*out*std::min(open, 38.0f)});
    }
    rotate(air, m_spine, {w*0.20f*swing, 0.0f, -w*0.20f*sway});
    // A vista fica no horizonte; subindo olha para cima, descendo procura o chão.
    const float gaze = std::clamp(-1.6f*input.vertical_speed, -10.0f, 20.0f);
    rotate(air, m_neck, {-0.30f*w*m_tilt.value, 0.35f*w*m_look.value, 0.0f});
    rotate(air, m_head, {w*(-0.55f*m_tilt.value + gaze), 0.65f*w*m_look.value, 0.5f*w*m_roll.value});
}

void Biped::pose_water(const BipedInput& input) {
    if (m_swim <= 0.001f) return;
    const float speed = std::hypot(m_velocity.x, m_velocity.z);
    const float glide = smooth(0.4f, 1.5f, speed);
    const float beat = 2.0f*PI*m_stroke;
    Pose tread = m_float, crawl = m_glide;
    for (int i = 0; i < 2; ++i) {
        const float half = PI*(float)i, out = i == 0 ? 1.0f : -1.0f;
        rotate(tread, m_side[i].leg.upper, {16.0f*std::sin(beat + half), 0.0f, 0.0f});
        rotate(tread, m_side[i].leg.lower, {-20.0f*std::sin(beat + half - 1.1f), 0.0f, 0.0f});
        rotate(tread, m_side[i].arm.upper, {5.0f*std::cos(beat), 0.0f, out*12.0f*std::sin(beat)});
        const float kick = std::sin(3.0f*beat + half);
        rotate(crawl, m_side[i].leg.upper, {13.0f*kick, 0.0f, 0.0f});
        rotate(crawl, m_side[i].leg.lower, {-9.0f - 9.0f*std::sin(3.0f*beat + half - 1.0f), 0.0f, 0.0f});
    }
    // O corpo rola para o lado do braço que puxa.
    const float climb = std::clamp(10.0f*input.vertical_speed, -28.0f, 28.0f);
    rotate(crawl, m_pelvis, {74.0f - climb, 9.0f*std::sin(beat), 0.0f});
    rotate(crawl, m_chest, {0.0f, 9.0f*std::sin(beat), 0.0f});
    rotate(crawl, m_head, {0.0f, -14.0f*std::sin(beat), 0.0f});
    blend(tread, crawl, glide);

    // Braçada: a mão entra à frente da cabeça, puxa por baixo do corpo e volta por fora.
    if (glide > 0.0f) {
        Pose arms = tread;
        Joint world[kMaxBones];
        to_model(*m_skeleton, arms, world);
        for (int i = 0; i < 2; ++i) {
            const float a = beat + PI*(float)i, out = i == 0 ? 1.0f : -1.0f;
            const Vector3 path{out*(0.06f + 0.24f*std::max(-std::sin(a), 0.0f)), 0.45f*std::cos(a), 0.15f + 0.26f*std::sin(a)};
            const Quaternion chest = world[m_chest].rotation;
            const Limb& arm = m_side[i].arm;
            solve_limb(*m_skeleton, arms, world, arm,
                       Vector3Add(world[arm.upper].position, Vector3RotateByQuaternion(path, chest)),
                       Vector3RotateByQuaternion({out*0.8f, -0.1f, -0.6f}, chest));
        }
        blend(tread, arms, glide, m_arms);
    }
    blend(m_pose, tread, m_swim);
}

void Biped::pose_death() {
    if (m_dead_time <= 0.0f) return;
    blend(m_pose, m_kneel, smooth(0.0f, kDeathKneel, m_dead_time));
    // Cai acelerando, como peso morto.
    const float t = std::clamp((m_dead_time - kDeathKneel)/(kDeathFall - kDeathKneel), 0.0f, 1.0f);
    blend(m_pose, m_fallen, t*t);
    rotate(m_pose, m_pelvis, {86.0f*t*t, 0.0f, 0.0f});
}

// Altura, balanço e inclinação do corpo inteiro. Sai daqui com m_world e m_origin prontos.
void Biped::place_body(const BipedInput& input) {
    const float moving = m_gait.moving(), run = m_gait.run(), ground = (1.0f - m_air)*(1.0f - m_swim);
    const float weight = std::cos(2.0f*PI*(m_gait.phase() - 0.5f*m_gait.duty()));
    const float beat = std::cos(4.0f*PI*(m_gait.phase() - 0.5f*m_gait.duty()));
    Vector3 shift{};
    shift.x = ground*(moving*(0.022f - 0.010f*run)*weight + (1.0f - moving)*0.010f*std::sin(0.8f*m_time));
    // Andando, o corpo está mais alto em cima da perna de apoio; correndo, mais baixo.
    shift.y = ground*(moving*mix(0.012f, -0.034f, run)*beat - kStandDrop - 0.016f*moving*run) - m_crouch.value*(1.0f - m_swim);
    shift.z = -0.35f*m_crouch.value*ground;

    if (m_dead_time > 0.0f) {
        const float kneel = smooth(0.0f, kDeathKneel, m_dead_time);
        const float t = std::clamp((m_dead_time - kDeathKneel)/(kDeathFall - kDeathKneel), 0.0f, 1.0f);
        shift = Vector3Lerp(shift, Vector3Lerp({0.0f, -0.43f, 0.0f}, {0.0f, -0.79f, 0.16f}, t*t), kneel);
    }
    Joint& pelvis = m_pose.local[m_pelvis];
    pelvis.position = Vector3Add(m_skeleton->rest.local[m_pelvis].position, shift);

    // No ar não há apoio: o corpo inteiro se inclina para onde vai.
    const Vector3 front = heading(m_yaw);
    const float forward = m_velocity.x*front.x + m_velocity.z*front.z, side = m_velocity.x*front.z - m_velocity.z*front.x;
    const float tilt = m_air*m_fly*(1.0f - m_brake_level)*(1.0f - m_raised)*(1.0f - m_flight);
    const float own = m_air*m_flight*(1.0f - 0.6f*m_raised);
    const Quaternion whole = QuaternionMultiply(turn_x(tilt*std::clamp(3.6f*forward, -16.0f, 30.0f) + own*m_tilt.value),
                                                turn_z(-tilt*std::clamp(3.0f*side, -16.0f, 16.0f) - own*m_roll.value - 0.8f*m_air*(1.0f - m_flight)*m_bank.value));
    pelvis.rotation = QuaternionNormalize(QuaternionMultiply(whole, pelvis.rotation));

    // Pontaria: tronco e cabeça dividem o giro até o alvo.
    const float aim = m_raised, yaw = aim*m_aim_yaw.value, pitch = -aim*m_aim_pitch.value;
    rotate(m_pose, m_spine, {0.22f*pitch + 3.0f*aim, 0.45f*yaw, 0.0f});
    rotate(m_pose, m_chest, {0.28f*pitch + 3.0f*aim - 5.0f*m_kick.value, 0.55f*yaw, 0.0f});
    rotate(m_pose, m_head, {0.45f*pitch - 5.0f*aim + 3.0f*m_kick.value, 0.0f, 0.0f});

    const float speed = std::hypot(m_velocity.x, m_velocity.z);
    m_origin = input.position;
    m_origin.y -= m_swim*mix(1.30f, 1.06f, smooth(0.4f, 1.5f, speed));
    m_pose.local[0].rotation = turn_y(m_yaw);
    to_model(*m_skeleton, m_pose, m_world);
}

void Biped::place_legs() {
    m_shortfall[0] = m_shortfall[1] = 0.0f;
    const float ground = m_dead_time > 0.0f ? 1.0f - smooth(0.0f, 0.35f, m_dead_time) : 1.0f;
    const float weight = ground*(1.0f - m_air)*(1.0f - m_swim);
    if (weight <= 0.001f) return;

    Vector3 ankle[2];
    Quaternion foot_turn[2], toe_turn[2];
    float drop = 0.0f;
    for (int i = 0; i < 2; ++i) {
        const Foot& foot = m_gait.foot(i);
        const Quaternion level = QuaternionMultiply(turn_y(foot.yaw), QuaternionMultiply(turn_x(-foot.slope_pitch), turn_z(foot.slope_roll)));
        foot_turn[i] = QuaternionMultiply(level, turn_x(foot.pitch));
        toe_turn[i] = QuaternionMultiply(level, turn_x(foot.toe_pitch()));
        const Vector3 up = Vector3RotateByQuaternion({0.0f, m_ball_height, 0.0f}, toe_turn[i]);
        const Vector3 ball = Vector3Add(Vector3Subtract(foot.position, m_origin), up);
        ankle[i] = Vector3Add(ball, Vector3RotateByQuaternion(m_side[i].ankle_from_ball, foot_turn[i]));
        // O quadril desce até a perna de apoio alcançar o pé, que não sai do lugar.
        const Vector3 h = hip(i);
        const float reach = kLegReach*m_side[i].leg.length, flat = std::hypot(ankle[i].x - h.x, ankle[i].z - h.z);
        const float highest = ankle[i].y + std::sqrt(std::max(reach*reach - flat*flat, 0.0f));
        drop = std::max(drop, foot.load*(h.y - highest));
    }
    m_pose.local[m_pelvis].position.y -= weight*std::min(drop, 0.45f);
    to_model(*m_skeleton, m_pose, m_world);

    Pose legs = m_pose;
    Joint world[kMaxBones];
    std::copy(m_world, m_world + m_pose.count, world);
    for (int i = 0; i < 2; ++i) {
        const Side& side = m_side[i];
        const Foot& foot = m_gait.foot(i);
        const float out = i == 0 ? 6.0f : -6.0f;
        const Vector3 knee = heading(foot.yaw + 0.5f*angle_delta(foot.yaw, m_yaw) + out);
        const float missing = solve_limb(*m_skeleton, legs, world, side.leg, ankle[i], knee);
        if (foot.planted && weight > 0.99f) m_shortfall[i] = missing;
        set_rotation(*m_skeleton, legs, world, side.leg.end, QuaternionMultiply(foot_turn[i], side.foot_rest));
        set_rotation(*m_skeleton, legs, world, side.toe, QuaternionMultiply(toe_turn[i], side.toe_rest));
    }
    for (int i = 0; i < 2; ++i)
        for (int bone : {m_side[i].leg.upper, m_side[i].leg.lower, m_side[i].leg.end, m_side[i].toe})
            m_pose.local[bone].rotation = blend(m_pose.local[bone].rotation, legs.local[bone].rotation, weight);
    to_model(*m_skeleton, m_pose, m_world);
}

// Mãos na arma ou na ferramenta: ela vai para a linha do alvo e os braços vão atrás dela.
void Biped::hold(const BipedInput& input) {
    if (m_raised <= 0.001f) return;
    const Side &left = m_side[0], &right = m_side[1];
    const Vector3 up{0.0f, 1.0f, 0.0f};
    const Vector3 center = Vector3Scale(Vector3Add(m_world[left.arm.upper].position, m_world[right.arm.upper].position), 0.5f);
    const Vector3 target = Vector3Subtract(input.target, m_origin);

    // Com raised caindo o alvo já não vale: a arma desce apontando para onde o tronco olha.
    const Vector3 chest = Vector3RotateByQuaternion({0.0f, 0.0f, 1.0f}, m_world[m_chest].rotation);
    Vector3 aim = input.raised ? Vector3Normalize(Vector3Subtract(target, center)) : chest;
    if (Vector3DotProduct(aim, chest) < 0.1f) aim = Vector3Normalize(Vector3Add(aim, Vector3Scale(chest, 1.2f)));
    const Vector3 aside = Vector3Normalize(Vector3CrossProduct(aim, up));        // para a direita
    const Vector3 above = Vector3CrossProduct(aside, aim);

    const float forward = mix(0.43f, 0.30f, m_two_handed) - 0.10f*m_kick.value;
    Vector3 grip = Vector3Add(center, Vector3Scale(aim, forward));
    grip = Vector3Add(grip, Vector3Scale(above, mix(-0.03f, -0.24f, m_two_handed) + 0.03f*m_kick.value));
    grip = Vector3Add(grip, Vector3Scale(aside, mix(0.045f, 0.12f, m_two_handed)));
    if (input.raised) aim = Vector3Normalize(Vector3Subtract(target, grip));
    if (Vector3DotProduct(aim, chest) < 0.1f) aim = chest;
    aim = Vector3Normalize(Vector3Add(aim, Vector3Scale(above, mix(0.42f, 0.05f, m_two_handed)*m_kick.value)));

    Pose arms = m_pose;
    Joint world[kMaxBones];
    std::copy(m_world, m_world + m_pose.count, world);
    // Eixos da arma: Z no cano, Y para cima, X para a esquerda.
    Joint weapon{facing(Vector3CrossProduct(aside, aim), aim), grip};
    const Joint hand = weapon*inverse(m_grip);
    const Vector3 down_right = Vector3Subtract(Vector3Scale(aside, 0.55f), Vector3Add(up, Vector3Scale(aim, 0.25f)));
    solve_limb(*m_skeleton, arms, world, right.arm, hand.position, down_right);
    set_rotation(*m_skeleton, arms, world, right.arm.end, hand.rotation);
    share_twist(*m_skeleton, arms, world, right.arm, 0.45f);

    // Mão esquerda: fecha por cima da direita na pistola; segura por baixo, mais à frente, na ferramenta.
    const Vector3 wrist = Vector3Lerp({0.052f, -0.030f, -0.075f}, {0.075f, -0.075f, 0.195f}, m_two_handed);
    const Vector3 fingers = Vector3Lerp({-0.42f, -0.10f, 0.90f}, {-0.80f, 0.32f, 0.42f}, m_two_handed);
    const Vector3 palm = Vector3Lerp({-0.90f, 0.0f, -0.42f}, {-0.10f, 0.95f, 0.10f}, m_two_handed);
    const Vector3 down_left = Vector3Subtract(Vector3Scale(aside, -0.75f), Vector3Add(up, Vector3Scale(aim, 0.10f)));
    solve_limb(*m_skeleton, arms, world, left.arm, transform(weapon, wrist), down_left);
    set_rotation(*m_skeleton, arms, world, left.arm.end,
                 facing(Vector3RotateByQuaternion(fingers, weapon.rotation), Vector3RotateByQuaternion(palm, weapon.rotation)));
    share_twist(*m_skeleton, arms, world, left.arm, 0.45f);

    for (int i = 0; i < 2; ++i) {
        const Quaternion rest_fingers = m_skeleton->rest.local[m_side[i].fingers].rotation;
        const Quaternion rest_thumb = m_skeleton->rest.local[m_side[i].thumb].rotation;
        arms.local[m_side[i].fingers].rotation = QuaternionMultiply(rest_fingers, turn_x(i == 0 ? 58.0f : 76.0f));
        arms.local[m_side[i].thumb].rotation = QuaternionMultiply(rest_thumb, turn_x(26.0f));
    }
    blend(m_pose, arms, smooth(0.0f, 1.0f, m_raised), m_arms);
    to_model(*m_skeleton, m_pose, m_world);
}

}  // namespace anim
