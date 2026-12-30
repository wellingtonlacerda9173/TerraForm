#include "vehicle/rover_internal.h"

#include "anim/skeleton.h"
#include "camera.h"
#include "campaign/helena.h"
#include "creatures/internal.h"     // fx_dust, soft_disc: os mesmos efeitos das criaturas
#include "game_clock.h"
#include "gfx/model.h"
#include "lighting.h"
#include "player_visual.h"
#include "raymath.h"
#include "session_state.h"
#include "terrain_surface.h"
#include "world.h"

#include <algorithm>
#include <cmath>
#include <string>

// O modelo definitivo e' assets/models/props/rover.glb (tools/props/rover.py). Enquanto o arquivo nao existe,
// draw_stand_in() monta um rover de caixas com as mesmas medidas: e' o unico lugar que sabe disso.
namespace rover {
namespace {

using anim::Joint;

gfx::Model s_model;                         // recurso da placa: nao e' estado de sessao
bool s_tried = false;

struct Fx { double last = -1.0; float dust_wait = 0.0f; };
Fx s_fx;
SESSION_STATE(s_fx);

constexpr float kDetailDistance = 28.0f, kFarthest = 260.0f;
constexpr Vector3 kSeat{0.36f, 1.07f, -0.10f};          // usados quando o modelo nao traz os encaixes
constexpr Vector3 kHeadlight{0.36f, 0.93f, 1.56f};
constexpr Vector3 kPivot{0.66f, 0.78f, 0.42f}, kBogiePivot{0.70f, 0.66f, -0.62f};

Quaternion about(Vector3 axis, float radians) { return QuaternionFromAxisAngle(axis, radians); }

Joint placed() {
    const physics::Pose at = render_pose();
    return {{at.rotation.x, at.rotation.y, at.rotation.z, at.rotation.w}, {at.position.x, at.position.y, at.position.z}};
}

struct Wheel { Vector3 hub; float turn = 0.0f, steer = 0.0f; };
Wheel wheel_at(int i) {
    const std::vector<physics::WheelState>& states = wheel_states();
    Wheel w{{i % 2 == 0 ? kWheelX : -kWheelX, kWheelRadius, kAxleZ[i/2]}};
    if (i >= (int)states.size()) return w;
    const physics::WheelState& s = states[(size_t)i];
    w.hub = {s.hub.x, s.hub.y + kModelDrop, s.hub.z};
    w.turn = s.turn;
    w.steer = s.steer;
    return w;
}
Quaternion wheel_rotation(const Wheel& w) { return QuaternionMultiply(about({0, 1, 0}, w.steer), about({1, 0, 0}, w.turn)); }

// Balancim: as pontas seguem os cubos das rodas. Angulo em X que leva a frente de z0 e o fundo de z1 a's alturas dadas.
float tilt(float front_rise, float back_rise, float span) { return -std::atan2(front_rise - back_rise, span); }

// ---- Modelo ----

void pose_model(Joint* out) {
    const anim::Skeleton& bones = s_model.skeleton();
    anim::to_model(bones, bones.rest, out);
    const auto turn_about = [&](int bone, Vector3 pivot, Quaternion q, Vector3 shift) {
        if (bone < 0) return;
        out[bone].position = Vector3Add(Vector3Add(pivot, shift), Vector3RotateByQuaternion(Vector3Subtract(out[bone].position, pivot), q));
        out[bone].rotation = QuaternionMultiply(q, out[bone].rotation);
    };
    for (int side = 0; side < 2; ++side) {
        const char* const tail = side == 0 ? "l" : "r";
        float rise[3];
        for (int axle = 0; axle < 3; ++axle) rise[axle] = wheel_at(2*axle + side).hub.y - kWheelRadius;
        const float bogie = 0.5f*(rise[1] + rise[2]), angle = tilt(rise[0], bogie, kAxleZ[0] - kBogiePivot.z);
        const float lift = bogie + (rise[0] - bogie)*(kPivot.z - kBogiePivot.z)/(kAxleZ[0] - kBogiePivot.z);
        const float x = side == 0 ? 1.0f : -1.0f;
        turn_about(bones.bone((std::string("rocker_") + tail).c_str()), {x*kPivot.x, kPivot.y, kPivot.z}, about({1, 0, 0}, angle), {0, lift, 0});
        turn_about(bones.bone((std::string("bogie_") + tail).c_str()), {x*kBogiePivot.x, kBogiePivot.y, kBogiePivot.z},
                   about({1, 0, 0}, tilt(rise[1], rise[2], kAxleZ[1] - kAxleZ[2])), {0, bogie, 0});
    }
    for (int i = 0; i < 6; ++i) {
        const int bone = bones.bone(("wheel" + std::to_string(i)).c_str());
        if (bone < 0) continue;
        const Wheel w = wheel_at(i);
        out[bone].position = w.hub;
        out[bone].rotation = QuaternionMultiply(wheel_rotation(w), out[bone].rotation);
    }
    // Volante, no eixo dele.
    if (const int bone = bones.bone("steer"); bone >= 0)
        out[bone].rotation = QuaternionMultiply(out[bone].rotation, about({0, 0, 1}, 2.4f*wheel_at(0).steer));
}

Vector3 socket_or(const char* name, Vector3 fallback) {
    if (s_model.ready())
        if (const anim::Socket* socket = s_model.skeleton().socket(name)) {
            Joint bones[anim::kMaxBones];
            anim::to_model(s_model.skeleton(), s_model.skeleton().rest, bones);
            return (bones[socket->bone]*socket->offset).position;
        }
    return fallback;
}

// ---- Substituto ----

struct Paint { float r, g, b; };
constexpr Paint kWhite{0.80f, 0.79f, 0.75f}, kGraphite{0.13f, 0.14f, 0.16f}, kOrange{0.86f, 0.40f, 0.12f}, kSteel{0.44f, 0.46f, 0.49f},
                kRubber{0.055f, 0.055f, 0.06f}, kCanvas{0.30f, 0.29f, 0.26f}, kGold{0.62f, 0.46f, 0.18f};

void vertex(const Joint& at, Vector3 p) {
    const Vector3 w = anim::transform(at, p);
    rlVertex3f(w.x, w.y, w.z);
}
void face(const Joint& at, Vector3 a, Vector3 b, Vector3 c, Vector3 d) {
    const Vector3 n = Vector3RotateByQuaternion(Vector3Normalize(Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(c, a))), at.rotation);
    rlNormal3f(n.x, n.y, n.z);
    vertex(at, a);
    vertex(at, b);
    vertex(at, c);
    vertex(at, d);
}

// Caixa com o topo mais estreito que a base (`taper`, 0..1 do meio-tamanho em x e z).
void box(const Joint& at, Vector3 c, Vector3 h, Paint paint, float taper_x = 1.0f, float taper_z = 1.0f) {
    rlColor4f(paint.r, paint.g, paint.b, 1.0f);
    Vector3 p[8];
    for (int i = 0; i < 8; ++i) {
        const bool top = (i & 4) != 0;
        const float sx = (i & 1) ? 1.0f : -1.0f, sz = (i & 2) ? 1.0f : -1.0f;
        p[i] = {c.x + sx*h.x*(top ? taper_x : 1.0f), c.y + (top ? h.y : -h.y), c.z + sz*h.z*(top ? taper_z : 1.0f)};
    }
    face(at, p[4], p[6], p[7], p[5]);
    face(at, p[0], p[1], p[3], p[2]);
    face(at, p[2], p[3], p[7], p[6]);
    face(at, p[1], p[0], p[4], p[5]);
    face(at, p[3], p[1], p[5], p[7]);
    face(at, p[0], p[2], p[6], p[4]);
}

// Barra reta de a ate' b.
void bar(const Joint& at, Vector3 a, Vector3 b, float thick, Paint paint) {
    const Vector3 along = Vector3Subtract(b, a);
    const Joint local{QuaternionFromVector3ToVector3({0, 1, 0}, Vector3Normalize(along)), Vector3Lerp(a, b, 0.5f)};
    box(at*local, {}, {thick, 0.5f*Vector3Length(along), thick}, paint);
}

// Disco grosso com o eixo em X.
void drum(const Joint& at, float radius, float x0, float x1, Paint paint, int sides) {
    rlColor4f(paint.r, paint.g, paint.b, 1.0f);
    for (int i = 0; i < sides; ++i) {
        const float a = 2.0f*PI*(float)i/(float)sides, b = 2.0f*PI*(float)(i + 1)/(float)sides;
        const Vector3 p{0, radius*std::cos(a), radius*std::sin(a)}, q{0, radius*std::cos(b), radius*std::sin(b)};
        face(at, {x0, p.y, p.z}, {x0, q.y, q.z}, {x1, q.y, q.z}, {x1, p.y, p.z});
        face(at, {x1, 0, 0}, {x1, p.y, p.z}, {x1, q.y, q.z}, {x1, 0, 0});
        face(at, {x0, 0, 0}, {x0, q.y, q.z}, {x0, p.y, p.z}, {x0, 0, 0});
    }
}

void draw_stand_in(const Joint& at, bool lights) {
    rlSetTexture(rlGetTextureIdDefault());
    rlBegin(RL_QUADS);
    box(at, {0, 0.68f, -0.05f}, {0.48f, 0.12f, 1.45f}, kGraphite);
    box(at, {0, 0.83f, -0.10f}, {0.56f, 0.04f, 1.42f}, kSteel);
    box(at, {0, 0.51f, -0.30f}, {0.38f, 0.06f, 0.80f}, kGold);
    box(at, {0, 1.00f, 1.14f}, {0.47f, 0.15f, 0.42f}, kWhite, 0.94f, 0.62f);
    box(at, {0, 0.90f, 1.565f}, {0.47f, 0.035f, 0.02f}, kOrange);
    box(at, {0, 1.04f, -1.12f}, {0.52f, 0.17f, 0.42f}, kWhite);
    box(at, {0, 1.215f, -1.12f}, {0.45f, 0.02f, 0.35f}, kGraphite);
    box(at, {0.22f, 1.34f, -1.12f}, {0.20f, 0.12f, 0.26f}, kOrange, 0.94f, 0.94f);
    box(at, {-0.24f, 1.30f, -1.10f}, {0.18f, 0.08f, 0.28f}, kCanvas, 0.92f, 0.92f);
    for (const float s : {1.0f, -1.0f}) {
        box(at, {s*kSeat.x, 0.98f, kSeat.z}, {0.20f, 0.07f, 0.22f}, kCanvas);
        box(at, {s*kSeat.x, 1.34f, kSeat.z - 0.27f}, {0.19f, 0.32f, 0.05f}, kCanvas, 0.9f, 1.0f);
        // Gaiola.
        const Vector3 foot{s*0.54f, 0.86f, 0.62f}, front{s*0.46f, 1.98f, 0.26f}, back{s*0.46f, 1.98f, -0.58f}, heel{s*0.54f, 0.90f, -0.70f};
        bar(at, foot, front, 0.026f, kWhite);
        bar(at, front, back, 0.026f, kWhite);
        bar(at, back, heel, 0.026f, kWhite);
        box(at, {s*0.575f, 0.80f, -0.06f}, {0.015f, 0.025f, 1.30f}, kOrange);
    }
    bar(at, {-0.46f, 1.98f, 0.26f}, {0.46f, 1.98f, 0.26f}, 0.026f, kWhite);
    bar(at, {-0.46f, 1.98f, -0.58f}, {0.46f, 1.98f, -0.58f}, 0.026f, kWhite);
    box(at, {0, 2.02f, -0.16f}, {0.44f, 0.015f, 0.40f}, kGraphite);
    box(at, {0, 1.16f, 0.62f}, {0.46f, 0.06f, 0.05f}, kGraphite);
    bar(at, {kSeat.x, 1.10f, 0.60f}, {kSeat.x, 1.30f, 0.44f}, 0.018f, kGraphite);
    {
        const Joint wheel{QuaternionMultiply(about({1, 0, 0}, -0.65f), about({0, 0, 1}, 2.4f*wheel_at(0).steer)), {kSeat.x, 1.31f, 0.43f}};
        box(at*wheel, {}, {0.16f, 0.018f, 0.014f}, kGraphite);
        box(at*wheel, {}, {0.018f, 0.16f, 0.014f}, kGraphite);
    }
    for (int i = 0; i < 6; ++i) {
        const Wheel w = wheel_at(i);
        const float s = i % 2 == 0 ? 1.0f : -1.0f;
        const Joint hub = at*Joint{wheel_rotation(w), w.hub};
        drum(hub, kWheelRadius, -0.5f*kWheelWidth, 0.5f*kWheelWidth, kRubber, 18);
        drum(hub, 0.27f, -0.5f*kWheelWidth - 0.006f, 0.5f*kWheelWidth + 0.006f, kSteel, 14);
        drum(hub, 0.10f, -0.5f*kWheelWidth - 0.03f, 0.5f*kWheelWidth + 0.03f, kOrange, 10);
        for (int k = 0; k < 14; ++k) {
            const Joint lug = hub*Joint{about({1, 0, 0}, 2.0f*PI*(float)k/14.0f), {}};
            box(lug, {0, kWheelRadius, 0}, {0.45f*kWheelWidth, 0.014f, 0.022f}, kRubber);
        }
        // Bracos: do chassi ao cubo, por dentro da roda.
        const Vector3 top{s*0.68f, 0.76f, i < 2 ? kPivot.z : kBogiePivot.z}, knee{s*0.70f, w.hub.y + 0.30f, w.hub.z}, low{s*0.72f, w.hub.y, w.hub.z};
        bar(at, top, knee, 0.045f, i < 2 ? kWhite : kSteel);
        bar(at, knee, low, 0.040f, kGraphite);
    }
    for (const float s : {1.0f, -1.0f}) bar(at, {s*0.45f, 0.76f, 0.0f}, {s*0.68f, 0.76f, 0.0f}, 0.05f, kGraphite);
    rlEnd();

    // Lampadas.
    rlBegin(RL_QUADS);
    {
        const gfx::Emissive on(lights ? 2.2f : 0.0f);
        for (const float s : {1.0f, -1.0f}) box(at, {s*kHeadlight.x, kHeadlight.y + 0.04f, 1.55f}, {0.085f, 0.055f, 0.03f}, lights ? Paint{1.0f, 0.95f, 0.82f} : Paint{0.62f, 0.64f, 0.66f});
    }
    {
        const gfx::Emissive on(lights ? 1.4f : 0.2f);
        for (const float s : {1.0f, -1.0f}) box(at, {s*0.42f, 0.98f, -1.555f}, {0.07f, 0.03f, 0.015f}, {0.85f, 0.10f, 0.07f});
    }
    rlEnd();
    rlTexCoord2f(0.0f, 0.0f);
}

void raise_dust(float dt) {
    s_fx.dust_wait -= dt;
    if (s_fx.dust_wait > 0.0f || !g_world) return;
    s_fx.dust_wait = 0.07f;
    for (int i = 0; i < (int)wheel_states().size(); ++i) {
        const float amount = wheel_load_dust(i);
        if (amount < 0.08f) continue;
        const Vec3 at = wheel_states()[(size_t)i].contact;
        const int tx = world_to_tile(at.x), tz = world_to_tile(at.z);
        if (!g_world->in_bounds(tx, tz)) continue;
        const Block ground = g_world->get_ground(tx, tz);
        float level = 0.0f;
        if (ground == Block::Ice || terrain_water_level(*g_world, at.x, at.z, level)) continue;
        creatures::fx_dust({at.x, at.y + 0.05f, at.z}, 0.16f + 0.16f*amount, amount > 0.5f ? 2 : 1, 0.5f + 0.8f*amount);
    }
}

}  // namespace

