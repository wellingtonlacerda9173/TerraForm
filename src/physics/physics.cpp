#include "physics/jolt.h"

#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayerInterfaceTable.h>
#include <Jolt/Physics/Collision/BroadPhase/ObjectVsBroadPhaseLayerFilterTable.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/GroupFilterTable.h>
#include <Jolt/Physics/Collision/ObjectLayerPairFilterTable.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Constraints/SwingTwistConstraint.h>
#include <Jolt/RegisterTypes.h>

#include <algorithm>
#include <cmath>
#include <memory>

namespace physics {
namespace {

constexpr int kMaxBodies = 4096, kMaxPairs = 8192, kMaxContacts = 4096;
constexpr int kTempMemory = 12*1024*1024;

constexpr JPH::BroadPhaseLayer kFixed(0), kMoving(1);
constexpr JPH::ObjectLayer layer_of(Layer layer) { return (JPH::ObjectLayer)layer; }

// Quem bate em quem.
struct Layers {
    JPH::BroadPhaseLayerInterfaceTable broad{(int)Layer::Count, 2};
    JPH::ObjectLayerPairFilterTable pairs{(int)Layer::Count};
    std::unique_ptr<JPH::ObjectVsBroadPhaseLayerFilterTable> versus_broad;

    Layers() {
        for (int i = 0; i < (int)Layer::Count; ++i)
            broad.MapObjectToBroadPhaseLayer((JPH::ObjectLayer)i, i == (int)Layer::Ground ? kFixed : kMoving);
        for (const auto& [a, b] : {std::pair{Layer::Solid, Layer::Ground}, {Layer::Small, Layer::Ground}, {Layer::Vehicle, Layer::Ground},
                                   {Layer::Solid, Layer::Solid}, {Layer::Small, Layer::Small}, {Layer::Solid, Layer::Small},
                                   {Layer::Solid, Layer::Vehicle}, {Layer::Small, Layer::Vehicle}, {Layer::Small, Layer::Player}})
            pairs.EnableCollision(layer_of(a), layer_of(b));
        versus_broad = std::make_unique<JPH::ObjectVsBroadPhaseLayerFilterTable>(broad, 2, pairs, (int)Layer::Count);
    }
};

// Uma vez por processo: a Jolt guarda isto em variaveis globais dela.
void start_library() {
    static const bool started = [] {
        JPH::RegisterDefaultAllocator();
        JPH::Factory::sInstance = new JPH::Factory();
        JPH::RegisterTypes();
        return true;
    }();
    (void)started;
}

struct Tracked {
    Body body = kNone;
    Pose previous, current;
    float float_factor = 0.5f;
};

struct Joint {
    JPH::Ref<JPH::Constraint> constraint;
    Body a, b;
};

struct Simulation {
    Layers layers;
    JPH::TempAllocatorImpl temp{kTempMemory};
    JPH::JobSystemSingleThreaded jobs{JPH::cMaxPhysicsJobs};
    JPH::PhysicsSystem system;
    std::vector<Tracked> tracked = std::vector<Tracked>(kMaxBodies);    // pelo indice do corpo
    std::vector<Body> active, moved;
    std::vector<Joint> joints;
    Body player = kNone;
    bool player_present = false;
    float accumulator = 0.0f, alpha = 1.0f;

    Simulation() {
        system.Init(kMaxBodies, 0, kMaxPairs, kMaxContacts, layers.broad, *layers.versus_broad, layers.pairs);
        system.SetGravity({0.0f, -kGravity, 0.0f});
    }
};
std::unique_ptr<Simulation> s_simulation;       // refeito a cada mundo; nao e' estado que se copie
uint32_t s_generation = 0;

Simulation& simulation() {
    if (!s_simulation) {
        start_library();
        s_simulation = std::make_unique<Simulation>();
    }
    return *s_simulation;
}

Tracked& tracked(Body body) { return simulation().tracked[detail::id_of(body).GetIndex()]; }

JPH::BodyInterface& bodies() { return simulation().system.GetBodyInterfaceNoLock(); }

float smallest(const Vec3& v) { return std::min({v.x, v.y, v.z}); }

template <class Settings>
JPH::Ref<JPH::Shape> build(const Settings& settings) {
    const JPH::ShapeSettings::ShapeResult result = settings.Create();
    return result.IsValid() ? result.Get() : JPH::Ref<JPH::Shape>(new JPH::SphereShape(0.1f));
}

class OnlyLayer final : public JPH::ObjectLayerFilter {
public:
    explicit OnlyLayer(Layer layer) : m_layer(layer_of(layer)) {}
    bool ShouldCollide(JPH::ObjectLayer layer) const override { return layer == m_layer; }

private:
    JPH::ObjectLayer m_layer;
};

class NotPlayer final : public JPH::ObjectLayerFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer layer) const override { return layer != layer_of(Layer::Player); }
};

}  // namespace

