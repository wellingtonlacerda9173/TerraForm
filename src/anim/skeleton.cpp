#include "anim/skeleton.h"

#include "raymath.h"

namespace anim {

Joint operator*(const Joint& parent, const Joint& child) {
    return {QuaternionMultiply(parent.rotation, child.rotation), transform(parent, child.position)};
}

Joint inverse(const Joint& joint) {
    const Quaternion back = QuaternionInvert(joint.rotation);
    return {back, Vector3Negate(Vector3RotateByQuaternion(joint.position, back))};
}

Vector3 transform(const Joint& joint, Vector3 point) {
    return Vector3Add(joint.position, Vector3RotateByQuaternion(point, joint.rotation));
}

Matrix to_matrix(const Joint& joint) {
    Matrix m = QuaternionToMatrix(joint.rotation);
    m.m12 = joint.position.x;
    m.m13 = joint.position.y;
    m.m14 = joint.position.z;
    return m;
}

int Skeleton::bone(const char* name) const {
    for (int i = 0; i < count(); ++i)
        if (names[i] == name) return i;
    return -1;
}

const Socket* Skeleton::socket(const char* name) const {
    for (const Socket& socket : sockets)
        if (socket.name == name) return &socket;
    return nullptr;
}

void add_branch(const Skeleton& skeleton, Mask& mask, const char* root, float weight) {
    bool inside[kMaxBones] = {};
    const int first = skeleton.bone(root);
    for (int i = std::max(first, 0); first >= 0 && i < skeleton.count(); ++i) {
        inside[i] = i == first || (skeleton.parents[i] >= 0 && inside[skeleton.parents[i]]);
        if (inside[i]) mask.weight[i] = weight;
    }
}

Pose make_pose(const Skeleton& skeleton, std::initializer_list<BoneAngles> angles) {
    Pose pose = skeleton.rest;
    for (const BoneAngles& a : angles) rotate(pose, skeleton.bone(a.bone), a.degrees);
    return pose;
}

Quaternion from_degrees(Vector3 d) {
    const Quaternion flex = QuaternionFromAxisAngle({1, 0, 0}, d.x*DEG2RAD);
    const Quaternion side = QuaternionFromAxisAngle({0, 0, 1}, d.z*DEG2RAD);
    const Quaternion twist = QuaternionFromAxisAngle({0, 1, 0}, d.y*DEG2RAD);
    return QuaternionMultiply(QuaternionMultiply(flex, side), twist);
}

Quaternion blend(Quaternion a, Quaternion b, float t) {
    const float side = a.x*b.x + a.y*b.y + a.z*b.z + a.w*b.w < 0.0f ? -t : t;
    const float keep = 1.0f - t;
    return QuaternionNormalize({keep*a.x + side*b.x, keep*a.y + side*b.y, keep*a.z + side*b.z, keep*a.w + side*b.w});
}

static void blend(Joint& joint, const Joint& over, float t) {
    joint.rotation = blend(joint.rotation, over.rotation, t);
    joint.position = Vector3Lerp(joint.position, over.position, t);
}

void blend(Pose& pose, const Pose& over, float t) {
    if (t <= 0.0f) return;
    for (int i = 0; i < pose.count; ++i) blend(pose.local[i], over.local[i], t);
}

void blend(Pose& pose, const Pose& over, float t, const Mask& mask) {
    for (int i = 0; i < pose.count; ++i)
        if (t*mask.weight[i] > 0.0f) blend(pose.local[i], over.local[i], t*mask.weight[i]);
}

void rotate(Pose& pose, int bone, Vector3 degrees) {
    if (bone < 0) return;
    Quaternion& q = pose.local[bone].rotation;
    q = QuaternionNormalize(QuaternionMultiply(q, from_degrees(degrees)));
}

void to_model(const Skeleton& skeleton, const Pose& pose, Joint* out) { to_model(skeleton, pose, out, 0); }

void to_model(const Skeleton& skeleton, const Pose& pose, Joint* out, int bone) {
    for (int i = std::max(bone, 0); i < pose.count; ++i) {
        const int parent = skeleton.parents[i];
        out[i] = parent < 0 ? pose.local[i] : out[parent]*pose.local[i];
    }
}

}  // namespace anim
