#include "anim/gait.h"

#include "anim/spring.h"
#include "raymath.h"

namespace anim {
namespace {

constexpr float kTeleport = 1.5f;           // andar mais que isto num quadro não é andar
constexpr float kStillSpeed = 0.35f;        // abaixo disto o corpo está parado ou escorregando de leve
constexpr float kCatchUp = 0.375f;          // pé atrasado no ciclo desce nesta parcela do passinho
constexpr float kLegReference = 0.81f;      // perna do astronauta: as medidas abaixo são dela

float smooth(float edge0, float edge1, float x) {
    const float t = std::clamp((x - edge0)/(edge1 - edge0), 0.0f, 1.0f);
    return t*t*(3.0f - 2.0f*t);
}

Vector3 heading(float yaw) { return {std::sin(yaw*DEG2RAD), 0.0f, std::cos(yaw*DEG2RAD)}; }

float flat_distance(Vector3 a, Vector3 b) { return std::hypot(a.x - b.x, a.z - b.z); }

// Ponta levantada: o pé gira em cima do calcanhar, e a planta sai do chão e recua um pouco.
Vector3 tip_on_heel(const Foot& foot, Vector3 at, float heel) {
    if (foot.pitch >= 0.0f) return at;
    const float angle = -foot.pitch*DEG2RAD;
    const Vector3 back = Vector3Scale(heading(foot.yaw), heel*(1.0f - std::cos(angle)));
    return {at.x - back.x, at.y + heel*std::sin(angle), at.z - back.z};
}

}  // namespace

float Foot::toe_pitch() const {
    if (pitch <= 0.0f) return pitch;
    return planted ? 0.0f : pitch*(1.0f - load)*(1.0f - smooth(0.6f, 0.9f, swing));
}

// De frente pousa o calcanhar; de costas, a ponta; de lado, o pé inteiro.
float Gait::touchdown_pitch() const {
    return -m_spec.heel_strike*m_ahead*(m_ahead > 0.0f ? 1.0f - 0.7f*m_run : 1.3f);
}

Vector3 Gait::home(int i, Vector3 body, float yaw) const {
    const Vector3 h = m_spec.home[i], f = heading(yaw);
    return {body.x + h.x*f.z + h.z*f.x, body.y, body.z - h.x*f.x + h.z*f.z};
}

void Gait::ground_foot(Vector3& at, float body_y, GroundHeight ground) const {
    const float y = ground(at.x, at.z);
    at.y = std::fabs(y - body_y) <= m_spec.max_climb ? y : body_y;
}

void Gait::feel_slope(Foot& foot, GroundHeight ground, float blend) const {
    const Vector3 f = heading(foot.yaw), at = foot.plant;
    constexpr float kToe = 0.06f, kSide = 0.05f;
    const float length = m_spec.heel + kToe;
    const float rise = ground(at.x + f.x*kToe, at.z + f.z*kToe) - ground(at.x - f.x*m_spec.heel, at.z - f.z*m_spec.heel);
    const float tilt = ground(at.x + f.z*kSide, at.z - f.x*kSide) - ground(at.x - f.z*kSide, at.z + f.x*kSide);
    // Mais que isto é quina de degrau, não ladeira: o pé fica reto.
    const float pitch = std::fabs(rise) < 0.75f*length ? std::atan2(rise, length)*RAD2DEG : 0.0f;
    const float roll = std::fabs(tilt) < 1.2f*kSide ? std::atan2(tilt, 2.0f*kSide)*RAD2DEG : 0.0f;
    foot.slope_pitch += (pitch - foot.slope_pitch)*blend;
    foot.slope_roll += (roll - foot.slope_roll)*blend;
}

void Gait::lift(Foot& foot, bool timed) {
    foot.planted = false;
    foot.timed = timed;
    foot.swing = 0.0f;
    foot.from = foot.plant;
    foot.from_yaw = foot.yaw;
    foot.from_pitch = std::max(foot.pitch, 0.0f);
}

void Gait::land(Foot& foot, Vector3 at, float yaw) {
    foot.plant = at;
    foot.yaw = yaw;
    foot.planted = true;
    foot.timed = false;
    foot.swing = 0.0f;
}

void Gait::reset(Vector3 body, float yaw, GroundHeight ground) {
    for (int i = 0; i < m_spec.feet; ++i) {
        Foot& foot = m_feet[i];
        foot = {};
        Vector3 at = home(i, body, yaw);
        ground_foot(at, body.y, ground);
        land(foot, at, yaw);
        feel_slope(foot, ground, 1.0f);
        foot.position = at;
    }
    m_body = body;
    m_velocity = {};
    m_speed = m_run = m_moving = m_phase = 0.0f;
}

void Gait::advance_swing(int i, Vector3 target, float yaw, float body_y, GroundHeight ground) {
    Foot& foot = m_feet[i];
    ground_foot(target, body_y, ground);
    const float scale = m_spec.leg/kLegReference;
    const float gait = foot.timed ? 0.0f : 1.0f, s = foot.swing, e = smooth(0.0f, 1.0f, s);

    // Só quem corre para a frente recolhe o calcanhar; de lado e de costas o pé vai rente ao chão.
    const float tuck = std::clamp(0.25f + 0.75f*m_ahead, 0.15f, 1.0f);
    const float height = m_spec.stance > 0.0f
        ? (foot.timed ? 0.6f*m_spec.walk_lift : m_spec.walk_lift + (m_spec.run_lift - m_spec.walk_lift)*m_run)
        : scale*(0.055f + gait*tuck*(0.02f*m_moving + 0.17f*m_run));
    foot.yaw = foot.from_yaw + angle_delta(foot.from_yaw, yaw)*e;
    const float peak = m_spec.push_off*(foot.timed ? 14.0f : tuck*(40.0f + 34.0f*m_run));
    const float strike = gait*touchdown_pitch();
    foot.pitch = s < 0.3f ? foot.from_pitch + (peak - foot.from_pitch)*smooth(0.0f, 0.3f, s)
                          : peak + (strike - peak)*smooth(0.3f, 0.95f, s);

    Vector3 at = Vector3Lerp(foot.from, target, e);
    at.y = std::max(at.y, std::min(ground(at.x, at.z), body_y + m_spec.max_climb));
    // A ponta aponta para baixo no começo do passo: o pé sobe o bastante para ela não raspar.
    const float tip = m_spec.toe*std::sin(std::max(foot.toe_pitch(), 0.0f)*DEG2RAD);
    at.y += std::max(height*std::sin(PI*std::pow(s, 0.8f)), tip);
    foot.position = tip_on_heel(foot, at, m_spec.heel);
    if (s >= 1.0f) land(foot, target, yaw);
}

void Gait::update(float dt, Vector3 body, float yaw, GroundHeight ground, bool sliding) {
    const Vector3 step{body.x - m_body.x, 0.0f, body.z - m_body.z};
    const float distance = Vector3Length(step);
    if (distance > kTeleport || std::fabs(body.y - m_body.y) > kTeleport) {
        reset(body, yaw, ground);
        return;
    }
    if (dt <= 0.0f) return;
    m_body = body;
    m_velocity = Vector3Lerp(m_velocity, Vector3Scale(step, 1.0f/dt), ease_rate(0.03f, dt));
    m_speed = Vector3Length(m_velocity);
    const float scale = m_spec.leg/kLegReference, pace = m_speed/scale;
    const bool own = m_spec.stance > 0.0f;          // medidas próprias, de bicho
    const bool marching = !sliding && m_speed > (own ? 0.12f*m_spec.walk_speed : kStillSpeed*scale);
    const bool starting = marching && m_moving < 0.02f;
    m_moving = approach_value(m_moving, marching ? 1.0f : 0.0f, 0.05f, dt);
    m_run = own ? smooth(m_spec.walk_speed, m_spec.run_speed, m_speed) : smooth(1.7f, 3.2f, pace);

    // De lado e de costas o passo é mais curto: as pernas não se cruzam.
    const Vector3 front = heading(yaw);
    const Vector3 way = marching ? Vector3Scale(m_velocity, 1.0f/m_speed) : front;
    const float ahead = m_ahead = Vector3DotProduct(way, front);
    const float shorten = (ahead < 0.0f ? 0.72f : 1.0f)*(0.62f + 0.38f*std::fabs(ahead));
    const float walk_stride = 0.62f + 0.55f*pace, run_stride = 1.20f + 0.36f*pace;
    m_stride = scale*shorten*(walk_stride + (run_stride - walk_stride)*m_run);
    float stance = scale*shorten*(0.34f + 0.36f*std::min(pace/1.4f, 1.0f) + 0.04f*m_run);
    m_duty = std::clamp(stance/m_stride, 0.16f, 0.70f);
    float reach_ahead = stance*(0.41f - 0.04f*ahead);
    if (own) {
        stance = m_spec.stance*shorten*(0.55f + 0.45f*std::min(m_speed/m_spec.walk_speed, 1.0f));
        m_duty = m_spec.walk_duty + (m_spec.run_duty - m_spec.walk_duty)*m_run;
        m_stride = stance/m_duty;
        reach_ahead = 0.5f*stance;
    }

    if (starting) {
        // Sai com o pé que ficou mais para trás.
        int last = 0;
        float behind = 1e9f;
        for (int i = 0; i < m_spec.feet; ++i) {
            const float along = Vector3DotProduct(Vector3Subtract(m_feet[i].plant, body), way);
            if (along < behind) { behind = along; last = i; }
        }
        m_phase = m_duty - offset(last);
    }
    const float turned = marching ? distance/m_stride : 0.0f;
    m_phase += turned;
    m_phase -= std::floor(m_phase);

    int in_air = 0;
    for (int i = 0; i < m_spec.feet; ++i) in_air += m_feet[i].planted ? 0 : 1;

    for (int i = 0; i < m_spec.feet; ++i) {
        Foot& foot = m_feet[i];
        const Vector3 rest = home(i, body, yaw);
        float p = m_phase + offset(i);
        p -= std::floor(p);
        const bool swing_time = marching && p >= m_duty;
        const float away = flat_distance(foot.plant, rest), twist = std::fabs(angle_delta(foot.yaw, yaw));

        if (foot.planted && sliding) {
            foot.plant = Vector3Add(foot.plant, step);
            ground_foot(foot.plant, body.y, ground);
        }
        if (foot.planted) {
            const bool lost = away > 0.95f*m_spec.leg || twist > 70.0f;
            const int together = m_spec.settle_feet > 0 ? m_spec.settle_feet : (m_spec.feet + 1)/2;
            const bool settle = !marching && in_air < together && (away > 0.07f*scale || twist > 24.0f);
            if (swing_time || lost || settle) {
                lift(foot, !swing_time);
                ++in_air;
            }
        }

        foot.load = approach_value(foot.load, foot.planted ? 1.0f : 0.0f, 0.02f, dt);
        if (!foot.planted) {
            Vector3 target = rest;
            if (foot.timed || !marching) {
                foot.timed = true;
                foot.swing += dt/(marching ? 0.6f*m_spec.settle : m_spec.settle);
                target = Vector3Add(target, Vector3Scale(m_velocity, std::max(1.0f - foot.swing, 0.0f)*0.6f*m_spec.settle));
            } else if (swing_time) {
                foot.swing += (1.0f - foot.swing)*turned/(1.0f - p + turned);
                target = Vector3Add(target, Vector3Scale(way, (1.0f - p)*m_stride + reach_ahead));
            } else {
                // O apoio já devia ter começado: na virada do ciclo falta só o último pedaço.
                foot.swing = foot.swing > 0.8f ? 1.0f : foot.swing + dt/(kCatchUp*m_spec.settle);
                target = Vector3Add(target, Vector3Scale(way, reach_ahead - p*m_stride));
            }
            foot.swing = std::min(foot.swing, 1.0f);
            advance_swing(i, target, yaw, body.y, ground);
        }

        if (foot.planted) {
            float pitch = 0.0f;
            if (marching && !swing_time) {
                const float u = p/m_duty, rise = 0.50f - 0.10f*m_run;
                const float fraction = std::clamp((u - rise)/(1.0f - rise), 0.0f, 1.0f);
                pitch = m_spec.push_off*(34.0f + 18.0f*m_run)*fraction*fraction*std::max(0.25f, ahead);
                pitch += touchdown_pitch()*(1.0f - smooth(0.0f, ahead > 0.0f ? 0.18f : 0.40f, u));
            }
            foot.pitch = approach_value(foot.pitch, pitch, marching ? 0.006f : 0.04f, dt);
            feel_slope(foot, ground, ease_rate(0.012f, dt));
            foot.position = tip_on_heel(foot, foot.plant, m_spec.heel);
        } else {
            foot.slope_pitch = approach_value(foot.slope_pitch, 0.0f, 0.06f, dt);
            foot.slope_roll = approach_value(foot.slope_roll, 0.0f, 0.06f, dt);
        }
    }
}

}  // namespace anim
