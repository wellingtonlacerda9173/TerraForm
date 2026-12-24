#include "anim/ik.h"

#include "raymath.h"

namespace anim {
namespace {

// Quase reto, nunca reto: esticado de todo o joelho estala entre dois quadros.
constexpr float kMaxStretch = 0.998f;

// Base ortonormal com Y em `along` e Z o mais perto possível de `pole`.
Quaternion limb_frame(Vector3 along, Vector3 pole) {
    const Vector3 y = Vector3Normalize(along);
    Vector3 x = Vector3CrossProduct(y, pole);
    if (Vector3Length(x) < 1e-5f) x = Vector3Perpendicular(y);
    x = Vector3Normalize(x);
    const Vector3 z = Vector3CrossProduct(x, y);
    Matrix m = MatrixIdentity();
    m.m0 = x.x; m.m1 = x.y; m.m2 = x.z;
    m.m4 = y.x; m.m5 = y.y; m.m6 = y.z;
    m.m8 = z.x; m.m9 = z.y; m.m10 = z.z;
    return QuaternionNormalize(QuaternionFromMatrix(m));
}

}  // namespace

Limb make_limb(const Skeleton& skeleton, const char* upper, const char* lower, const char* end, Vector3 rest_pole) {
    Limb limb;
    limb.upper = skeleton.bone(upper);
    limb.lower = skeleton.bone(lower);
    limb.end = skeleton.bone(end);
    limb.rest_pole = rest_pole;
    if (limb.upper < 0 || limb.lower < 0 || limb.end < 0) return limb;

    Joint world[kMaxBones];
    to_model(skeleton, skeleton.rest, world);
    const Vector3 a = world[limb.upper].position, b = world[limb.lower].position, c = world[limb.end].position;
    limb.length = Vector3Distance(a, b) + Vector3Distance(b, c);
    limb.upper_bind = QuaternionMultiply(QuaternionInvert(limb_frame(Vector3Subtract(b, a), rest_pole)),
                                         world[limb.upper].rotation);
    limb.lower_bind = QuaternionMultiply(QuaternionInvert(limb_frame(Vector3Subtract(c, b), rest_pole)),
                                         world[limb.lower].rotation);
    return limb;
}

void set_rotation(const Skeleton& skeleton, Pose& pose, Joint* world, int bone, Quaternion rotation) {
    const int parent = skeleton.parents[bone];
    pose.local[bone].rotation = parent < 0 ? rotation
        : QuaternionNormalize(QuaternionMultiply(QuaternionInvert(world[parent].rotation), rotation));
    to_model(skeleton, pose, world, bone);
}

float solve_limb(const Skeleton& skeleton, Pose& pose, Joint* world, const Limb& limb, Vector3 target, Vector3 pole) {
    const float upper = Vector3Length(pose.local[limb.lower].position);
    const float lower = Vector3Length(pose.local[limb.end].position);
    const Vector3 root = world[limb.upper].position;
    const Vector3 reach = Vector3Subtract(target, root);
    const float wanted = Vector3Length(reach);
    const float distance = std::clamp(wanted, std::fabs(upper - lower)*1.02f + 1e-4f, (upper + lower)*kMaxStretch);
    const Vector3 along = wanted > 1e-5f ? Vector3Scale(reach, 1.0f/wanted) : Vector3{0.0f, -1.0f, 0.0f};

    Vector3 side = Vector3Subtract(pole, Vector3Scale(along, Vector3DotProduct(pole, along)));
    side = Vector3Length(side) > 1e-4f ? Vector3Normalize(side) : Vector3Perpendicular(along);
    const float forward = (upper*upper - lower*lower + distance*distance)/(2.0f*distance);
    const float out = std::sqrt(std::max(upper*upper - forward*forward, 0.0f));
    const Vector3 middle = Vector3Add(Vector3Scale(along, forward), Vector3Scale(side, out));

    set_rotation(skeleton, pose, world, limb.upper, QuaternionMultiply(limb_frame(middle, side), limb.upper_bind));
    const Vector3 rest_of_way = Vector3Subtract(Vector3Scale(along, distance), middle);
    set_rotation(skeleton, pose, world, limb.lower, QuaternionMultiply(limb_frame(rest_of_way, side), limb.lower_bind));
    return std::fabs(wanted - distance);
}

void share_twist(const Skeleton& skeleton, Pose& pose, Joint* world, const Limb& limb, float amount) {
    const Quaternion hand = world[limb.end].rotation;
    const Quaternion rest = skeleton.rest.local[limb.end].rotation;
    const Quaternion turn = QuaternionMultiply(pose.local[limb.end].rotation, QuaternionInvert(rest));
    // Só a parcela em volta do eixo do antebraço (Y).
    float angle = 2.0f*std::atan2(turn.y, turn.w);
    if (angle > PI) angle -= 2.0f*PI;
    if (angle < -PI) angle += 2.0f*PI;
    Quaternion& forearm = pose.local[limb.lower].rotation;
    forearm = QuaternionNormalize(QuaternionMultiply(forearm, QuaternionFromAxisAngle({0, 1, 0}, angle*amount)));
    to_model(skeleton, pose, world, limb.lower);
    set_rotation(skeleton, pose, world, limb.end, hand);
}

}  // namespace anim