// ============= Contas =============
Vec3 rotate(const Quat& q, const Vec3& v) {
    const Vec3 u{q.x, q.y, q.z};
    const Vec3 t = vec3_scale(vec3_cross(u, v), 2.0f);
    return vec3_add(v, vec3_add(vec3_scale(t, q.w), vec3_cross(u, t)));
}

Quat multiply(const Quat& a, const Quat& b) {
    return {a.w*b.x + a.x*b.w + a.y*b.z - a.z*b.y, a.w*b.y - a.x*b.z + a.y*b.w + a.z*b.x,
            a.w*b.z + a.x*b.y - a.y*b.x + a.z*b.w, a.w*b.w - a.x*b.x - a.y*b.y - a.z*b.z};
}

Quat conjugate(const Quat& q) { return {-q.x, -q.y, -q.z, q.w}; }

Quat turn(const Vec3& axis, float radians) {
    const Vec3 n = vec3_scale(vec3_normalize(axis), std::sin(0.5f*radians));
    return {n.x, n.y, n.z, std::cos(0.5f*radians)};
}

Quat slerp(const Quat& a, const Quat& b, float t) {
    // Entre dois passos o angulo e' pequeno: a media normalizada basta.
    const float side = a.x*b.x + a.y*b.y + a.z*b.z + a.w*b.w < 0.0f ? -1.0f : 1.0f;
    const Quat q{a.x + (side*b.x - a.x)*t, a.y + (side*b.y - a.y)*t, a.z + (side*b.z - a.z)*t, a.w + (side*b.w - a.w)*t};
    const float length = std::sqrt(q.x*q.x + q.y*q.y + q.z*q.z + q.w*q.w);
    return length > 1e-6f ? Quat{q.x/length, q.y/length, q.z/length, q.w/length} : Quat{};
}

Vec3 to_world(const Pose& pose, const Vec3& local) { return vec3_add(pose.position, rotate(pose.rotation, local)); }

// ============= Corpos =============
namespace detail {

JPH::PhysicsSystem& system() { return simulation().system; }

JPH::Body* body_of(Body body) {
    if (body == kNone || !s_simulation) return nullptr;
    return s_simulation->system.GetBodyLockInterfaceNoLock().TryGetBody(id_of(body));
}

Body adopt(JPH::Body* body, bool awake, float float_factor) {
    if (!body) return kNone;
    bodies().AddBody(body->GetID(), awake ? JPH::EActivation::Activate : JPH::EActivation::DontActivate);
    const Body id = body->GetID().GetIndexAndSequenceNumber();
    const Pose at{from_jolt(body->GetPosition()), from_jolt(body->GetRotation())};
    tracked(id) = {id, at, at, float_factor};
    return id;
}

JPH::Ref<JPH::Shape> make_shape(const Shape& shape) {
    const float skin = std::min(0.05f, 0.2f*smallest(shape.half));
    switch (shape.kind) {
        case Shape::Sphere:   return new JPH::SphereShape(shape.half.x);
        case Shape::Cylinder: return build(JPH::CylinderShapeSettings(shape.half.y, shape.half.x, std::min(0.05f, 0.2f*std::min(shape.half.x, shape.half.y))));
        case Shape::Capsule:  return build(JPH::CapsuleShapeSettings(shape.half.y, shape.half.x));
        case Shape::Hull: {
            JPH::Array<JPH::Vec3> points;
            for (const Vec3& p : shape.points) points.push_back(to_jolt(p));
            return build(JPH::ConvexHullShapeSettings(points, 0.02f));
        }
        default:              return build(JPH::BoxShapeSettings(to_jolt(shape.half), skin));
    }
}

}  // namespace detail

using namespace detail;

