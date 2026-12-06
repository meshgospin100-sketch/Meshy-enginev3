#pragma once

#include "Engine/Math/Math.h"
#include <cstdint>
#include <memory>

namespace meshy {

struct JoltBodyHandle {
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

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace meshy
