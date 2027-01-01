#pragma once

// Interno a src/physics/: a unica porta de entrada dos cabecalhos da Jolt.

#include <Jolt/Jolt.h>

#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include "physics/physics.h"

namespace physics::detail {

JPH::PhysicsSystem& system();
JPH::Body* body_of(Body body);          // nullptr se nao existe mais; o passo e' numa thread so', sem trava
Body adopt(JPH::Body* body, bool awake, float float_factor);   // poe no mundo e passa a acompanhar

inline JPH::Vec3 to_jolt(const Vec3& v) { return {v.x, v.y, v.z}; }
inline JPH::Quat to_jolt(const Quat& q) { return JPH::Quat(q.x, q.y, q.z, q.w).Normalized(); }
inline Vec3 from_jolt(JPH::Vec3Arg v) { return {v.GetX(), v.GetY(), v.GetZ()}; }
inline Quat from_jolt(JPH::QuatArg q) { return {q.GetX(), q.GetY(), q.GetZ(), q.GetW()}; }
inline JPH::BodyID id_of(Body body) { return JPH::BodyID(body); }

JPH::Ref<JPH::Shape> make_shape(const Shape& shape);

// Veiculos (vehicle.cpp): depois de cada passo, e antes de o corpo ou o mundo sumir.
void vehicles_after_tick();
void vehicle_body_leaving(Body body);
void vehicles_forget_all();

}  // namespace physics::detail