void draw(gfx::Pass pass) {
    if (!state().placed || !g_world) return;
    const Joint at = placed();
    const Vector3 eye{g_camera.position.x, g_camera.position.y, g_camera.position.z};
    const float away = Vector3Distance(eye, at.position);
    if (away > kFarthest) return;
    if (!s_tried) {
        s_tried = true;
        if (FileExists((std::string(GetApplicationDirectory()) + "assets/models/props/rover.glb").c_str())) s_model.load("props/rover");
    }
    if (pass == gfx::Pass::Opaque) {
        const double now = game_time();
        const float dt = s_fx.last < 0.0 || now < s_fx.last ? 0.0f : std::min((float)(now - s_fx.last), 0.1f);
        s_fx.last = now;
        raise_dust(dt);
    }
    const Vector3 middle = anim::transform(at, {0.0f, 1.0f, 0.0f});
    if (!gfx::visible(middle, 2.6f)) return;

    const bool lit = state().lights && state().battery > 0.0f;
    if (pass == gfx::Pass::Transparent) {
        if (!lit) return;
        gfx::begin_glow();
        for (const char* name : {"headlight_l", "headlight_r"}) {
            const Vector3 lamp = anim::transform(at, socket_or(name, {name[10] == 'l' ? kHeadlight.x : -kHeadlight.x, kHeadlight.y + 0.04f, 1.60f}));
            const Vector3 ahead = Vector3RotateByQuaternion({0, 0, 1}, at.rotation);
            const float toward = Vector3DotProduct(ahead, Vector3Normalize(Vector3Subtract(eye, lamp)));
            creatures::soft_disc(lamp, 0.22f + 0.45f*std::max(0.0f, toward), {1.0f, 0.93f, 0.78f}, 0.30f + 0.55f*std::max(0.0f, toward));
        }
        gfx::end_glow();
        return;
    }
    if (s_model.ready()) {
        Joint bones[anim::kMaxBones];
        pose_model(bones);
        const Joint turn{at.rotation, {}};
        for (int i = 0; i < s_model.skeleton().count(); ++i) bones[i] = turn*bones[i];
        gfx::ModelLook look;
        look.dust = 0.25f;
        look.scorch = 0.8f*clamp01(1.0f - state().hull/70.0f);
        look.glow = lit ? 1.0f : 0.15f;
        s_model.draw(pass, at.position, bones, look, away < kDetailDistance && pass == gfx::Pass::Opaque ? 0 : std::min(1, s_model.levels() - 1));
    } else {
        draw_stand_in(at, lit);
    }
    if (driving()) player_visual_draw_seated(pass, at*Joint{{0, 0, 0, 1}, socket_or("seat_l", kSeat)});
    if (campaign::helena_aboard()) campaign::helena_draw_seated(pass, at*Joint{{0, 0, 0, 1}, socket_or("seat_r", {-kSeat.x, kSeat.y, kSeat.z})});
}

void collect_lights(std::vector<Light2D>& lights) {
    if (!state().placed || !state().lights || state().battery <= 0.0f || !g_world) return;
    const Joint at = placed();
    // So' ha' luz em ponto: tres pocas que se abrem e enfraquecem fazem o facho.
    struct Pool { float ahead, up, radius, strength; };
    for (const Pool& pool : {Pool{3.6f, 0.9f, 8.0f, 0.60f}, Pool{9.0f, 1.8f, 13.0f, 0.90f}, Pool{18.0f, 3.0f, 17.0f, 0.85f}}) {
        const Vector3 p = anim::transform(at, {0.0f, 0.9f, 1.6f + pool.ahead});
        const float floor = terrain_surface_y(*g_world, p.x, p.z);
        lights.push_back({p.x, p.z, std::max(p.y, floor) + pool.up - 0.4f, pool.radius, pool.strength, 1.0f, 0.93f, 0.78f, false, 0.0f});
    }
}

void unload() { s_model.unload(); }

}  // namespace rover