Body create(const BodyDef& def) {
    simulation();       // antes de qualquer forma: e' ela que liga o alocador da Jolt
    JPH::BodyCreationSettings settings(make_shape(def.shape), to_jolt(def.pose.position), to_jolt(def.pose.rotation),
                                       JPH::EMotionType::Dynamic, layer_of(def.layer));
    settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
    settings.mMassPropertiesOverride.mMass = def.mass;
    settings.mFriction = def.friction;
    settings.mRestitution = def.bounce;
    settings.mLinearDamping = def.linear_damping;
    settings.mAngularDamping = def.angular_damping;
    settings.mLinearVelocity = to_jolt(def.velocity);
    settings.mAngularVelocity = to_jolt(def.spin);
    settings.mMotionQuality = JPH::EMotionQuality::LinearCast;      // o relevo e' uma casca sem espessura
    settings.mEnhancedInternalEdgeRemoval = def.layer == Layer::Solid;
    return adopt(bodies().CreateBody(settings), !def.asleep, def.float_factor);
}

void destroy(Body body) {
    if (!body_of(body)) return;
    vehicle_body_leaving(body);
    std::vector<Joint>& joints = simulation().joints;
    for (size_t i = joints.size(); i-- > 0;) {
        if (joints[i].a != body && joints[i].b != body) continue;
        simulation().system.RemoveConstraint(joints[i].constraint);
        joints.erase(joints.begin() + (std::ptrdiff_t)i);
    }
    bodies().RemoveBody(id_of(body));
    bodies().DestroyBody(id_of(body));
    tracked(body).body = kNone;
}

bool alive(Body body) { return body_of(body) != nullptr; }
bool awake(Body body) { const JPH::Body* b = body_of(body); return b && b->IsActive(); }
void wake(Body body) { if (body_of(body)) bodies().ActivateBody(id_of(body)); }

void wake_area(const Vec3& low, const Vec3& high) {
    if (!s_simulation) return;
    const OnlyLayer solids(Layer::Solid), small(Layer::Small), vehicles(Layer::Vehicle);
    for (const OnlyLayer* only : {&solids, &small, &vehicles})
        bodies().ActivateBodiesInAABox(JPH::AABox(to_jolt(low), to_jolt(high)), {}, *only);
}

Pose pose(Body body) {
    const JPH::Body* b = body_of(body);
    return b ? Pose{from_jolt(b->GetPosition()), from_jolt(b->GetRotation())} : Pose{};
}

Pose render_pose(Body body) {
    if (!body_of(body)) return {};
    const Tracked& t = tracked(body);
    const float alpha = simulation().alpha;
    return {vec3_add(t.previous.position, vec3_scale(vec3_sub(t.current.position, t.previous.position), alpha)),
            slerp(t.previous.rotation, t.current.rotation, alpha)};
}

void place(Body body, const Pose& pose) {
    if (!body_of(body)) return;
    bodies().SetPositionAndRotation(id_of(body), to_jolt(pose.position), to_jolt(pose.rotation), JPH::EActivation::Activate);
    tracked(body).previous = tracked(body).current = pose;
}

Vec3 velocity(Body body) { const JPH::Body* b = body_of(body); return b ? from_jolt(b->GetLinearVelocity()) : Vec3{}; }
Vec3 spin(Body body) { const JPH::Body* b = body_of(body); return b ? from_jolt(b->GetAngularVelocity()) : Vec3{}; }

void set_velocity(Body body, const Vec3& linear, const Vec3& angular) {
    if (body_of(body)) bodies().SetLinearAndAngularVelocity(id_of(body), to_jolt(linear), to_jolt(angular));
}

void impulse(Body body, const Vec3& newton_seconds, const Vec3& at) {
    if (body_of(body)) bodies().AddImpulse(id_of(body), to_jolt(newton_seconds), to_jolt(at));
}

float mass(Body body) {
    const JPH::Body* b = body_of(body);
    return b && b->IsDynamic() ? 1.0f/b->GetMotionProperties()->GetInverseMass() : 0.0f;
}

