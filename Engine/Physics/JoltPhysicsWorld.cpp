#include "Engine/Physics/JoltPhysicsWorld.h"

#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Constraints/SwingTwistConstraint.h>

#include <algorithm>
#include <cmath>
#include <mutex>
#include <utility>
#include <vector>

namespace meshy {
namespace {

constexpr JPH::ObjectLayer kStaticLayer = 0;
constexpr JPH::ObjectLayer kMovingLayer = 1;

class MeshyBroadPhaseLayers final : public JPH::BroadPhaseLayerInterface {
public:
    JPH::uint GetNumBroadPhaseLayers() const override { return 2; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer layer) const override {
        return JPH::BroadPhaseLayer(layer == kStaticLayer ? 0 : 1);
    }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer layer) const override {
        return layer == JPH::BroadPhaseLayer(0) ? "STATIC" : "MOVING";
    }
#endif
};

class MeshyObjectVsBroadPhase final : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer layer, JPH::BroadPhaseLayer broadPhase) const override {
        return layer == kMovingLayer || broadPhase == JPH::BroadPhaseLayer(1);
    }
};

class MeshyObjectLayerPair final : public JPH::ObjectLayerPairFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer first, JPH::ObjectLayer second) const override {
        return first == kMovingLayer || second == kMovingLayer;
    }
};

void initializeJoltTypes() {
    static std::once_flag initialized;
    std::call_once(initialized, [] {
        JPH::RegisterDefaultAllocator();
        JPH::Factory::sInstance = new JPH::Factory();
        JPH::RegisterTypes();
    });
}

JPH::Vec3 toJolt(Vec3 value) { return {value.x, value.y, value.z}; }
Vec3 fromJolt(JPH::Vec3 value) { return {value.GetX(), value.GetY(), value.GetZ()}; }
JPH::Quat toJolt(Quat value) {
    const Quat q = normalized(value);
    return {q.x, q.y, q.z, q.w};
}
Quat fromJolt(JPH::Quat value) {
    return normalized({value.GetX(), value.GetY(), value.GetZ(), value.GetW()});
}

} // namespace

struct JoltPhysicsWorld::Impl {
    struct Slot {
        JPH::BodyID body;
        std::uint32_t generation = 0;
        bool alive = false;
    };
    struct RagdollSlot {
        std::vector<JPH::BodyID> bodies;
        std::vector<JPH::Ref<JPH::SwingTwistConstraint>> joints;
        std::uint32_t generation = 0;
        bool alive = false;
    };

    MeshyBroadPhaseLayers broadPhaseLayers;
    MeshyObjectVsBroadPhase objectVsBroadPhase;
    MeshyObjectLayerPair objectLayerPair;
    JPH::PhysicsSystem system;
    std::unique_ptr<JPH::TempAllocatorImpl> tempAllocator;
    JPH::JobSystemSingleThreaded jobSystem;
    std::vector<Slot> slots;
    std::vector<std::uint32_t> freeSlots;
    std::vector<RagdollSlot> ragdolls;
    std::vector<std::uint32_t> freeRagdolls;
    bool initialized = false;

    bool valid(JoltBodyHandle handle) const {
        return handle.index < slots.size() && slots[handle.index].alive &&
               slots[handle.index].generation == handle.generation;
    }
};

JoltPhysicsWorld::JoltPhysicsWorld() : impl_(std::make_unique<Impl>()) {}
JoltPhysicsWorld::~JoltPhysicsWorld() { shutdown(); }
JoltPhysicsWorld::JoltPhysicsWorld(JoltPhysicsWorld&&) noexcept = default;
JoltPhysicsWorld& JoltPhysicsWorld::operator=(JoltPhysicsWorld&&) noexcept = default;

