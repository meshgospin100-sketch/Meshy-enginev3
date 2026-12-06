#include "Engine/Physics/JoltPhysicsWorld.h"

#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>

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

    MeshyBroadPhaseLayers broadPhaseLayers;
    MeshyObjectVsBroadPhase objectVsBroadPhase;
    MeshyObjectLayerPair objectLayerPair;
    JPH::PhysicsSystem system;
    JPH::TempAllocatorImpl tempAllocator{4 * 1024 * 1024};
    JPH::JobSystemSingleThreaded jobSystem;
    std::vector<Slot> slots;
    std::vector<std::uint32_t> freeSlots;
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
    impl_->slots.clear();
    impl_->freeSlots.clear();
    impl_->initialized = false;
}

bool JoltPhysicsWorld::isInitialized() const {
    return impl_ && impl_->initialized;
}

void JoltPhysicsWorld::step(float deltaSeconds) {
    if (!isInitialized() || !std::isfinite(deltaSeconds) || deltaSeconds <= 0.0f) return;
    const float dt = std::clamp(deltaSeconds, 1.0f / 1000.0f, 1.0f / 15.0f);
    impl_->system.Update(dt, 1, &impl_->tempAllocator, &impl_->jobSystem);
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

} // namespace meshy