// ============= Cenario =============
Body create_mesh(const Vec3& origin, const std::vector<Vec3>& vertices, const std::vector<uint32_t>& triangles) {
    simulation();
    JPH::VertexList points;
    points.reserve(vertices.size());
    for (const Vec3& v : vertices) points.push_back({v.x, v.y, v.z});
    JPH::IndexedTriangleList faces;
    faces.reserve(triangles.size()/3);
    for (size_t i = 0; i + 2 < triangles.size(); i += 3) faces.push_back({triangles[i], triangles[i + 1], triangles[i + 2], 0});
    JPH::MeshShapeSettings mesh(std::move(points), std::move(faces));
    mesh.mBuildQuality = JPH::MeshShapeSettings::EBuildQuality::FavorBuildSpeed;
    JPH::BodyCreationSettings settings(build(mesh), to_jolt(origin), JPH::Quat::sIdentity(), JPH::EMotionType::Static, layer_of(Layer::Ground));
    settings.mFriction = 0.9f;
    return adopt(bodies().CreateBody(settings), false, 0.0f);
}

Body create_boxes(const std::vector<Box>& boxes, const std::vector<Shape>& hulls) {
    if (boxes.empty() && hulls.empty()) return kNone;
    simulation();
    const Vec3 origin = boxes.empty() ? hulls.front().points.front() : boxes.front().center;
    JPH::StaticCompoundShapeSettings compound;
    for (const Box& box : boxes)
        compound.AddShape(to_jolt(vec3_sub(box.center, origin)), JPH::Quat::sIdentity(), make_shape({Shape::Box, box.half, {}}));
    for (const Shape& hull : hulls) {
        Shape local = hull;
        for (Vec3& p : local.points) p = vec3_sub(p, origin);
        compound.AddShape(JPH::Vec3::sZero(), JPH::Quat::sIdentity(), make_shape(local));
    }
    JPH::BodyCreationSettings settings(build(compound), to_jolt(origin), JPH::Quat::sIdentity(), JPH::EMotionType::Static, layer_of(Layer::Ground));
    settings.mFriction = 0.8f;
    return adopt(bodies().CreateBody(settings), false, 0.0f);
}

// ============= Corpo articulado =============
std::vector<Body> ragdoll_spawn(const std::vector<Bone>& bones, const Vec3& velocity) {
    simulation();
    // Osso e pai se tocam na junta: sem o filtro eles se repeliriam para sempre.
    const JPH::Ref<JPH::GroupFilterTable> family = new JPH::GroupFilterTable((JPH::uint)bones.size());
    for (size_t i = 0; i < bones.size(); ++i)
        if (bones[i].parent >= 0) family->DisableCollision((JPH::CollisionGroup::SubGroupID)i, (JPH::CollisionGroup::SubGroupID)bones[i].parent);
    static uint32_t groups = 0;     // so' separa um corpo do outro; nao entra em nenhuma conta

    std::vector<Body> out;
    ++groups;
    for (size_t i = 0; i < bones.size(); ++i) {
        const Bone& bone = bones[i];
        const Vec3 along = vec3_sub(bone.b, bone.a);
        const float length = vec3_length(along);
        const JPH::Vec3 up = length > 1e-4f ? to_jolt(vec3_scale(along, 1.0f/length)) : JPH::Vec3::sAxisY();
        BodyDef def;
        def.shape.kind = Shape::Capsule;
        def.shape.half = {bone.radius, std::max(0.01f, 0.5f*length - bone.radius), 0.0f};
        def.pose = {vec3_scale(vec3_add(bone.a, bone.b), 0.5f), from_jolt(JPH::Quat::sFromTo(JPH::Vec3::sAxisY(), up))};
        def.mass = bone.mass;
        def.velocity = velocity;
        def.friction = 0.9f;
        def.angular_damping = 0.6f;
        def.float_factor = 0.9f;
        out.push_back(create(def));
        JPH::Body* body = body_of(out.back());
        if (!body) continue;
        body->SetCollisionGroup(JPH::CollisionGroup(family, groups, (JPH::CollisionGroup::SubGroupID)i));
        if (bone.parent < 0 || !body_of(out[(size_t)bone.parent])) continue;

        JPH::SwingTwistConstraintSettings joint;
        joint.mPosition1 = joint.mPosition2 = to_jolt(bone.a);
        joint.mTwistAxis1 = joint.mTwistAxis2 = up;
        joint.mPlaneAxis1 = joint.mPlaneAxis2 = up.GetNormalizedPerpendicular();
        joint.mNormalHalfConeAngle = joint.mPlaneHalfConeAngle = bone.swing;
        joint.mTwistMinAngle = -bone.twist;
        joint.mTwistMaxAngle = bone.twist;
        joint.mMaxFrictionTorque = 0.6f*bone.mass;
        const JPH::Ref<JPH::Constraint> made = joint.Create(*body_of(out[(size_t)bone.parent]), *body);
        simulation().system.AddConstraint(made);
        simulation().joints.push_back({made, out[(size_t)bone.parent], out.back()});
    }
    return out;
}

