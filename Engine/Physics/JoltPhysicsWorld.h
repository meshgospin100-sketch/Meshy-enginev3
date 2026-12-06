#pragma once

#include "Engine/Math/Math.h"
#include <cstdint>
#include <memory>
#include <vector>

namespace meshy {

struct JoltBodyHandle {
    static constexpr std::uint32_t InvalidIndex = UINT32_MAX;
    std::uint32_t index = InvalidIndex;
    std::uint32_t generation = 0;
    explicit operator bool() const { return index != InvalidIndex; }
};

struct JoltRagdollSegmentDesc {
    std::int32_t parentIndex = -1;
    Vec3 position{};
    Vec3 jointAnchor{};
    Vec3 jointAnchorLocal{};
    Vec3 halfExtents{0.12f, 0.25f, 0.12f};
    Quat rotation{};
    float mass = 4.0f;
    float swingLimitRadians = 0.9f;
    float twistMinRadians = -0.6f;
    float twistMaxRadians = 0.6f;
};

struct JoltRagdollDefinition {
    std::vector<JoltRagdollSegmentDesc> segments;
    float motorFrequency = 5.0f;
    float motorDamping = 0.85f;
    float motorTorque = 180.0f;
};

struct JoltRagdollHandle {
    static constexpr std::uint32_t InvalidIndex = UINT32_MAX;
    std::uint32_t index = InvalidIndex;
    std::uint32_t generation = 0;
    explicit operator bool() const { return index != InvalidIndex; }
};

class JoltPhysicsWorld {
public:
    JoltPhysicsWorld();
    ~JoltPhysicsWorld();
    JoltPhysicsWorld(JoltPhysicsWorld&&) noexcept;
    JoltPhysicsWorld& operator=(JoltPhysicsWorld&&) noexcept;
    JoltPhysicsWorld(const JoltPhysicsWorld&) = delete;
    JoltPhysicsWorld& operator=(const JoltPhysicsWorld&) = delete;

    bool initialize(Vec3 gravity = {0.0f, -9.81f, 0.0f});
    void shutdown();
    bool isInitialized() const;
    void step(float deltaSeconds);

    JoltBodyHandle createBox(Vec3 position, Vec3 halfExtents, float mass,
                             float friction = 0.6f, float restitution = 0.05f,
                             bool useGravity = true);
    bool destroyBody(JoltBodyHandle handle);
    bool setTransform(JoltBodyHandle handle, Vec3 position, Quat rotation = {});
    bool getTransform(JoltBodyHandle handle, Vec3& position, Quat& rotation) const;
    bool setLinearVelocity(JoltBodyHandle handle, Vec3 velocity);
    bool addImpulse(JoltBodyHandle handle, Vec3 impulse);

    JoltRagdollHandle createRagdoll(const JoltRagdollDefinition& definition);
    bool destroyRagdoll(JoltRagdollHandle handle);
    bool setRagdollMotorsEnabled(JoltRagdollHandle handle, bool enabled);
    bool setRagdollPose(JoltRagdollHandle handle, const std::vector<Quat>& localJointTargets);
    bool setRagdollMotorStrength(JoltRagdollHandle handle, float frequency,
                                 float damping, float maxTorque);
    bool applyRagdollBalance(JoltRagdollHandle handle, float strength, float angularDamping);
    bool recoverRagdoll(JoltRagdollHandle handle, float blend);
    bool getRagdollSegmentTransform(JoltRagdollHandle handle, std::size_t segmentIndex,
                                    Vec3& position, Quat& rotation) const;
    bool applyRagdollImpulse(JoltRagdollHandle handle, std::size_t segmentIndex, Vec3 impulse);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace meshy