bool JoltPhysicsWorld::initialize(Vec3 gravity) {
    if (!impl_) impl_ = std::make_unique<Impl>();
    if (impl_->initialized) return true;
    if (!std::isfinite(gravity.x) || !std::isfinite(gravity.y) || !std::isfinite(gravity.z))
        return false;

    initializeJoltTypes();
    impl_->tempAllocator = std::make_unique<JPH::TempAllocatorImpl>(4 * 1024 * 1024);
    impl_->jobSystem.Init(2048);
    impl_->system.Init(4096, 0, 8192, 4096, impl_->broadPhaseLayers,
                       impl_->objectVsBroadPhase, impl_->objectLayerPair);
    impl_->system.SetGravity(toJolt(gravity));
    impl_->initialized = true;
    return true;
}

void JoltPhysicsWorld::shutdown() {
    if (!impl_ || !impl_->initialized) return;
    JPH::BodyInterface& bodies = impl_->system.GetBodyInterface();
    for (auto& slot : impl_->slots) {
        if (!slot.alive) continue;
        bodies.RemoveBody(slot.body);
        bodies.DestroyBody(slot.body);
        slot.alive = false;
        ++slot.generation;
    }
    for (auto& ragdoll : impl_->ragdolls) {
        if (!ragdoll.alive) continue;
        for (const auto& joint : ragdoll.joints)
            impl_->system.RemoveConstraint(joint.GetPtr());
        ragdoll.joints.clear();
        for (const auto& body : ragdoll.bodies) {
            bodies.RemoveBody(body);
            bodies.DestroyBody(body);
        }
        ragdoll.alive = false;
        ++ragdoll.generation;
    }
    impl_->slots.clear();
    impl_->freeSlots.clear();
    impl_->ragdolls.clear();
    impl_->freeRagdolls.clear();
    impl_->initialized = false;
}

bool JoltPhysicsWorld::isInitialized() const {
    return impl_ && impl_->initialized;
}

void JoltPhysicsWorld::step(float deltaSeconds) {
    if (!isInitialized() || !std::isfinite(deltaSeconds) || deltaSeconds <= 0.0f) return;
    const float dt = std::clamp(deltaSeconds, 1.0f / 1000.0f, 1.0f / 15.0f);
    if (!impl_->tempAllocator) return;
    impl_->system.Update(dt, 1, impl_->tempAllocator.get(), &impl_->jobSystem);
}

JoltBodyHandle JoltPhysicsWorld::createBox(Vec3 position, Vec3 halfExtents, float mass,
                                           float friction, float restitution, bool useGravity) {
    if (!isInitialized() || !std::isfinite(position.x) || !std::isfinite(position.y) ||
        !std::isfinite(position.z) || !std::isfinite(mass)) return {};

    halfExtents = {std::max(std::abs(halfExtents.x), 0.001f),
                   std::max(std::abs(halfExtents.y), 0.001f),
                   std::max(std::abs(halfExtents.z), 0.001f)};
    JPH::BoxShapeSettings shapeSettings(toJolt(halfExtents));
    auto shapeResult = shapeSettings.Create();
    if (shapeResult.HasError()) return {};
    JPH::ShapeRefC shape = shapeResult.Get();

    const bool isStatic = mass <= 0.0f;
    JPH::BodyCreationSettings settings(shape, JPH::RVec3(position.x, position.y, position.z),
        JPH::Quat::sIdentity(), isStatic ? JPH::EMotionType::Static : JPH::EMotionType::Dynamic,
        isStatic ? kStaticLayer : kMovingLayer);
    settings.mFriction = std::max(0.0f, friction);
    settings.mRestitution = std::clamp(restitution, 0.0f, 1.0f);
    settings.mGravityFactor = useGravity && !isStatic ? 1.0f : 0.0f;
    if (!isStatic) settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
    if (!isStatic) settings.mMassPropertiesOverride.mMass = std::max(mass, 0.001f);

    JPH::BodyInterface& bodies = impl_->system.GetBodyInterface();
    const JPH::BodyID body = bodies.CreateAndAddBody(settings,
        isStatic ? JPH::EActivation::DontActivate : JPH::EActivation::Activate);
    if (body.IsInvalid()) return {};

    std::uint32_t index;
    if (impl_->freeSlots.empty()) {
        index = static_cast<std::uint32_t>(impl_->slots.size());
        impl_->slots.push_back({});
    } else {
        index = impl_->freeSlots.back();
        impl_->freeSlots.pop_back();
    }
    auto& slot = impl_->slots[index];
    slot.body = body;
    slot.alive = true;
    return {index, slot.generation};
}