// ============= Consultas =============
bool raycast(const Vec3& from, const Vec3& to, RayHit& hit) {
    if (!s_simulation) return false;
    const JPH::RRayCast ray(to_jolt(from), to_jolt(vec3_sub(to, from)));
    JPH::RayCastResult result;
    if (!simulation().system.GetNarrowPhaseQueryNoLock().CastRay(ray, result, {}, NotPlayer())) return false;
    hit.fraction = result.mFraction;
    hit.point = from_jolt(ray.GetPointOnRay(result.mFraction));
    hit.body = result.mBodyID.GetIndexAndSequenceNumber();
    hit.normal = from_jolt(body_of(hit.body)->GetWorldSpaceSurfaceNormal(result.mSubShapeID2, to_jolt(hit.point)));
    return true;
}

void explosion(const Vec3& center, float radius, float force) {
    if (!s_simulation || radius <= 0.0f) return;
    JPH::AllHitCollisionCollector<JPH::CollideShapeBodyCollector> found;
    simulation().system.GetBroadPhaseQuery().CollideSphere(to_jolt(center), radius, found, JPH::SpecifiedBroadPhaseLayerFilter(kMoving), NotPlayer());
    std::sort(found.mHits.begin(), found.mHits.end());
    for (const JPH::BodyID id : found.mHits) {
        const Body body = id.GetIndexAndSequenceNumber();
        const JPH::Body* target = body_of(body);
        if (!target || !target->IsDynamic()) continue;
        const Vec3 middle = from_jolt(target->GetCenterOfMassPosition());
        Vec3 away = vec3_sub(middle, center);
        const float distance = vec3_length(away);
        const float fall = clamp01(1.0f - distance/radius);
        if (fall <= 0.0f) continue;
        away = vec3_normalize({away.x, std::max(away.y, 0.0f) + 0.45f*std::max(distance, 0.2f), away.z});
        constexpr float kFastest = 16.0f;       // m/s: estilhaco leve nao vira projetil
        const float strength = std::min(force*fall, kFastest*mass(body));
        // Fora do centro de massa: o corpo sai girando.
        const Vec3 at = vec3_add(middle, {0.0f, -0.06f, 0.0f});
        wake(body);
        impulse(body, vec3_scale(away, strength), at);
    }
}

std::vector<Overlap> overlaps(const Vec3& foot, float radius, float height, Layer layer) {
    std::vector<Overlap> out;
    if (!s_simulation) return out;
    const float straight = std::max(0.05f, 0.5f*height - radius);
    const JPH::Ref<JPH::Shape> capsule = new JPH::CapsuleShape(straight, radius);
    const JPH::RVec3 center(foot.x, foot.y + 0.5f*height, foot.z);
    JPH::AllHitCollisionCollector<JPH::CollideShapeCollector> found;
    JPH::CollideShapeSettings settings;
    simulation().system.GetNarrowPhaseQueryNoLock().CollideShape(capsule, JPH::Vec3::sReplicate(1.0f), JPH::RMat44::sTranslation(center), settings,
                                                                 center, found, {}, OnlyLayer(layer));
    found.Sort();
    for (const JPH::CollideShapeResult& hit : found.mHits) {
        const JPH::Vec3 axis = hit.mPenetrationAxis.NormalizedOr(JPH::Vec3::sAxisX());
        out.push_back({hit.mBodyID2.GetIndexAndSequenceNumber(), from_jolt(axis*-hit.mPenetrationDepth), from_jolt(center + hit.mContactPointOn2)});
    }
    return out;
}

