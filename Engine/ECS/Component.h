#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include "Engine/Math/Math.h"
#include "Engine/ECS/Entity.h"
#include "Engine/Physics/PhysicsWorld.h"
#include "Engine/Physics/VehiclePhysics.h"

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

// Persistent gameplay script source attached to a scene entity. Runtime bytecode is rebuilt from these sources after loading.
struct ScriptComponent {
    std::string updateSource;
    std::unordered_map<std::string, std::string> eventSources;
    bool enabled = true;
};

enum class AssetKind : std::uint8_t { Generic = 0, Character = 1, Vehicle = 2, Prop = 3 };

struct AssetComponent {
    AssetKind kind = AssetKind::Generic;
    std::string sourceAsset;
    std::uint32_t schemaVersion = 1;
};

struct CharacterControllerComponent {
    float capsuleRadius = 0.35f;
    float capsuleHeight = 1.8f;
    float walkSpeed = 4.5f;
    float runSpeed = 7.0f;
    float acceleration = 18.0f;
    float airControl = 0.25f;
    float jumpSpeed = 5.5f;
    float stepHeight = 0.3f;
    float slopeLimitDegrees = 48.0f;
    Vec3 velocity{};
    Vec3 moveInput{};
    bool grounded = false;
    bool canJump = true;
    bool sprinting = false;
    bool enabled = true;
};

struct VehicleComponent {
    VehicleConfig config{};
    VehicleInput input{};
    VehicleState state{};
    bool enabled = true;
    bool playerControlled = false;
};

struct PropComponent {
    Vec3 colliderHalfExtents{0.5f, 0.5f, 0.5f};
    float mass = 0.0f;
    float friction = 0.6f;
    float restitution = 0.05f;
    bool useGravity = true;
    bool interactive = false;
    bool staticCollider = true;
};

struct BoxColliderComponent {
    Vec3 halfExtents{0.5f, 0.5f, 0.5f};
    Vec3 centerOffset{};
    float restitution = 0.0f;
};

} // namespace meshy