bool JoltPhysicsWorld::destroyBody(JoltBodyHandle handle) {
    if (!isInitialized() || !impl_->valid(handle)) return false;
    auto& slot = impl_->slots[handle.index];
    JPH::BodyInterface& bodies = impl_->system.GetBodyInterface();
    bodies.RemoveBody(slot.body);
    bodies.DestroyBody(slot.body);
    slot.alive = false;
    ++slot.generation;
    impl_->freeSlots.push_back(handle.index);
    return true;
}

bool JoltPhysicsWorld::setTransform(JoltBodyHandle handle, Vec3 position, Quat rotation) {
    if (!isInitialized() || !impl_->valid(handle) ||
        !std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z))
        return false;
    impl_->system.GetBodyInterface().SetPositionAndRotation(
        impl_->slots[handle.index].body, JPH::RVec3(position.x, position.y, position.z),
        toJolt(rotation), JPH::EActivation::Activate);
    return true;
}

bool JoltPhysicsWorld::getTransform(JoltBodyHandle handle, Vec3& position, Quat& rotation) const {
    if (!isInitialized() || !impl_->valid(handle)) return false;
    JPH::RVec3 p;
    JPH::Quat q;
    impl_->system.GetBodyInterface().GetPositionAndRotation(impl_->slots[handle.index].body, p, q);
    position = {static_cast<float>(p.GetX()), static_cast<float>(p.GetY()), static_cast<float>(p.GetZ())};
    rotation = fromJolt(q);
    return true;
}

bool JoltPhysicsWorld::setLinearVelocity(JoltBodyHandle handle, Vec3 velocity) {
    if (!isInitialized() || !impl_->valid(handle) ||
        !std::isfinite(velocity.x) || !std::isfinite(velocity.y) || !std::isfinite(velocity.z))
        return false;
    impl_->system.GetBodyInterface().SetLinearVelocity(impl_->slots[handle.index].body, toJolt(velocity));
    return true;
}

bool JoltPhysicsWorld::addImpulse(JoltBodyHandle handle, Vec3 impulse) {
    if (!isInitialized() || !impl_->valid(handle) ||
        !std::isfinite(impulse.x) || !std::isfinite(impulse.y) || !std::isfinite(impulse.z))
        return false;
    impl_->system.GetBodyInterface().AddImpulse(impl_->slots[handle.index].body, toJolt(impulse));
    return true;
}


