#include "physics/jolt.h"
#include "physics/vehicle.h"

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Vehicle/VehicleCollisionTester.h>
#include <Jolt/Physics/Vehicle/VehicleConstraint.h>
#include <Jolt/Physics/Vehicle/WheeledVehicleController.h>

#include <algorithm>
#include <cmath>
#include <memory>

namespace physics {
namespace {

struct Vehicle {
    Body body = kNone;
    JPH::Ref<JPH::VehicleConstraint> constraint;
    std::vector<float> grip;
    std::vector<float> turn;        // somado aqui: o da Jolt volta a zero a cada volta
};
std::vector<std::unique_ptr<Vehicle>> s_vehicles;       // da simulacao atual; vehicles_forget_all() esvazia

Vehicle* find(Body body) {
    for (const auto& v : s_vehicles) if (v->body == body) return detail::body_of(body) ? v.get() : nullptr;
    return nullptr;
}

JPH::WheeledVehicleController* controller(Vehicle& v) { return static_cast<JPH::WheeledVehicleController*>(v.constraint->GetController()); }

void remove(Vehicle& v) {
    detail::system().RemoveStepListener(v.constraint);
    detail::system().RemoveConstraint(v.constraint);
}

}  // namespace

using namespace detail;

Body create_vehicle(const VehicleSpec& spec, const Pose& pose) {
    system();           // liga o alocador da Jolt antes da primeira forma
    JPH::StaticCompoundShapeSettings hull;
    for (const Box& box : spec.hull) hull.AddShape(to_jolt(box.center), JPH::Quat::sIdentity(), make_shape({Shape::Box, box.half, {}}));
    const JPH::Ref<JPH::Shape> body_shape = hull.Create().Get();
    const JPH::Vec3 shift = to_jolt(spec.center_of_mass) - body_shape->GetCenterOfMass();
    JPH::BodyCreationSettings settings(new JPH::OffsetCenterOfMassShape(body_shape, shift), to_jolt(pose.position), to_jolt(pose.rotation),
                                       JPH::EMotionType::Dynamic, (JPH::ObjectLayer)Layer::Vehicle);
    settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
    settings.mMassPropertiesOverride.mMass = spec.mass;
    settings.mFriction = 0.45f;
    settings.mRestitution = 0.02f;
    settings.mLinearDamping = spec.linear_damping;
    settings.mAngularDamping = spec.angular_damping;
    settings.mMotionQuality = JPH::EMotionQuality::LinearCast;
    JPH::Body* body = system().GetBodyInterfaceNoLock().CreateBody(settings);
    if (!body) return kNone;

    JPH::VehicleConstraintSettings vehicle;
    for (const WheelSpec& w : spec.wheels) {
        JPH::WheelSettingsWV* wheel = new JPH::WheelSettingsWV;
        wheel->mPosition = to_jolt(w.mount);
        wheel->mRadius = w.radius;
        wheel->mWidth = w.width;
        wheel->mSuspensionMinLength = w.travel_min;
        wheel->mSuspensionMaxLength = w.travel_max;
        wheel->mSuspensionSpring = JPH::SpringSettings(JPH::ESpringMode::FrequencyAndDamping, w.spring_hz, w.damping);
        wheel->mMaxSteerAngle = w.steer;
        wheel->mMaxBrakeTorque = w.brake;
        wheel->mMaxHandBrakeTorque = w.hand_brake;
        wheel->mInertia = 2.2f;
        wheel->mAngularDamping = 0.35f;
        // Pneu largo e mole: agarra bem parado e perde pouco escorregando.
        wheel->mLongitudinalFriction.mPoints = {{0.0f, 0.0f}, {0.08f, 1.25f}, {0.30f, 1.05f}};
        wheel->mLateralFriction.mPoints = {{0.0f, 0.0f}, {4.0f, 1.10f}, {20.0f, 0.90f}};
        vehicle.mWheels.push_back(wheel);
    }
    JPH::WheeledVehicleControllerSettings* drive_train = new JPH::WheeledVehicleControllerSettings;
    drive_train->mEngine.mMaxTorque = spec.torque;
    drive_train->mEngine.mMinRPM = 0.0f;
    drive_train->mEngine.mMaxRPM = spec.max_rpm;
    drive_train->mEngine.mInertia = 0.12f;
    drive_train->mEngine.mAngularDamping = 0.6f;
    drive_train->mEngine.mNormalizedTorque.mPoints = {{0.0f, 1.0f}, {0.45f, 1.0f}, {0.8f, 0.62f}, {1.0f, 0.30f}};
    drive_train->mTransmission.mGearRatios = {1.0f};
    drive_train->mTransmission.mReverseGearRatios = {-1.0f};
    drive_train->mTransmission.mClutchStrength = 40.0f;
    drive_train->mTransmission.mSwitchTime = 0.05f;
    drive_train->mTransmission.mClutchReleaseTime = 0.05f;
    drive_train->mTransmission.mSwitchLatency = 0.05f;
    const int pairs = (int)spec.wheels.size()/2;
    for (int p = 0; p < pairs; ++p) {
        JPH::VehicleDifferentialSettings differential;
        differential.mLeftWheel = 2*p;
        differential.mRightWheel = 2*p + 1;
        differential.mDifferentialRatio = spec.gear;
        differential.mLimitedSlipRatio = 1.25f;
        differential.mEngineTorqueRatio = 1.0f/(float)pairs;
        drive_train->mDifferentials.push_back(differential);
        JPH::VehicleAntiRollBar bar;
        bar.mLeftWheel = 2*p;
        bar.mRightWheel = 2*p + 1;
        // A Jolt 5.7 le o impulso da barra como velocidade da mola: sem esta conta ela sai umas 50 vezes mais
        // dura, e o carro pula parado na ladeira.
        const WheelSpec& w = spec.wheels[(size_t)(2*p)];
        const float omega = 2.0f*kPi*w.spring_hz, share = spec.mass/3.6f;
        bar.mStiffness = spec.anti_roll/(kStep*share*(2.0f*w.damping*omega + kStep*omega*omega));
        vehicle.mAntiRollBars.push_back(bar);
    }
    drive_train->mDifferentialLimitedSlipRatio = 1.25f;
    vehicle.mController = drive_train;

    auto made = std::make_unique<Vehicle>();
    made->body = adopt(body, true, 0.35f);
    made->constraint = new JPH::VehicleConstraint(*body, vehicle);
    made->constraint->SetVehicleCollisionTester(new JPH::VehicleCollisionTesterCastCylinder((JPH::ObjectLayer)Layer::Vehicle, 0.3f));
    made->grip.assign(spec.wheels.size(), 1.0f);
    made->turn.assign(spec.wheels.size(), 0.0f);
    const float most = 1.5f*spec.mass*kGravity/(float)spec.wheels.size()*kStep;
    controller(*made)->SetTireMaxImpulseCallback(
        // Em chao quebrado o atrito de uma roda empurra a mola de outra, que aumenta o atrito, e o carro pula
        // parado: a carga que conta para o atrito tem teto.
        [most](JPH::uint, float& along, float& across, float suspension, float friction_along, float friction_across, float, float, float) {
            along = friction_along*std::min(suspension, most);
            across = friction_across*std::min(suspension, most);
        });
    Vehicle* raw = made.get();
    made->constraint->SetCombineFriction([raw](JPH::uint wheel, float& along, float& across, const JPH::Body&, const JPH::SubShapeID&) {
        along *= raw->grip[wheel];
        across *= raw->grip[wheel];
    });
    system().AddConstraint(made->constraint);
    system().AddStepListener(made->constraint);
    s_vehicles.push_back(std::move(made));
    return raw->body;
}

void drive(Body vehicle, const VehicleInput& input) {
    Vehicle* v = find(vehicle);
    if (!v) return;
    controller(*v)->SetDriverInput(input.throttle, input.steer, input.brake, input.hand_brake);
    if (input.throttle != 0.0f || input.steer != 0.0f) wake(vehicle);
}

void set_motor(Body vehicle, float torque, float max_rpm) {
    Vehicle* v = find(vehicle);
    if (!v) return;
    controller(*v)->GetEngine().mMaxTorque = torque;
    controller(*v)->GetEngine().mMaxRPM = max_rpm;
}

void set_grip(Body vehicle, int wheel, float grip) {
    if (Vehicle* v = find(vehicle)) v->grip[(size_t)wheel] = grip;
}

std::vector<WheelState> wheels(Body vehicle) {
    std::vector<WheelState> out;
    Vehicle* v = find(vehicle);
    if (!v) return out;
    for (size_t i = 0; i < v->constraint->GetWheels().size(); ++i) {
        const JPH::WheelWV& wheel = *static_cast<const JPH::WheelWV*>(v->constraint->GetWheel((JPH::uint)i));
        const JPH::WheelSettings& settings = *wheel.GetSettings();
        WheelState state;
        state.hub = from_jolt(settings.mPosition + settings.mSuspensionDirection*wheel.GetSuspensionLength());
        state.turn = v->turn[i];
        state.steer = wheel.GetSteerAngle();
        state.spin = wheel.GetAngularVelocity();
        state.touching = wheel.HasContact();
        if (state.touching) {
            state.contact = from_jolt(wheel.GetContactPosition());
            state.normal = from_jolt(wheel.GetContactNormal());
            const JPH::Body& body = *body_of(vehicle);
            const JPH::Vec3 moving = body.GetPointVelocity(wheel.GetContactPosition());
            const float along = moving.Dot(wheel.GetContactLongitudinal()) - state.spin*settings.mRadius;
            state.slip = std::hypot(along, moving.Dot(wheel.GetContactLateral()));
            state.load = wheel.GetSuspensionLambda()/kStep;
        }
        out.push_back(state);
    }
    return out;
}

namespace detail {

void vehicles_after_tick() {
    for (const auto& v : s_vehicles) {
        if (!awake(v->body)) continue;
        for (size_t i = 0; i < v->turn.size(); ++i)
            v->turn[i] = std::remainder(v->turn[i] + v->constraint->GetWheel((JPH::uint)i)->GetAngularVelocity()*kStep, 2.0f*JPH::JPH_PI);
    }
}

void vehicle_body_leaving(Body body) {
    for (size_t i = 0; i < s_vehicles.size(); ++i) {
        if (s_vehicles[i]->body != body) continue;
        remove(*s_vehicles[i]);
        s_vehicles.erase(s_vehicles.begin() + (std::ptrdiff_t)i);
        return;
    }
}

void vehicles_forget_all() {
    for (const auto& v : s_vehicles) remove(*v);
    s_vehicles.clear();
}

}  // namespace detail
}  // namespace physics
