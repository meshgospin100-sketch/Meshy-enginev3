#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include "Engine/Math/Math.h"
#include "Engine/ECS/Entity.h"
#include "Engine/Physics/PhysicsWorld.h"

namespace meshy {

// Components are plain data. They deliberately do not need virtual functions,
// so ECS storage remains cache-friendly and components can be moved safely.
struct TransformComponent {
    Vec3 position{};
    Vec3 rotation{};
    Vec3 scale{1.0f, 1.0f, 1.0f};
    Entity parent{};
    Mat4 worldMatrix = Mat4::identity();
};

struct NameComponent {
    std::string value = "Entity";
};

struct MeshComponent {
    std::uint64_t resourceId = 0;
};

struct MaterialComponent {
    Vec3 baseColor{1.0f, 1.0f, 1.0f};
    float metallic = 0.0f;
    float roughness = 1.0f;
};

struct CameraComponent {
    float fieldOfView = 60.0f;
    float nearPlane = 0.1f;
    float farPlane = 1000.0f;
    bool primary = false;
};

struct RigidBodyComponent {
    float mass = 1.0f;
    Vec3 velocity{};
    Vec3 accumulatedForce{};
    bool isKinematic = false;
};

struct PhysicsBodyComponent {
    BodyHandle handle{};
    bool drivesTransform = true;
};

// Persistent gameplay script source attached to a scene entity. Runtime bytecode is rebuilt from these sources after loading.\nstruct ScriptComponent {\n    std::string updateSource;\n    std::unordered_map<std::string, std::string> eventSources;\n    bool enabled = true;\n};\n\nstruct BoxColliderComponent {
    Vec3 halfExtents{0.5f, 0.5f, 0.5f};
    Vec3 centerOffset{};
    float restitution = 0.0f;
};

} // namespace meshy