JoltRagdollHandle JoltPhysicsWorld::createRagdoll(const JoltRagdollDefinition& definition) {
    if (!isInitialized() || definition.segments.empty() || definition.segments.size() > 256 ||
        !std::isfinite(definition.motorFrequency) || !std::isfinite(definition.motorDamping) ||
        !std::isfinite(definition.motorTorque) || definition.motorFrequency < 0.1f ||
        definition.motorDamping < 0.0f || definition.motorTorque < 0.1f)
        return {};
    for (std::size_t i = 0; i < definition.segments.size(); ++i) {
        const auto& segment = definition.segments[i];
        if (segment.parentIndex < -1 ||
            segment.parentIndex >= static_cast<std::int32_t>(definition.segments.size()) ||
            segment.parentIndex == static_cast<std::int32_t>(i) ||
            !std::isfinite(segment.position.x) || !std::isfinite(segment.position.y) ||
            !std::isfinite(segment.position.z) || !std::isfinite(segment.jointAnchor.x) ||
            !std::isfinite(segment.jointAnchor.y) || !std::isfinite(segment.jointAnchor.z) ||
            !std::isfinite(segment.halfExtents.x) || !std::isfinite(segment.halfExtents.y) ||
            !std::isfinite(segment.halfExtents.z) || !std::isfinite(segment.rotation.x) ||
            !std::isfinite(segment.rotation.y) || !std::isfinite(segment.rotation.z) ||
            !std::isfinite(segment.rotation.w) || !std::isfinite(segment.mass) ||
            !std::isfinite(segment.swingLimitRadians) || !std::isfinite(segment.twistMinRadians) ||
            !std::isfinite(segment.twistMaxRadians) || segment.mass <= 0.0f) return {};
        if (segment.parentIndex >= 0 &&
            static_cast<std::size_t>(segment.parentIndex) >= i) return {};
    }

    Impl::RagdollSlot ragdoll;
    JPH::BodyInterface& bodies = impl_->system.GetBodyInterface();
    ragdoll.bodies.reserve(definition.segments.size());
    ragdoll.joints.reserve(definition.segments.size() - 1);

    for (const auto& segment : definition.segments) {
        const Vec3 extents{std::max(std::abs(segment.halfExtents.x), 0.025f),
                           std::max(std::abs(segment.halfExtents.y), 0.025f),
                           std::max(std::abs(segment.halfExtents.z), 0.025f)};
        JPH::BoxShapeSettings shapeSettings(toJolt(extents));
        auto shapeResult = shapeSettings.Create();
        if (shapeResult.HasError()) {
            for (const auto& id : ragdoll.bodies) { bodies.RemoveBody(id); bodies.DestroyBody(id); }
            return {};
        }
        JPH::BodyCreationSettings bodySettings(shapeResult.Get(),
            JPH::RVec3(segment.position.x, segment.position.y, segment.position.z),
            toJolt(segment.rotation), JPH::EMotionType::Dynamic, kMovingLayer);
        bodySettings.mFriction = 0.65f;
        bodySettings.mRestitution = 0.0f;
        bodySettings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
        bodySettings.mMassPropertiesOverride.mMass = std::max(segment.mass, 0.05f);
        const JPH::BodyID id = bodies.CreateAndAddBody(bodySettings, JPH::EActivation::Activate);
        if (id.IsInvalid()) {
            for (const auto& created : ragdoll.bodies) { bodies.RemoveBody(created); bodies.DestroyBody(created); }
            return {};
        }
        ragdoll.bodies.push_back(id);
    }

    for (std::size_t i = 0; i < definition.segments.size(); ++i) {
        const auto& segment = definition.segments[i];
        if (segment.parentIndex < 0) continue;
        const auto parentIndex = static_cast<std::size_t>(segment.parentIndex);
        const Vec3 anchor = segment.jointAnchor;
        JPH::SwingTwistConstraintSettings settings;
        settings.mSpace = JPH::EConstraintSpace::WorldSpace;
        settings.mPosition1 = JPH::RVec3(anchor.x, anchor.y, anchor.z);
        settings.mPosition2 = JPH::RVec3(anchor.x, anchor.y, anchor.z);
        settings.mTwistAxis1 = JPH::Vec3::sAxisY();
        settings.mPlaneAxis1 = JPH::Vec3::sAxisX();
        settings.mTwistAxis2 = JPH::Vec3::sAxisY();
        settings.mPlaneAxis2 = JPH::Vec3::sAxisX();
        settings.mNormalHalfConeAngle = std::clamp(segment.swingLimitRadians, 0.05f, 1.55f);
        settings.mPlaneHalfConeAngle = std::clamp(segment.swingLimitRadians, 0.05f, 1.55f);
        settings.mTwistMinAngle = std::clamp(segment.twistMinRadians, -JPH::JPH_PI, 0.0f);
        settings.mTwistMaxAngle = std::clamp(segment.twistMaxRadians, 0.0f, JPH::JPH_PI);
        settings.mSwingMotorSettings = JPH::MotorSettings(
            std::max(0.1f, definition.motorFrequency), std::max(0.0f, definition.motorDamping),
            0.0f, std::max(0.1f, definition.motorTorque));
        settings.mTwistMotorSettings = settings.mSwingMotorSettings;
        JPH::Ref<JPH::SwingTwistConstraint> constraint =
            static_cast<JPH::SwingTwistConstraint*>(
                bodies.CreateConstraint(&settings, ragdoll.bodies[parentIndex], ragdoll.bodies[i]));
        if (constraint == nullptr) {
            for (const auto& joint : ragdoll.joints)
                impl_->system.RemoveConstraint(joint.GetPtr());
            ragdoll.joints.clear();
            for (const auto& id : ragdoll.bodies) { bodies.RemoveBody(id); bodies.DestroyBody(id); }
            return {};
        }
        constraint->SetSwingMotorState(JPH::EMotorState::PositionAndVelocity);
        constraint->SetTwistMotorState(JPH::EMotorState::PositionAndVelocity);
        constraint->SetTargetOrientationCS(JPH::Quat::sIdentity());
        impl_->system.AddConstraint(constraint.GetPtr());
        ragdoll.joints.push_back(std::move(constraint));
    }

    std::uint32_t index;
    if (impl_->freeRagdolls.empty()) {
        index = static_cast<std::uint32_t>(impl_->ragdolls.size());
        impl_->ragdolls.push_back({});
    } else {
        index = impl_->freeRagdolls.back();
        impl_->freeRagdolls.pop_back();
    }
    auto& slot = impl_->ragdolls[index];
    slot.bodies = std::move(ragdoll.bodies);
    slot.joints = std::move(ragdoll.joints);
    slot.alive = true;
    return {index, slot.generation};
}

