#include "creatures/body.h"

#include "creatures.h"
#include "raymath.h"

#include <algorithm>
#include <cmath>

namespace creatures {

using namespace anim;

namespace {

constexpr float kTau = 6.2831853f;
constexpr float kReach = 0.985f;            // perna nunca estica de todo

// O que muda de um corpo para outro alem do esqueleto.
struct Build {
    float stance, walk_speed, run_speed, walk_duty, run_duty, walk_lift, run_lift, settle;
    int settle_feet;
    float leg, max_climb, sole;             // sole: folga da planta para nao raspar
    float push_off;
    float slope;                            // quanto da encosta o tronco acompanha
    float sprawl;                           // quanto do passo o quadril faz, em pernas abertas de lado
    float bob, sway;                        // sobe e desce da marcha, em metros; balanco lateral, em graus
    float lean;                             // graus por m/s2
    float bank;                             // graus por grau/s de curva
    float stiffness;                        // Hz das molas do corpo: leve responde rapido, pesado demora
    float look_yaw, look_pitch;             // ate' onde a cabeca vira, em graus
    float drop;                             // quanto o quadril pode descer para o pe' alcancar o chao
};

const Build kBuild[kAllEnemyTypes] = {
    // passo  anda  corre  apoio       erguer       acerto   perna  degrau sola  ponta encosta abre  sobe   balanco inclina curva  Hz    cabeca      desce
    {0.30f, 1.6f, 4.6f, 0.62f, 0.36f, 0.050f, 0.085f, 0.13f, 3, 0.416f, 1.8f, 0.03f, 0.0f, 1.00f, 0.60f, 0.010f, 2.5f, 0.35f, 0.020f, 7.0f, 34.0f, 22.0f, 0.10f},
    {0.64f, 1.3f, 3.6f, 0.62f, 0.44f, 0.120f, 0.220f, 0.26f, 1, 0.92f, 1.0f, 0.08f, 0.55f, 0.20f, 0.00f, 0.030f, 2.2f, 0.90f, 0.045f, 4.2f, 62.0f, 34.0f, 0.38f},
    {0.62f, 0.8f, 4.5f, 0.74f, 0.42f, 0.100f, 0.190f, 0.42f, 1, 1.00f, 0.9f, 0.10f, 0.30f, 0.85f, 0.00f, 0.024f, 2.0f, 0.55f, 0.040f, 2.4f, 26.0f, 16.0f, 0.32f},
    {1.00f, 1.6f, 6.5f, 0.66f, 0.38f, 0.170f, 0.330f, 0.34f, 2, 1.60f, 1.2f, 0.12f, 0.60f, 0.80f, 0.00f, 0.045f, 2.2f, 0.70f, 0.050f, 3.0f, 55.0f, 34.0f, 0.60f},
    {2.60f, 2.0f, 6.0f, 0.78f, 0.52f, 0.900f, 1.300f, 0.95f, 1, 7.75f, 3.0f, 0.30f, 0.00f, 0.35f, 0.45f, 0.120f, 1.6f, 0.80f, 0.030f, 1.1f, 40.0f, 30.0f, 1.60f},
};

float smooth(float edge0, float edge1, float x) {
    const float t = std::clamp((x - edge0)/(edge1 - edge0), 0.0f, 1.0f);
    return t*t*(3.0f - 2.0f*t);
}
float mix(float a, float b, float t) { return a + (b - a)*t; }
Quaternion turn_x(float degrees) { return QuaternionFromAxisAngle({1, 0, 0}, degrees*DEG2RAD); }
Quaternion turn_y(float degrees) { return QuaternionFromAxisAngle({0, 1, 0}, degrees*DEG2RAD); }
Quaternion turn_z(float degrees) { return QuaternionFromAxisAngle({0, 0, 1}, degrees*DEG2RAD); }
Vector3 heading(float yaw) { return {std::sin(yaw*DEG2RAD), 0.0f, std::cos(yaw*DEG2RAD)}; }

GaitSpec make_gait(const Rig& rig, const Build& build, int type) {
    GaitSpec spec;
    spec.feet = (int)std::min<size_t>(rig.legs.size(), kMaxFeet);
    for (int i = 0; i < spec.feet; ++i) spec.home[i] = rig.legs[(size_t)i].contact;
    if (spec.feet == 6) {               // tripe': 0, 3 e 4 contra 1, 2 e 5
        const float tripod[] = {0.0f, 0.5f, 0.5f, 0.0f, 0.0f, 0.5f};
        std::copy(tripod, tripod + 6, spec.offset);
    } else if (spec.feet == 4) {        // traseira esquerda, dianteira esquerda, e o outro lado
        const float walk[] = {0.75f, 0.25f, 0.0f, 0.5f};
        std::copy(walk, walk + 4, spec.offset);
        // O Guardiao nunca trota: corre no mesmo compasso, so' que mais depressa.
        if (type != (int)EnemyType::Guardian) spec.run_shift[0] = spec.run_shift[1] = -0.25f;
    } else {
        spec.offset[1] = 0.5f;
    }
    spec.heel = spec.toe = build.sole;
    spec.leg = build.leg;
    spec.max_climb = build.max_climb;
    spec.heel_strike = 0.0f;
    spec.push_off = build.push_off;
    spec.stance = build.stance;
    spec.walk_speed = build.walk_speed;
    spec.run_speed = build.run_speed;
    spec.walk_duty = build.walk_duty;
    spec.run_duty = build.run_duty;
    spec.walk_lift = build.walk_lift;
    spec.run_lift = build.run_lift;
    spec.settle = build.settle;
    spec.settle_feet = build.settle_feet;
    return spec;
}

}  // namespace

void Body::reset(EnemyType type) {
    *this = Body{};
    m_type = (int)type;
    m_rig = &rig_of(type);
    if (m_rig->ready) m_gait.setup(make_gait(*m_rig, kBuild[m_type], m_type));
}

Joint Body::at(const Socket* socket) const {
    Joint joint = m_world[socket->bone]*socket->offset;
    joint.position = Vector3Add(joint.position, m_origin);
    return joint;
}

void Body::hurt(Vector3 direction, float strength, int bone) {
    if (!m_rig || !m_rig->ready) return;
    const Vector3 front = heading(m_yaw);
    const float along = direction.x*front.x + direction.z*front.z, side = direction.x*front.z - direction.z*front.x;
    m_hurt_pitch.velocity -= 260.0f*strength*along;
    m_hurt_roll.velocity -= 260.0f*strength*side;
    if (bone < 0) return;
    if (bone == m_rig->head || bone == m_rig->neck || bone == m_rig->neck1 || bone == m_rig->jaw_l || bone == m_rig->jaw_r)
        m_head_snap.velocity += 900.0f*strength;
    for (size_t i = 0; i < m_rig->legs.size(); ++i) {
        const RigLeg& leg = m_rig->legs[i];
        if (bone == leg.hip || bone == leg.foot || bone == leg.toe || bone == leg.limb.upper || bone == leg.limb.lower)
            m_leg_give[i].velocity += 6.0f*strength;        // a perna atingida cede
    }
}

void Body::jaws(float open, float drop) {
    if (m_rig->jaw_l >= 0) flex(m_rig->jaw_l, -drop, 0.0f, open);
    if (m_rig->jaw_r >= 0) flex(m_rig->jaw_r, -drop, 0.0f, -open);
}

void Body::update(float dt, const BodyInput& input) {
    m_landed = 0;
    if (!m_rig || !m_rig->ready || dt <= 0.0f) return;
    if (input.dead) {
        fall(dt, input);
        return;
    }
    m_time += dt;
    walk(dt, input);
    compose(dt, input);
    m_posed = true;
}

void Body::walk(float dt, const BodyInput& input) {
    const Build& build = kBuild[m_type];
    const bool airborne = input.hop > 0.02f;
    if (m_fresh || Vector3Distance(m_last, input.position) > 2.0f + 14.0f*dt) {
        m_gait.reset(input.position, input.yaw, input.ground);
        m_last = input.position;
        m_yaw = input.yaw;
        m_velocity = {};
        m_fresh = false;
    }
    const Vector3 velocity = Vector3Scale(Vector3Subtract(input.position, m_last), 1.0f/dt);
    const Vector3 front = heading(input.yaw);
    const float before = m_velocity.x*front.x + m_velocity.z*front.z;
    m_velocity = Vector3Lerp(m_velocity, velocity, ease_rate(0.05f, dt));
    const float now = m_velocity.x*front.x + m_velocity.z*front.z;
    m_accel = approach_value(m_accel, std::clamp((now - before)/dt, -30.0f, 30.0f), 0.06f, dt);
    m_turn = approach_value(m_turn, std::clamp(angle_delta(m_yaw, input.yaw)/dt, -400.0f, 400.0f), 0.08f, dt);
    m_yaw = input.yaw;
    m_last = input.position;

    const bool was_airborne = m_air > 0.5f;
    m_air = airborne ? std::min(m_air + dt/0.06f, 1.0f) : std::max(m_air - dt/0.10f, 0.0f);
    if (airborne || (was_airborne && !airborne)) {
        // No salto os pes vao com o corpo; no pouso ja' nascem no lugar certo.
        m_gait.reset(input.position, input.yaw, input.ground);
        if (!airborne) m_press.velocity -= 1.6f*build.leg;
        return;
    }
    bool planted[kMaxFeet];
    for (int i = 0; i < m_gait.spec().feet; ++i) planted[i] = m_gait.foot(i).planted;
    m_gait.update(dt, input.position, input.yaw, input.ground);
    for (int i = 0; i < m_gait.spec().feet; ++i)
        if (!planted[i] && m_gait.foot(i).planted) m_landed |= 1 << i;
    if (m_landed && m_type >= (int)EnemyType::Brute) m_press.velocity -= 0.10f*build.leg*(0.6f + m_gait.run());
}

void Body::compose(float dt, const BodyInput& input) {
    const Build& build = kBuild[m_type];
    const float hz = build.stiffness;

    // Preparar recolhe o corpo, bater solta, recompor volta ao normal.
    const float antic = input.wind > 0.0f ? smooth(0.0f, 0.75f, input.wind) : 0.0f;
    const float blow = input.hit > 0.0f ? 1.0f : (input.rest > 0.0f ? 1.0f - smooth(0.0f, 0.85f, input.rest) : 0.0f);
    m_antic = approach_value(m_antic, antic, antic > m_antic ? 0.035f : 0.030f, dt);
    m_blow = approach_value(m_blow, blow, blow > m_blow ? 0.022f : 0.050f, dt);
    m_alert = approach_value(m_alert, input.alert, 0.22f, dt);
    m_guard = approach_value(m_guard, input.guard, 0.18f, dt);
    m_open = approach_value(m_open, input.open, 0.20f, dt);

    // Plano do chao sob as patas.
    const float s = std::sin(m_yaw*DEG2RAD), c = std::cos(m_yaw*DEG2RAD);
    float mean = 0.0f, along = 0.0f, across = 0.0f, zz = 0.001f, xx = 0.001f;
    const int feet = m_gait.spec().feet;
    for (int i = 0; i < feet; ++i) {
        const Vector3 home = m_gait.spec().home[i];
        const float h = input.ground(input.position.x + home.x*c + home.z*s, input.position.z - home.x*s + home.z*c);
        const float rise = std::clamp(h - input.position.y, -build.max_climb, build.max_climb);
        mean += rise/(float)feet;
        along += rise*home.z;
        across += rise*home.x;
        zz += home.z*home.z;
        xx += home.x*home.x;
    }
    const float grounded = 1.0f - m_air;
    m_lift.update(grounded*mean, 1.3f*hz, 0.9f, dt);
    m_slope.update(build.slope*std::clamp(std::atan(along/zz)*RAD2DEG, -48.0f, 48.0f), hz, 0.9f, dt);
    m_bank.update(build.slope*std::clamp(std::atan(across/xx)*RAD2DEG, -40.0f, 40.0f), hz, 0.9f, dt);
    m_lean.update(std::clamp(build.lean*m_accel, -10.0f, 10.0f), hz, 0.7f, dt);
    m_press.update(0.0f, 1.2f*hz, 0.55f, dt);
    m_hurt_pitch.update(0.0f, 1.1f*hz, 0.45f, dt);
    m_hurt_roll.update(0.0f, 1.1f*hz, 0.45f, dt);
    m_head_snap.update(0.0f, 1.6f*hz, 0.5f, dt);
    m_tail.update(std::clamp(-0.12f*m_turn, -26.0f, 26.0f), 0.6f*hz, 0.5f, dt);
    for (int i = 0; i < feet; ++i) m_leg_give[i].update(0.0f, 1.4f*hz, 0.6f, dt);

    m_pose = m_rig->skeleton.rest;
    m_pitch = m_roll = m_twist = 0.0f;
    m_shift = {};
    switch ((EnemyType)m_type) {
        case EnemyType::Crawler:  pose_crawler(input); break;
        case EnemyType::Stalker:  pose_stalker(input); break;
        case EnemyType::Brute:    pose_brute(input); break;
        case EnemyType::Alpha:    pose_alpha(input); break;
        case EnemyType::Guardian: pose_guardian(input); break;
    }
    // Rabo: atrasa na curva e ondula com o passo.
    const float wave = kTau*m_gait.phase();
    for (size_t i = 0; i < m_rig->tail.size(); ++i) {
        const float swing = m_gait.moving()*(3.5f + 1.5f*(float)i)*std::sin(wave - 0.9f*(float)i);
        flex(m_rig->tail[i], 1.2f*std::sin(1.3f*m_time - 0.7f*(float)i), 0.0f, m_tail.value/(float)m_rig->tail.size() + swing);
    }
    place(input);

    // A cabeca procura o alvo por conta propria, no limite do pescoco.
    float yaw = 0.0f, pitch = 0.0f;
    if (input.looking) {
        const Vector3 from = Vector3Add(m_world[m_rig->head].position, m_origin), way = Vector3Subtract(input.look, from);
        const float flat = std::hypot(way.x, way.z);
        if (flat > 0.15f) yaw = angle_delta(m_yaw, std::atan2(way.x, way.z)*RAD2DEG);
        pitch = std::atan2(way.y, std::max(flat, 0.3f))*RAD2DEG - m_slope.value;
        if (std::fabs(yaw) > 125.0f) yaw = 0.0f;            // atras dele: nao torce o pescoco
    }
    const float free = 1.0f - 0.6f*std::max(m_antic, m_blow);
    m_head_yaw.update(free*std::clamp(yaw, -build.look_yaw, build.look_yaw), 0.55f*hz, 0.9f, dt);
    m_head_pitch.update(free*std::clamp(pitch, -build.look_pitch, build.look_pitch), 0.55f*hz, 0.9f, dt);
    const Vector3 right = Vector3RotateByQuaternion({1.0f, 0.0f, 0.0f}, m_pose.local[m_rig->root].rotation);
    const int joints[] = {m_rig->neck, m_rig->neck1, m_rig->head};
    const float share = m_rig->neck1 >= 0 ? 0.34f : 0.5f;
    for (int bone : joints) {
        if (bone < 0) continue;
        const Quaternion turn = QuaternionMultiply(turn_y(share*m_head_yaw.value),
                                                   QuaternionFromAxisAngle(right, share*(m_head_snap.value - m_head_pitch.value)*DEG2RAD));
        set_rotation(m_rig->skeleton, m_pose, m_world, bone, QuaternionMultiply(turn, m_world[bone].rotation));
    }
    place_legs(input);
}

// ---- Poses. Os angulos partem das poses aprovadas em tools/characters/vistas. ----

void Body::pose_crawler(const BodyInput& input) {
    const Rig& rig = *m_rig;
    const float moving = m_gait.moving(), run = m_gait.run(), wave = std::sin(kTau*m_gait.phase());
    const float breath = std::sin(3.1f*m_time), a = m_antic, b = m_blow;
    flex(rig.spine0, 0.7f*breath, 0.0f, moving*(2.5f + 3.0f*run)*wave);
    flex(rig.head, -1.5f*moving, 0.0f, -moving*(2.0f + 2.0f*run)*wave);
    jaws(5.0f + 2.0f*breath + 7.0f*m_alert*(0.6f + 0.4f*std::sin(9.0f*m_time)));
    const float fan = 3.0f + 8.0f*m_alert + 12.0f*a;
    for (const char* name : {"fan_l", "fan_r"})
        if (rig.bone(name) >= 0) flex(rig.bone(name), fan);

    if (input.act == Act::Rush || input.act == Act::Strike) {
        const float full = input.act == Act::Rush ? 1.0f : 0.6f;
        // Agacha atras e ergue a frente; no bote estica-se todo.
        m_shift.y -= full*0.045f*a;
        m_shift.z -= full*0.075f*a;
        m_pitch += full*(-17.0f*a + 9.0f*b*(1.0f - m_air) - 6.0f*b*m_air);
        flex(rig.neck, full*(-9.0f*a + 6.0f*b));
        jaws(full*(36.0f*a + 30.0f*b*(input.hit < 0.5f ? 1.0f : 0.0f)));
        if (rig.tail.size() > 1) {
            flex(rig.tail[0], full*(-16.0f*a + 10.0f*b));
            flex(rig.tail[1], full*(30.0f*a - 14.0f*b));
        }
    }
    m_shift.y -= 0.03f*m_guard;
}

void Body::pose_stalker(const BodyInput& input) {
    const Rig& rig = *m_rig;
    const float moving = m_gait.moving(), run = m_gait.run(), still = 1.0f - moving;
    const float cycle = std::cos(kTau*m_gait.phase()), breath = std::sin(1.7f*m_time), a = m_antic, b = m_blow;
    // Passada longa e baixa: o tronco cai para a frente e torce contra as pernas.
    flex(rig.pelvis, moving*(4.0f + 7.0f*run) + 12.0f*m_guard, -moving*6.0f*cycle);
    flex(rig.spine0, 1.2f*breath + moving*(4.0f + 4.0f*run) + 9.0f*m_guard, moving*6.0f*cycle);
    flex(rig.spine1, 0.8f*breath + moving*2.0f, moving*6.0f*cycle + still*5.0f*std::sin(0.47f*m_time));
    flex(rig.neck, -moving*(6.0f + 6.0f*run) - 13.0f*m_guard, -moving*4.0f*cycle);
    flex(rig.head, -3.0f*moving, still*(1.0f - m_alert)*16.0f*std::sin(0.61f*m_time));
    m_shift.y -= 0.05f*moving*(0.4f + run) + 0.34f*m_guard;
    jaws(2.0f*m_alert);

    for (int side = 0; side < 2; ++side) {
        const float out = side == 0 ? 1.0f : -1.0f;         // esquerda: abrir e' Z negativo
        const char* const names[2][3] = {{"arm_upper_l", "arm_lower_l", "blade_l"}, {"arm_upper_r", "arm_lower_r", "blade_r"}};
        const int upper = rig.bone(names[side][0]), lower = rig.bone(names[side][1]), blade = rig.bone(names[side][2]);
        if (upper < 0 || lower < 0 || blade < 0) continue;
        flex(upper, moving*(10.0f + 6.0f*run)*out*cycle + 2.0f*breath, 0.0f, -out*(4.0f + 6.0f*m_alert));
        flex(lower, 6.0f*run + 8.0f*m_alert);
        if (input.act == Act::Shoot) {
            flex(upper, 0.0f, 0.0f, -out*46.0f*std::max(a, 0.8f*b));
            flex(lower, 14.0f*std::max(a, b));
            flex(blade, 34.0f*std::max(a, b));
        } else if (input.act == Act::Strike) {
            // Arma as laminas para tras e cruza na frente.
            flex(upper, 34.0f*a - 62.0f*b, 0.0f, -out*(52.0f*a - 14.0f*b));
            flex(lower, 26.0f*a + 10.0f*b);
            flex(blade, 10.0f*a + 46.0f*b);
        }
    }
    if (input.act == Act::Shoot) {
        flex(rig.pelvis, 10.0f*a - 5.0f*b);
        flex(rig.spine0, 6.0f*a - 5.0f*b);
        flex(rig.neck, -10.0f*a - 9.0f*b);
        jaws(30.0f*std::max(a, input.hit > 0.0f ? 1.0f : 0.7f*b));
    } else if (input.act == Act::Strike) {
        flex(rig.pelvis, -5.0f*a + 15.0f*b);
        flex(rig.spine0, -6.0f*a + 9.0f*b);
        m_shift.z += -0.10f*a + 0.22f*b;
        jaws(14.0f*std::max(a, b));
    }
}

void Body::pose_brute(const BodyInput& input) {
    const Rig& rig = *m_rig;
    const float moving = m_gait.moving(), run = m_gait.run(), cycle = std::cos(kTau*m_gait.phase());
    const float a = m_antic, b = m_blow;
    // Cansado depois do ariete: arfa, e a guarda baixa.
    const float tired = input.act == Act::Rush && input.rest > 0.0f ? 1.0f - smooth(0.7f, 1.0f, input.rest) : 0.0f;
    const float breath = std::sin((1.3f + 2.4f*tired)*m_time);
    flex(rig.spine0, (0.7f + 1.6f*tired)*breath, 0.0f, moving*3.0f*cycle);
    flex(rig.spine1, -moving*1.5f, 0.0f, moving*3.0f*cycle);
    flex(rig.neck, -3.0f*m_guard, 0.0f, -moving*2.0f*cycle);
    flex(rig.head, moving*(2.0f + 3.0f*run)*std::cos(2.0f*kTau*m_gait.phase()) - 9.0f*tired + 2.0f*tired*breath, 0.0f, -moving*3.0f*cycle);
    jaws(3.0f + 9.0f*tired*(0.5f + 0.5f*breath) + 4.0f*m_alert);
    m_shift.y -= 0.05f*m_guard + 0.04f*tired;
    m_pitch += 1.5f*m_guard;
    const int gland = rig.bone("gland");
    if (gland >= 0) flex(gland, -2.0f*breath);

    if (input.act == Act::Rush) {
        m_shift.z -= 0.20f*a;
        m_shift.y -= 0.12f*a + 0.05f*b*(1.0f - tired);
        m_pitch += 4.0f*a + 5.0f*b*(1.0f - tired);
        flex(rig.neck, -7.0f*a - 6.0f*b*(1.0f - tired));
        flex(rig.head, -6.0f*a + 3.0f*b);
    } else if (input.act == Act::Strike) {
        m_shift.z += -0.24f*a + 0.36f*b;
        m_shift.y -= 0.08f*a;
        m_pitch += -5.0f*a + 7.0f*b;
        flex(rig.neck, -7.0f*a + 9.0f*b);
        flex(rig.head, -8.0f*a + 13.0f*b);
        jaws(16.0f*a);
    } else if (input.act == Act::Shoot) {
        flex(rig.spine0, -3.0f*a);
        flex(rig.spine1, -5.0f*a);
        flex(rig.neck, -4.0f*a);
        flex(rig.head, 8.0f*a);
        m_shift.y -= 0.07f*a + 0.10f*b;
        m_shift.z -= 0.12f*b;
        jaws(26.0f*std::max(a, 0.6f*b));
        if (gland >= 0) {
            const float strain = a*std::sin(26.0f*m_time);
            flex(gland, -14.0f*a + 10.0f*b + 1.5f*strain);
        }
    }
}

void Body::pose_alpha(const BodyInput& input) {
    const Rig& rig = *m_rig;
    const float moving = m_gait.moving(), run = m_gait.run(), cycle = std::cos(kTau*m_gait.phase());
    const float breath = std::sin(1.5f*m_time), a = m_antic, b = m_blow;
    // Correndo, a coluna abre e fecha a cada passada.
    const float gallop = moving*run*7.0f*std::sin(kTau*m_gait.phase() + 0.6f);
    flex(rig.spine0, 0.9f*breath + gallop, 0.0f, moving*2.5f*cycle);
    flex(rig.spine1, -gallop, 0.0f, moving*3.0f*cycle);
    flex(rig.neck, -8.0f*moving - 6.0f*m_alert, 0.0f, -moving*2.0f*cycle);
    if (rig.neck1 >= 0) flex(rig.neck1, 2.0f*moving + 5.0f*m_alert, 0.0f, -moving*2.0f*cycle);
    flex(rig.head, 5.0f*moving + 2.0f*m_alert, 0.0f, -moving*2.0f*cycle);
    jaws(2.0f + 7.0f*m_alert, 4.0f*m_alert);
    m_shift.y -= 0.05f*m_alert + 0.06f*run*moving;

    if (input.act == Act::Rush) {
        m_shift.y -= 0.32f*a;
        m_shift.z -= 0.34f*a;
        m_pitch += 3.0f*a - 3.0f*b;
        flex(rig.neck, -8.0f*a - 6.0f*b);
        if (rig.neck1 >= 0) flex(rig.neck1, 10.0f*a + 4.0f*b);
        flex(rig.head, 12.0f*a + 8.0f*b);
        jaws(18.0f*std::max(a, input.hit > 0.0f ? 1.0f : 0.0f), 26.0f*std::max(a, input.hit > 0.0f ? 1.0f : 0.0f));
    } else if (input.act == Act::Strike) {
        m_shift.z += -0.22f*a + 0.34f*b;
        m_pitch += -5.0f*a + 6.0f*b;
        flex(rig.neck, 14.0f*a - 15.0f*b);
        if (rig.neck1 >= 0) flex(rig.neck1, -8.0f*a + 6.0f*b);
        flex(rig.head, -6.0f*a + 10.0f*b);
        jaws(18.0f*a, 24.0f*a);
    } else if (input.act == Act::Howl) {
        const float up = std::max(a, b), shake = b*std::sin(21.0f*m_time);
        m_shift.y -= 0.10f*up;
        m_pitch -= 7.0f*up;
        flex(rig.neck, 24.0f*up);
        if (rig.neck1 >= 0) flex(rig.neck1, 16.0f*up);
        flex(rig.head, 14.0f*up + 1.2f*shake);
        jaws(17.0f*b, 22.0f*b);
    }
}

void Body::pose_guardian(const BodyInput& input) {
    const Rig& rig = *m_rig;
    const float moving = m_gait.moving(), cycle = std::cos(kTau*m_gait.phase()), breath = std::sin(0.8f*m_time);
    const float a = m_antic, b = m_blow;
    flex(rig.spine0, 0.6f*breath);
    flex(rig.spine1, 0.6f*breath, 0.0f, moving*2.0f*cycle);
    flex(rig.neck, 1.5f*breath + 2.0f*moving, 0.0f, -moving*2.0f*cycle);
    flex(rig.head, -4.0f*moving, 0.0f, -moving*4.0f*cycle);
    jaws(5.0f + 3.0f*breath);

    float open = m_open;
    if (input.act == Act::Stomp) {
        const float out = input.side == 0 ? 1.0f : -1.0f;
        m_shift.z -= 0.35f*a;
        m_shift.x -= out*0.55f*a;               // o peso passa para o outro lado
        m_roll -= out*4.0f*a;
        m_pitch += -5.0f*a + 5.0f*b;
        m_shift.y += 0.20f*a - 0.35f*b;
        flex(rig.neck, -8.0f*a + 4.0f*b);
        flex(rig.head, -10.0f*a);
        jaws(26.0f*a);
        open = std::max(open, 0.25f*a);
    } else if (input.act == Act::Sweep) {
        const float out = input.side == 0 ? 1.0f : -1.0f;
        m_twist += out*(26.0f*a - 40.0f*b);
        flex(rig.neck, 0.0f, 0.0f, -out*(14.0f*a - 18.0f*b));
        for (int bone : rig.tail) flex(bone, -9.0f*b, 0.0f, out*(26.0f*a - 46.0f*b));
    } else if (input.act == Act::Beam) {
        const float up = std::max(a, b);
        flex(rig.neck, 12.0f*up);
        flex(rig.head, 8.0f*up);
        jaws(12.0f*up);
        m_shift.y -= 0.35f*a;
        m_pitch += 5.0f*b + 0.5f*b*std::sin(31.0f*m_time);
    } else if (input.act == Act::Howl) {
        const float up = std::max(a, b);
        m_pitch -= 5.0f*up;
        flex(rig.neck, 20.0f*up);
        flex(rig.head, 16.0f*up + 1.0f*b*std::sin(17.0f*m_time));
        jaws(30.0f*b);
    } else if (input.act == Act::Rush) {
        m_shift.z -= 0.8f*a;
        m_shift.y -= 0.55f*a;
        m_pitch += 3.0f*a + 4.0f*b;
        flex(rig.neck, -14.0f*std::max(a, b));
        flex(rig.head, -6.0f*std::max(a, b));
        jaws(24.0f*a);
    } else if (input.act == Act::Strike) {
        m_shift.z += -0.5f*a + 0.9f*b;
        flex(rig.neck, 10.0f*a - 22.0f*b);
        flex(rig.head, 4.0f*a - 8.0f*b);
        jaws(30.0f*a);
    }
    const char* const petals[] = {"petal0", "petal1", "petal2", "petal3"};
    for (int i = 0; i < 4; ++i)
        if (rig.bone(petals[i]) >= 0) flex(rig.bone(petals[i]), 110.0f*open + 1.5f*open*std::sin(5.0f*m_time + (float)i));
    const char* const plates[] = {"plate0", "plate1", "plate2", "plate3", "plate4", "plate5"};
    for (int i = 0; i < 6; ++i)
        if ((input.lost_plates >> i & 1u) && rig.bone(plates[i]) >= 0) m_pose.local[rig.bone(plates[i])].position.y += 300.0f;
}

void Body::place(const BodyInput& input) {
    const Build& build = kBuild[m_type];
    const float moving = m_gait.moving(), run = m_gait.run(), grounded = 1.0f - m_air;
    const int feet = m_gait.spec().feet;
    // Duas pernas: mais alto sobre a perna de apoio andando, mais baixo correndo. As demais ondulam.
    const float middle = kTau*(m_gait.phase() - 0.5f*m_gait.duty());
    m_shift.y += grounded*moving*build.bob*(feet == 2 ? mix(0.6f, -1.0f, run) : mix(0.5f, 1.0f, run))*std::cos(2.0f*middle);
    m_roll += grounded*moving*build.sway*(1.0f - 0.4f*run)*std::cos(middle);
    m_roll -= build.bank*m_turn*(0.4f + 0.6f*moving);
    m_pitch += m_lean.value + m_hurt_pitch.value;
    m_roll += m_hurt_roll.value;
    m_shift.y += m_press.value;

    Joint& root = m_pose.local[m_rig->root];
    root.rotation = QuaternionMultiply(turn_y(m_yaw), QuaternionMultiply(turn_x(-m_slope.value), turn_z(m_bank.value)));
    root.position.y += m_lift.value + input.hop;
    // Inclinado com a encosta, o tronco continua por cima das patas: sem isto as de tras nao alcancam na descida.
    const Vector3 up = Vector3RotateByQuaternion({0.0f, 1.0f, 0.0f}, root.rotation);
    root.position.x -= 0.8f*m_rig->hips*up.x;
    root.position.z -= 0.8f*m_rig->hips*up.z;
    Joint& pelvis = m_pose.local[m_rig->pelvis];
    pelvis.position = Vector3Add(pelvis.position, m_shift);
    const Quaternion whole = QuaternionMultiply(turn_y(m_twist), QuaternionMultiply(turn_x(m_pitch), turn_z(m_roll)));
    pelvis.rotation = QuaternionNormalize(QuaternionMultiply(whole, pelvis.rotation));

    m_origin = input.position;
    m_origin.y -= input.buried*1.15f*m_rig->height;
    to_model(m_rig->skeleton, m_pose, m_world);
}

void Body::place_legs(const BodyInput& input) {
    const Build& build = kBuild[m_type];
    const Skeleton& skeleton = m_rig->skeleton;
    const Quaternion root = m_pose.local[m_rig->root].rotation;
    const int feet = m_gait.spec().feet;
    const bool enemy_type_lifts = input.act == Act::Stomp || input.act == Act::Strike || input.act == Act::Rush;
    std::fill(m_shortfall, m_shortfall + kMaxFeet, 0.0f);

    // Pose das pernas no ar: recolhidas no salto.
    if (m_air > 0.0f && m_type == (int)EnemyType::Crawler)
        for (int i = 0; i < feet; ++i) {
            const RigLeg& leg = m_rig->legs[(size_t)i];
            const float front = i < 2 ? 1.0f : (i < 4 ? 0.2f : -0.7f);
            flex(leg.hip, 0.0f, 0.0f, (i % 2 == 0 ? -1.0f : 1.0f)*24.0f*front);
            flex(leg.limb.upper, 26.0f);
            flex(leg.limb.lower, 30.0f*front);
        }
    if (m_air > 0.0f) to_model(skeleton, m_pose, m_world);
    const float weight = 1.0f - m_air;
    if (weight <= 0.001f) return;

    Pose legs = m_pose;
    Joint world[kMaxBones];
    std::copy(m_world, m_world + m_pose.count, world);
    Vector3 ankle[kMaxFeet];
    Quaternion sole[kMaxFeet], toes[kMaxFeet];
    float loads[kMaxFeet], drop = 0.0f;
    for (int i = 0; i < feet; ++i) {
        const RigLeg& leg = m_rig->legs[(size_t)i];
        const Foot& foot = m_gait.foot(i);
        Vector3 at = Vector3Subtract(foot.position, m_origin);
        float load = foot.load, lifted = 0.0f;
        // Pata que o golpe tira do chao: a do pisao, a garra do Alfa, as da frente do Rastejador.
        if (enemy_type_lifts && i < 2) {
            Vector3 up{};
            if (m_type == (int)EnemyType::Guardian && input.act == Act::Stomp && i == input.side) {
                const Vector3 target = Vector3Subtract(input.target, m_origin);
                const float down = input.hit > 0.0f || input.rest > 0.0f ? smooth(0.0f, 0.45f, input.hit > 0.0f ? input.hit : 1.0f) : 0.0f;
                const float raise = input.wind > 0.0f ? m_antic : 1.0f - down;
                const float there = input.wind > 0.0f ? 0.5f*m_antic : mix(0.5f, 1.0f, down);
                const float back = input.rest > 0.0f ? smooth(0.55f, 1.0f, input.rest) : 0.0f;
                at = Vector3Lerp(at, target, there*(1.0f - back));
                at.y += 3.3f*raise + 1.2f*std::sin(PI*back);
                lifted = std::max(raise, back > 0.0f && back < 1.0f ? 1.0f : 0.0f);
            } else if (m_type == (int)EnemyType::Alpha && input.act == Act::Strike && i == input.side) {
                up = {0.0f, 0.62f*m_antic + 0.30f*m_blow*(input.hit > 0.0f ? 1.0f : 0.0f), 0.25f*m_antic + 0.75f*(input.hit > 0.0f ? m_blow : 0.0f)};
                lifted = std::max(m_antic, input.hit > 0.0f ? m_blow : 0.0f);
            } else if (m_type == (int)EnemyType::Crawler) {
                up = {0.0f, 0.15f*m_antic, 0.09f*m_antic};
                lifted = m_antic;
            }
            at = Vector3Add(at, Vector3RotateByQuaternion(up, turn_y(m_yaw)));
        }
        load *= 1.0f - lifted;
        loads[i] = load;

        // Perna aberta de lado: o quadril gira com o passo.
        float sweep = 0.0f;
        if (build.sprawl > 0.0f) {
            const Vector3 h = world[leg.hip].position;
            const Vector3 rest_way = Vector3Subtract(leg.contact, m_rig->rest[leg.hip].position);
            const float want = std::atan2(at.x - h.x, at.z - h.z)*RAD2DEG, rest = m_yaw + std::atan2(rest_way.x, rest_way.z)*RAD2DEG;
            sweep = std::clamp(angle_delta(rest, want), -45.0f, 45.0f);
            set_rotation(skeleton, legs, world, leg.hip, QuaternionMultiply(turn_y(build.sprawl*sweep), world[leg.hip].rotation));
        }
        const float yaw = build.sprawl > 0.0f ? m_yaw + 0.8f*sweep : foot.yaw;
        const Quaternion level = QuaternionMultiply(turn_y(yaw), QuaternionMultiply(turn_x(-foot.slope_pitch), turn_z(foot.slope_roll)));
        sole[i] = QuaternionMultiply(level, turn_x(foot.pitch + 24.0f*lifted*(leg.toe >= 0 ? 1.0f : 0.0f)));
        toes[i] = QuaternionMultiply(level, turn_x(foot.toe_pitch() + 10.0f*lifted));
        const Vector3 ball = leg.toe >= 0 ? Vector3Add(at, Vector3RotateByQuaternion({0.0f, leg.ball, 0.0f}, toes[i])) : at;
        ankle[i] = Vector3Add(ball, Vector3RotateByQuaternion(leg.ankle, sole[i]));

        const Vector3 h = world[leg.limb.upper].position;
        const float reach = kReach*leg.limb.length, flat = std::hypot(ankle[i].x - h.x, ankle[i].z - h.z);
        const float highest = ankle[i].y + std::sqrt(std::max(reach*reach - flat*flat, 0.0f));
        drop = std::max(drop, load*(h.y - highest));
    }
    drop = weight*std::min(drop, build.drop);
    if (drop > 0.0f) {
        // So' desce: o ramo inteiro do quadril vai junto, sem refazer as contas dos ossos.
        const Vector3 down = Vector3RotateByQuaternion({0.0f, -drop, 0.0f}, QuaternionInvert(root));
        legs.local[m_rig->pelvis].position = Vector3Add(legs.local[m_rig->pelvis].position, down);
        m_pose.local[m_rig->pelvis].position = legs.local[m_rig->pelvis].position;
        to_model(skeleton, legs, world);
    }
    for (int i = 0; i < feet; ++i) {
        const RigLeg& leg = m_rig->legs[(size_t)i];
        const Vector3 pole = Vector3RotateByQuaternion(leg.pole, root);
        // Perna atingida: cede um instante, sem o pe' sair do lugar.
        const float missing = solve_limb(skeleton, legs, world, leg.limb, ankle[i], pole);
        if (loads[i] > 0.0f && m_gait.foot(i).planted && weight > 0.99f) m_shortfall[i] = missing;
        set_rotation(skeleton, legs, world, leg.foot, QuaternionMultiply(sole[i], m_rig->rest[leg.foot].rotation));
        if (leg.toe >= 0) set_rotation(skeleton, legs, world, leg.toe, QuaternionMultiply(toes[i], m_rig->rest[leg.toe].rotation));
    }
    if (weight > 0.999f) {
        m_pose = legs;
        std::copy(world, world + m_pose.count, m_world);
    } else {
        for (const RigLeg& leg : m_rig->legs)
            for (int bone : {leg.hip, leg.limb.upper, leg.limb.lower, leg.foot, leg.toe})
                if (bone >= 0) m_pose.local[bone].rotation = blend(m_pose.local[bone].rotation, legs.local[bone].rotation, weight);
        to_model(skeleton, m_pose, m_world);
    }
}

// Morte: os musculos soltam, o corpo tomba para o lado do golpe e assenta no relevo pelos pontos extremos da
// pele. Cada osso continua com a propria posicao: um corpo fisico pode assumir daqui.
void Body::fall(float dt, const BodyInput& input) {
    struct Style { float time, roll, pitch, curl_upper, curl_lower, sag; };
    static const Style kStyle[kAllEnemyTypes] = {
        {0.55f, 168.0f, 0.0f, 52.0f, 46.0f, 0.0f},      // de costas, patas encolhidas
        {0.95f, 22.0f, 82.0f, -26.0f, -34.0f, 10.0f},   // cai para a frente, por cima dos joelhos
        {1.25f, 78.0f, 0.0f, -10.0f, -20.0f, 5.0f},     // vira de lado, pesado
        {1.15f, 84.0f, 0.0f, -14.0f, -26.0f, 9.0f},
        {3.20f, 24.0f, 5.0f, 26.0f, -30.0f, 7.0f},      // as pernas abrem e o corpo desaba
    };
    const Style& style = kStyle[m_type];
    const Skeleton& skeleton = m_rig->skeleton;
    if (!m_posed) {
        // Morreu antes do primeiro quadro (bicho longe ou teste): parte do repouso.
        m_pose = skeleton.rest;
        m_pose.local[m_rig->root].rotation = turn_y(input.yaw);
        m_yaw = input.yaw;
        m_origin = input.position;
        to_model(skeleton, m_pose, m_world);
        m_posed = true;
    }
    if (m_fall_time < 0.0f) {
        m_fall_time = 0.0f;
        m_fall_pose = m_pose;
        m_fall_root = m_pose.local[m_rig->root];
        m_fall_side = m_hurt_roll.velocity > 0.0f || (m_hurt_roll.velocity == 0.0f && m_roll > 0.0f) ? 1.0f : -1.0f;
        m_origin = input.position;
        m_fall_cell = 1.5f*std::max(m_rig->length, m_rig->height)/(float)(kGrid - 1);
        for (int z = 0; z < kGrid; ++z)
            for (int x = 0; x < kGrid; ++x)
                m_fall_grid[z*kGrid + x] = input.ground(m_origin.x + ((float)x - 0.5f*(kGrid - 1))*m_fall_cell,
                                                        m_origin.z + ((float)z - 0.5f*(kGrid - 1))*m_fall_cell) - m_origin.y;
        const int c = kGrid/2;
        const float gx = (m_fall_grid[c*kGrid + c + 1] - m_fall_grid[c*kGrid + c - 1])/(2.0f*m_fall_cell);
        const float gz = (m_fall_grid[(c + 1)*kGrid + c] - m_fall_grid[(c - 1)*kGrid + c])/(2.0f*m_fall_cell);
        m_fall_normal = Vector3Normalize({-std::clamp(gx, -1.0f, 1.0f), 1.0f, -std::clamp(gz, -1.0f, 1.0f)});
        m_fall_y = m_fall_root.position.y;
        m_fall_push = 0.0f;                             // velocidade vertical do corpo
    }
    if (m_settled) return;
    m_fall_time += dt;
    const float t = std::min(m_fall_time/style.time, 1.0f);
    const float limp = smooth(0.0f, 0.55f, t);
    const float tip = t*t*(m_type == (int)EnemyType::Guardian ? 1.0f : (1.6f - 0.6f*t));

    // Musculos: da pose do momento da morte para a mole.
    Pose slack = skeleton.rest;
    for (size_t i = 0; i < m_rig->legs.size(); ++i) {
        const RigLeg& leg = m_rig->legs[i];
        const float vary = 1.0f + 0.22f*std::sin(2.3f*(float)i + 1.0f);
        rotate(slack, leg.limb.upper, {style.curl_upper*vary, 0.0f, 0.0f});
        rotate(slack, leg.limb.lower, {style.curl_lower*vary, 0.0f, 0.0f});
        if (leg.toe >= 0) rotate(slack, leg.foot, {-16.0f*vary, 0.0f, 0.0f});
    }
    if (m_rig->neck >= 0) rotate(slack, m_rig->neck, {-style.sag, 0.0f, 4.0f*m_fall_side});
    if (m_rig->head >= 0) rotate(slack, m_rig->head, {-0.6f*style.sag, 0.0f, 5.0f*m_fall_side});
    if (m_rig->jaw_l >= 0) rotate(slack, m_rig->jaw_l, {0.0f, 0.0f, 13.0f});
    if (m_rig->jaw_r >= 0) rotate(slack, m_rig->jaw_r, {0.0f, 0.0f, -9.0f});
    m_pose = m_fall_pose;
    for (int i = 0; i < m_pose.count; ++i) {
        // Placa que ja' caiu continua fora: a posicao de cada osso fica como estava.
        m_pose.local[i].rotation = blend(m_pose.local[i].rotation, slack.local[i].rotation, limp);
        if (i == m_rig->pelvis) m_pose.local[i].position = Vector3Lerp(m_pose.local[i].position, slack.local[i].position, limp);
    }

    // O corpo inteiro gira no chao, em volta do proprio meio.
    const Vector3 up{0.0f, 1.0f, 0.0f};
    const Quaternion align = QuaternionSlerp(QuaternionIdentity(), QuaternionFromVector3ToVector3(up, m_fall_normal), smooth(0.2f, 1.0f, t));
    const Quaternion turn = QuaternionMultiply(turn_x(style.pitch*tip), turn_z(m_fall_side*style.roll*tip));
    Joint& root = m_pose.local[m_rig->root];
    const Quaternion facing = blend(m_fall_root.rotation, turn_y(m_yaw), smooth(0.0f, 0.5f, t));
    root.rotation = QuaternionNormalize(QuaternionMultiply(align, QuaternionMultiply(facing, turn)));
    const Vector3 middle{0.0f, m_rig->hips, 0.0f};
    const Vector3 swung = Vector3RotateByQuaternion(middle, root.rotation);
    root.position = {-swung.x*0.55f, 0.0f, -swung.z*0.55f};
    to_model(skeleton, m_pose, m_world);

    auto ground_at = [&](float x, float z) {
        const float gx = std::clamp(x/m_fall_cell + 0.5f*(kGrid - 1), 0.0f, (float)(kGrid - 1) - 0.001f);
        const float gz = std::clamp(z/m_fall_cell + 0.5f*(kGrid - 1), 0.0f, (float)(kGrid - 1) - 0.001f);
        const int ix = (int)gx, iz = (int)gz;
        const float fx = gx - (float)ix, fz = gz - (float)iz;
        const float* row = m_fall_grid + iz*kGrid + ix;
        return mix(mix(row[0], row[1], fx), mix(row[kGrid], row[kGrid + 1], fx), fz);
    };
    // Mais baixo que o corpo pode ficar sem entrar no chao; as pernas se ajeitam depois.
    float support = -1.0e9f;
    for (const RigPoint& point : m_rig->points) {
        if (point.leg) continue;
        const Vector3 p = transform(m_world[point.bone], point.at);
        if (p.y > 100.0f) continue;                     // placa solta
        support = std::max(support, ground_at(p.x, p.z) - p.y);
    }
    support -= 0.03f*m_rig->height;                     // a areia cede um pouco
    m_fall_push -= 9.8f*dt;
    m_fall_y += m_fall_push*dt;
    // As pernas ainda seguram no comeco: o corpo desce, nao despenca.
    const float held = mix(m_fall_root.position.y, support, smooth(0.0f, 0.8f, t));
    if (m_fall_y < std::max(support, held)) {
        m_fall_y = std::max(support, held);
        m_fall_push = 0.0f;
    }
    root.position.y = m_fall_y;
    to_model(skeleton, m_pose, m_world);

    // Perna que ficou sob o chao dobra ate' pousar nele.
    for (const RigLeg& leg : m_rig->legs) {
        const Vector3 tip_at = m_world[leg.foot].position;
        const float floor = ground_at(tip_at.x, tip_at.z) + 0.05f*leg.limb.length;
        if (tip_at.y >= floor || limp <= 0.0f) continue;
        const Vector3 pole = Vector3RotateByQuaternion(leg.pole, root.rotation);
        solve_limb(skeleton, m_pose, m_world, leg.limb, {tip_at.x, floor, tip_at.z}, pole);
    }
    // O Espreitador cai de brucos: as canelas escorregam para o chao, joelho para fora, em vez de espetar no ar.
    if (m_type == (int)EnemyType::Stalker && limp > 0.0f)
        for (size_t i = 0; i < m_rig->legs.size(); ++i) {
            const RigLeg& leg = m_rig->legs[i];
            const float out = i%2 == 0 ? 1.0f : -1.0f;
            const Vector3 front = heading(m_yaw), side{out*front.z, 0.0f, -out*front.x};
            const Vector3 hip = m_world[leg.limb.upper].position, now = m_world[leg.foot].position;
            const float back = (0.78f + 0.10f*out)*leg.limb.length, x = hip.x - back*front.x + 0.18f*side.x, z = hip.z - back*front.z + 0.18f*side.z;
            const Vector3 rest{x, ground_at(x, z) + 0.06f, z};
            solve_limb(skeleton, m_pose, m_world, leg.limb, Vector3Lerp(now, rest, smooth(0.35f, 1.0f, t)), Vector3Add(side, {0.0f, 0.35f, 0.0f}));
        }
    to_model(skeleton, m_pose, m_world);
    if (t >= 1.0f && m_fall_push == 0.0f) m_settled = true;
}

}  // namespace creatures
