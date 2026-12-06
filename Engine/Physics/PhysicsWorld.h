#pragma once

#include <cstdint>
#include <vector>
#include "Engine/Math/Math.h"

namespace meshy {

struct Aabb {
    Vec3 minimum{};
    Vec3 maximum{};
};

struct BodyHandle {
    static constexpr std::uint32_t InvalidIndex = UINT32_MAX;
    std::uint32_t index = InvalidIndex;
    std::uint32_t generation = 0;
    explicit operator bool() const { return index != InvalidIndex; }
    friend bool operator==(BodyHandle a, BodyHandle b) {
        return a.index == b.index && a.generation == b.generation;
    }
};

struct RigidBodyDesc {
    Vec3 position{};
    Vec3 halfExtents{0.5f, 0.5f, 0.5f};
    Vec3 velocity{};
    float mass = 1.0f;          // mass <= 0 creates a static body
    float restitution = 0.0f;   // [0, 1], 0 = no bounce
    float friction = 0.6f;      // Coulomb friction coefficient
    bool useGravity = true;
};

struct PhysicsBody {
    Vec3 position{};
    Vec3 halfExtents{0.5f, 0.5f, 0.5f};
    Vec3 velocity{};
    Vec3 accumulatedForce{};
    float inverseMass = 1.0f;
    float restitution = 0.0f;
    float friction = 0.6f;
    bool useGravity = true;
    bool isStatic = false;
};

struct RaycastHit {
    Vec3 point{};
    Vec3 normal{0.0f, 1.0f, 0.0f};
    float distance = 0.0f;
    float friction = 0.6f;
    BodyHandle body{};
};

struct Contact {
    BodyHandle first{};
    BodyHandle second{};
    Vec3 normal{};       // points from first body to second body
    float penetration = 0.0f;
};

class PhysicsWorld {
public:
    BodyHandle createBody(const RigidBodyDesc& description);
    bool destroyBody(BodyHandle handle);
    bool valid(BodyHandle handle) const;
    PhysicsBody* body(BodyHandle handle);
    const PhysicsBody* body(BodyHandle handle) const;

    void setGravity(Vec3 gravity) { gravity_ = gravity; }
    Vec3 gravity() const { return gravity_; }
    void setFixedTimeStep(float seconds);
    float fixedTimeStep() const { return fixedTimeStep_; }
    void setMaxSubSteps(std::uint32_t count);

    void addForce(BodyHandle handle, Vec3 force);
    void applyImpulse(BodyHandle handle, Vec3 impulse);
    void step(float deltaSeconds);
    const std::vector<Contact>& contacts() const { return contacts_; }
    bool raycast(Vec3 origin, Vec3 direction, float maxDistance, RaycastHit& hit) const;

    static Aabb bounds(const PhysicsBody& body);
    static bool overlaps(const Aabb& a, const Aabb& b);

private:
    struct Slot {
        PhysicsBody value{};
        std::uint32_t generation = 0;
        bool alive = false;
    };

    void stepFixed(float deltaSeconds);
    void solveContact(BodyHandle aHandle, BodyHandle bHandle,
                      PhysicsBody& a, PhysicsBody& b);

    std::vector<Slot> slots_;
    std::vector<std::uint32_t> freeSlots_;
    std::vector<Contact> contacts_;
    Vec3 gravity_{0.0f, -9.81f, 0.0f};
    float fixedTimeStep_ = 1.0f / 60.0f;
    float accumulator_ = 0.0f;
    std::uint32_t maxSubSteps_ = 8;
};

} // namespace meshy