bool JoltPhysicsWorld::destroyRagdoll(JoltRagdollHandle handle) {
    if (!isInitialized() || handle.index >= impl_->ragdolls.size()) return false;
    auto& slot = impl_->ragdolls[handle.index];
    if (!slot.alive || slot.generation != handle.generation) return false;
    JPH::BodyInterface& bodies = impl_->system.GetBodyInterface();
    for (const auto& joint : slot.joints) impl_->system.RemoveConstraint(joint.GetPtr());
    for (const auto& body : slot.bodies) { bodies.RemoveBody(body); bodies.DestroyBody(body); }
    slot.joints.clear();
    slot.bodies.clear();
    slot.alive = false;
    ++slot.generation;
    impl_->freeRagdolls.push_back(handle.index);
    return true;
}

bool JoltPhysicsWorld::setRagdollMotorsEnabled(JoltRagdollHandle handle, bool enabled) {
    if (!isInitialized() || handle.index >= impl_->ragdolls.size()) return false;
    auto& slot = impl_->ragdolls[handle.index];
    if (!slot.alive || slot.generation != handle.generation) return false;
    for (const auto& jointRef : slot.joints) {
        auto* joint = jointRef.GetPtr();
        const auto state = enabled ? JPH::EMotorState::PositionAndVelocity : JPH::EMotorState::Off;
        joint->SetSwingMotorState(state);
        joint->SetTwistMotorState(state);
    }
    return true;
}

bool JoltPhysicsWorld::setRagdollPose(JoltRagdollHandle handle,
                                     const std::vector<Quat>& localJointTargets) {
    if (!isInitialized() || handle.index >= impl_->ragdolls.size()) return false;
    auto& slot = impl_->ragdolls[handle.index];
    if (!slot.alive || slot.generation != handle.generation ||
        localJointTargets.size() != slot.joints.size()) return false;
    for (std::size_t i = 0; i < slot.joints.size(); ++i) {
        const Quat q = normalized(localJointTargets[i]);
        if (!std::isfinite(q.x) || !std::isfinite(q.y) ||
            !std::isfinite(q.z) || !std::isfinite(q.w)) return false;
        slot.joints[i]->SetTargetOrientationCS(JPH::Quat(q.x, q.y, q.z, q.w));
    }
    return true;
}

bool JoltPhysicsWorld::setRagdollMotorStrength(JoltRagdollHandle handle, float frequency,
                                                float damping, float maxTorque) {
    if (!isInitialized() || handle.index >= impl_->ragdolls.size() ||
        !std::isfinite(frequency) || !std::isfinite(damping) || !std::isfinite(maxTorque) ||
        frequency < 0.1f || damping < 0.0f || maxTorque < 0.1f) return false;
    auto& slot = impl_->ragdolls[handle.index];
    if (!slot.alive || slot.generation != handle.generation) return false;
    for (const auto& joint : slot.joints) {
        JPH::MotorSettings settings(frequency, damping, 0.0f, maxTorque);
        joint->GetSwingMotorSettings() = settings;
        joint->GetTwistMotorSettings() = settings;
    }
    return true;
}