// ============= Passo =============
int advance(float frame_dt) {
    Simulation& s = simulation();
    constexpr int kMostSteps = 5;           // abaixo de 12 quadros por segundo o tempo da fisica atrasa
    s.accumulator = std::min(s.accumulator + frame_dt, (float)kMostSteps*kStep);
    constexpr float kRounding = 1e-5f;
    int steps = 0;
    while (s.accumulator >= kStep - kRounding) {
        s.accumulator = std::max(0.0f, s.accumulator - kStep);
        ++steps;
    }
    // Quadro que cai em cima do passo desenha o passo, sem atraso.
    s.alpha = s.accumulator < kRounding ? 1.0f : clamp01(s.accumulator/kStep);
    return steps;
}

void tick() {
    Simulation& s = simulation();
    for (const Body body : s.moved) tracked(body).previous = tracked(body).current;
    s.system.Update(kStep, 1, &s.temp, &s.jobs);
    vehicles_after_tick();

    JPH::BodyIDVector ids;
    s.system.GetActiveBodies(JPH::EBodyType::RigidBody, ids);
    std::vector<Body> now;
    for (const JPH::BodyID id : ids) {
        const Body body = id.GetIndexAndSequenceNumber();
        if (body != s.player) now.push_back(body);
    }
    std::sort(now.begin(), now.end());
    // Quem adormeceu agora ainda andou neste passo.
    std::vector<Body> moved = now;
    for (const Body body : s.active)
        if (alive(body) && !std::binary_search(now.begin(), now.end(), body)) moved.push_back(body);
    for (const Body body : moved) tracked(body).current = pose(body);
    s.active = std::move(now);
    s.moved = std::move(moved);
}

const std::vector<Body>& active() {
    Simulation& s = simulation();
    s.active.erase(std::remove_if(s.active.begin(), s.active.end(), [](Body body) { return !alive(body); }), s.active.end());
    s.moved.erase(std::remove_if(s.moved.begin(), s.moved.end(), [](Body body) { return !alive(body); }), s.moved.end());
    return s.active;
}

void buoyancy(Body body, float surface_y, float factor, float drag) {
    JPH::Body* b = body_of(body);
    if (!b || !b->IsActive() || !b->IsDynamic()) return;
    if (factor <= 0.0f) factor = tracked(body).float_factor;
    const JPH::Vec3 at = b->GetCenterOfMassPosition();
    b->ApplyBuoyancyImpulse(JPH::RVec3(at.GetX(), surface_y, at.GetZ()), JPH::Vec3::sAxisY(), factor, drag, 0.5f*drag, JPH::Vec3::sZero(),
                            simulation().system.GetGravity(), kStep);
}

void move_player(bool present, const Vec3& foot, float radius, float height) {
    Simulation& s = simulation();
    const JPH::RVec3 center(foot.x, foot.y + 0.5f*height, foot.z);
    if (s.player == kNone) {
        JPH::BodyCreationSettings settings(new JPH::CapsuleShape(0.5f*height - radius, radius), center, JPH::Quat::sIdentity(),
                                           JPH::EMotionType::Kinematic, layer_of(Layer::Player));
        settings.mFriction = 0.4f;
        JPH::Body* body = bodies().CreateBody(settings);
        if (!body) return;
        s.player = body->GetID().GetIndexAndSequenceNumber();
    }
    const JPH::BodyID id = id_of(s.player);
    if (present != s.player_present) {
        if (present) {
            bodies().SetPosition(id, center, JPH::EActivation::DontActivate);
            bodies().AddBody(id, JPH::EActivation::DontActivate);
        } else {
            bodies().RemoveBody(id);
        }
        s.player_present = present;
    }
    if (!present) return;
    const float moved = (center - bodies().GetPosition(id)).Length();
    constexpr float kTeleport = 1.5f;
    if (moved > kTeleport) {
        bodies().SetPosition(id, center, JPH::EActivation::DontActivate);
        bodies().SetLinearVelocity(id, JPH::Vec3::sZero());
    } else if (moved > 1e-4f) {
        bodies().MoveKinematic(id, center, JPH::Quat::sIdentity(), kStep);
    } else if (bodies().IsActive(id)) {
        bodies().SetLinearVelocity(id, JPH::Vec3::sZero());
    }
}

void reset() {
    ++s_generation;
    if (!s_simulation) return;
    vehicles_forget_all();
    for (const Joint& joint : s_simulation->joints) s_simulation->system.RemoveConstraint(joint.constraint);
    s_simulation.reset();
}

uint32_t generation() { return s_generation; }
int body_count() { return s_simulation ? (int)s_simulation->system.GetNumBodies() : 0; }

}  // namespace physics