bool JoltPhysicsWorld::getRagdollSegmentTransform(JoltRagdollHandle handle,
                                                   std::size_t segmentIndex,
                                                   Vec3& position, Quat& rotation) const {
    if (!isInitialized() || handle.index >= impl_->ragdolls.size()) return false;
    const auto& slot = impl_->ragdolls[handle.index];
    if (!slot.alive || slot.generation != handle.generation ||
        segmentIndex >= slot.bodies.size()) return false;
    JPH::RVec3 p;
    JPH::Quat q;
    impl_->system.GetBodyInterface().GetPositionAndRotation(slot.bodies[segmentIndex], p, q);
    position = {static_cast<float>(p.GetX()), static_cast<float>(p.GetY()), static_cast<float>(p.GetZ())};
    rotation = fromJolt(q);
    return true;
}

bool JoltPhysicsWorld::applyRagdollImpulse(JoltRagdollHandle handle,
                                            std::size_t segmentIndex, Vec3 impulse) {
    if (!isInitialized() || handle.index >= impl_->ragdolls.size() ||
        !std::isfinite(impulse.x) || !std::isfinite(impulse.y) || !std::isfinite(impulse.z))
        return false;
    auto& slot = impl_->ragdolls[handle.index];
    if (!slot.alive || slot.generation != handle.generation || segmentIndex >= slot.bodies.size())
        return false;
    impl_->system.GetBodyInterface().AddImpulse(slot.bodies[segmentIndex], toJolt(impulse));
    return true;
}



bool JoltPhysicsWorld::applyRagdollBalance(JoltRagdollHandle handle, float strength,
                                            float angularDamping) {
    if (!isInitialized() || handle.index >= impl_->ragdolls.size() ||
        !std::isfinite(strength) || !std::isfinite(angularDamping) ||
        strength < 0.0f || angularDamping < 0.0f) return false;
    const auto& slot = impl_->ragdolls[handle.index];
    if (!slot.alive || slot.generation != handle.generation || slot.bodies.empty()) return false;
    JPH::BodyInterface& bodies = impl_->system.GetBodyInterface();
    JPH::RVec3 position;
    JPH::Quat rotation;
    bodies.GetPositionAndRotation(slot.bodies.front(), position, rotation);
    const JPH::Vec3 currentUp = rotation * JPH::Vec3::sAxisY();
    const JPH::Vec3 error = currentUp.Cross(JPH::Vec3::sAxisY());
    const JPH::Vec3 angularVelocity = bodies.GetAngularVelocity(slot.bodies.front());
    const JPH::Vec3 impulse = error * strength - angularVelocity * angularDamping;
    bodies.AddAngularImpulse(slot.bodies.front(), impulse);
    return true;
}

bool JoltPhysicsWorld::recoverRagdoll(JoltRagdollHandle handle, float blend) {
    if (!isInitialized() || handle.index >= impl_->ragdolls.size() ||
        !std::isfinite(blend)) return false;
    auto& slot = impl_->ragdolls[handle.index];
    if (!slot.alive || slot.generation != handle.generation) return false;
    const float alpha = std::clamp(blend, 0.0f, 1.0f);
    for (const auto& jointRef : slot.joints) {
        auto* joint = jointRef.GetPtr();
        joint->SetSwingMotorState(JPH::EMotorState::PositionAndVelocity);
        joint->SetTwistMotorState(JPH::EMotorState::PositionAndVelocity);
        const JPH::Quat current = joint->GetRotationInConstraintSpace();
        JPH::Quat target(current.GetX() * (1.0f - alpha),
                         current.GetY() * (1.0f - alpha),
                         current.GetZ() * (1.0f - alpha),
                         current.GetW() * (1.0f - alpha) + alpha);
        target = target.Normalized();
        joint->SetTargetOrientationCS(target);
    }
    return true;
}


} // namespace meshy
