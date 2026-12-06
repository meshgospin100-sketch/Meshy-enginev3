#include "Engine/Core/Application.h"
#include "Engine/Core/Logger.h"
#include "Engine/ECS/Component.h"

#include <cmath>
#include <algorithm>

namespace meshy {
namespace {
Vec3 eulerFromQuaternion(Quat q) {
    q = normalized(q);
    const float sinr = 2.0f * (q.w*q.x + q.y*q.z);
    const float cosr = 1.0f - 2.0f * (q.x*q.x + q.y*q.y);
    const float sinp = 2.0f * (q.w*q.y - q.z*q.x);
    const float siny = 2.0f * (q.w*q.z + q.x*q.y);
    const float cosy = 1.0f - 2.0f * (q.y*q.y + q.z*q.z);
    return {degrees(std::atan2(sinr, cosr)),
            degrees(std::asin(std::clamp(sinp, -1.0f, 1.0f))),
            degrees(std::atan2(siny, cosy))};
}
}


bool Application::initialize() {
    if (initialized_) return true;
    if (!joltPhysics_.initialize())
        Logger::warning("Jolt physics backend could not initialize; legacy physics remains available");
    initialized_ = true;
    Logger::info("Application initialized");
    return true;
}

void Application::update(float deltaSeconds) {
    if (!initialized_ || !std::isfinite(deltaSeconds) || deltaSeconds <= 0.0f) return;
    const float dt = std::min(deltaSeconds, 0.1f);
    scene_.registry().each<PropComponent>(
        [this](Entity entity, PropComponent& prop) {
            if (scene_.registry().has<PhysicsBodyComponent>(entity)) return;
            GameObject* object = scene_.find(entity);
            if (!object) return;
            RigidBodyDesc desc;
            desc.position = object->transform().worldPosition();
            desc.halfExtents = prop.colliderHalfExtents;
            desc.mass = prop.staticCollider ? 0.0f : std::max(prop.mass, 0.001f);
            desc.friction = prop.friction;
            desc.restitution = prop.restitution;
            desc.useGravity = prop.useGravity;
            const BodyHandle handle = physics_.createBody(desc);
            scene_.registry().emplace<PhysicsBodyComponent>(entity, PhysicsBodyComponent{handle, true});
            if (desc.mass <= 0.0f && joltPhysics_.isInitialized()) {
                const JoltBodyHandle proxy = joltPhysics_.createBox(
                    desc.position, desc.halfExtents, 0.0f, desc.friction, desc.restitution, false);
                if (proxy) {
                    const std::uint64_t key = (static_cast<std::uint64_t>(entity.generation) << 32U) |
                                              static_cast<std::uint64_t>(entity.index);
                    joltStaticBodies_[key] = proxy;
                }
            }
        });

    for (const auto& object : scene_.objects()) {
        if (!object) continue;
        const Entity entity = object->entity();
        const std::uint64_t key = (static_cast<std::uint64_t>(entity.generation) << 32U) |
                                  static_cast<std::uint64_t>(entity.index);
        const auto proxy = joltStaticBodies_.find(key);
        if (proxy != joltStaticBodies_.end()) {
            joltPhysics_.setTransform(proxy->second, object->transform().worldPosition(),
                                      quaternionFromEuler(object->transform().rotation()));
        }
    }
    joltPhysics_.step(dt);

    physics_.step(dt);

    scene_.registry().each<PhysicsBodyComponent>(
        [this](Entity entity, PhysicsBodyComponent& component) {
            if (!component.drivesTransform) return;
            PhysicsBody* body = physics_.body(component.handle);
            GameObject* object = scene_.find(entity);
            if (body && object) object->transform().setPosition(body->position);
        });

    scene_.registry().each<CharacterControllerComponent>(
        [this, dt](Entity entity, CharacterControllerComponent& character) {
            GameObject* object = scene_.find(entity);
            if (!object || !character.enabled) return;
            Vec3 velocity = character.velocity;
            Vec3 input = character.moveInput;
            input.y = 0.0f;
            const float inputLength = length(input);
            if (inputLength > 1.0f) input = input / inputLength;
            const float speed = character.sprinting ? character.runSpeed : character.walkSpeed;
            const Vec3 desired{input.x * speed, velocity.y, input.z * speed};
            const float control = character.grounded ? character.acceleration : character.acceleration * character.airControl;
            const float blend = std::clamp(control * dt, 0.0f, 1.0f);
            velocity.x += (desired.x - velocity.x) * blend;
            velocity.z += (desired.z - velocity.z) * blend;
            velocity.y -= 9.81f * dt;
            Vec3 position = object->transform().position() + velocity * dt;

            RaycastHit ground;
            const Vec3 rayOrigin{position.x, position.y + 0.1f, position.z};
            const float halfHeight = character.capsuleHeight * 0.5f;
            if (physics_.raycast(rayOrigin, {0.0f, -1.0f, 0.0f},
                                 halfHeight + character.stepHeight + 0.2f, ground) &&
                ground.normal.y >= std::cos(radians(character.slopeLimitDegrees))) {
                const float targetY = ground.point.y + halfHeight;
                if (position.y <= targetY + character.stepHeight && velocity.y <= 0.0f) {
                    position.y = targetY;
                    velocity.y = 0.0f;
                    character.grounded = true;
                } else character.grounded = false;
            } else character.grounded = false;
            character.velocity = velocity;
            object->transform().setPosition(position);
        });

    scene_.registry().each<VehicleComponent>(
        [this, dt](Entity entity, VehicleComponent& vehicle) {
            GameObject* object = scene_.find(entity);
            if (!object || !vehicle.enabled) return;
            const std::uint64_t key = (static_cast<std::uint64_t>(entity.generation) << 32U) |
                                      static_cast<std::uint64_t>(entity.index);
            auto inserted = vehicleSimulations_.try_emplace(key, vehicle.config);
            VehiclePhysics& simulation = inserted.first->second;
            simulation.configure(vehicle.config);
            simulation.state() = vehicle.state;
            simulation.state().position = object->transform().position();
            const float halfTrack = vehicle.config.trackWidth * 0.5f;
            const float halfWheelbase = vehicle.config.wheelbase * 0.5f;
            const float mountY = -std::max(vehicle.config.centerOfMassHeight * 0.35f, 0.12f);
            const Vec3 mounts[4]{{-halfTrack,mountY,halfWheelbase},
                                 {halfTrack,mountY,halfWheelbase},
                                 {-halfTrack,mountY,-halfWheelbase},
                                 {halfTrack,mountY,-halfWheelbase}};
            for (std::size_t i = 0; i < 4; ++i)
                simulation.state().wheels[i].connectionLocal = mounts[i];
            simulation.setInput(vehicle.input);
            const VehicleGroundQuery query = [this](Vec3 origin, Vec3 direction, float maxDistance,
                                                     VehicleGroundHit& hit) {
                RaycastHit worldHit;
                if (!physics_.raycast(origin, direction, maxDistance, worldHit)) return false;
                hit.point = worldHit.point;
                hit.normal = worldHit.normal;
                hit.distance = worldHit.distance;
                hit.friction = worldHit.friction;
                return true;
            };
            simulation.step(dt, query);
            vehicle.state = simulation.state();
            object->transform().setPosition(vehicle.state.position);
            object->transform().setRotation(eulerFromQuaternion(vehicle.state.orientation));
        });

    scene_.synchronizeEcs();
}

bool Application::setCharacterInput(Entity entity, Vec3 movement, bool jump, bool sprint) {
    auto* character = scene_.registry().tryGet<CharacterControllerComponent>(entity);
    if (!character || !character->enabled) return false;
    movement.y = 0.0f;
    const float magnitude = length(movement);
    if (magnitude > 1.0f) movement = movement / magnitude;
    character->moveInput = movement;
    character->sprinting = sprint;
    if (jump && character->grounded && character->canJump) {
        character->velocity.y = character->jumpSpeed;
        character->grounded = false;
    }
    return true;
}

bool Application::setVehicleInput(Entity entity, const VehicleInput& input) {
    auto* vehicle = scene_.registry().tryGet<VehicleComponent>(entity);
    if (!vehicle || !vehicle->enabled) return false;
    vehicle->input.throttle = std::clamp(input.throttle, -1.0f, 1.0f);
    vehicle->input.brake = std::clamp(input.brake, 0.0f, 1.0f);
    vehicle->input.steering = std::clamp(input.steering, -1.0f, 1.0f);
    vehicle->input.handbrake = std::clamp(input.handbrake, 0.0f, 1.0f);
    return true;
}


bool Application::attachCharacterRagdoll(GameObject& object,
                                          const JoltRagdollDefinition& definition) {
    if (!initialized_ || scene_.find(object.entity()) != &object) return false;
    const std::uint64_t key = (static_cast<std::uint64_t>(object.entity().generation) << 32U) |
                              static_cast<std::uint64_t>(object.entity().index);
    if (characterRagdolls_.find(key) != characterRagdolls_.end()) return false;
    const JoltRagdollHandle handle = joltPhysics_.createRagdoll(definition);
    if (!handle) return false;
    characterRagdolls_.emplace(key, handle);
    characterRagdollDefinitions_.emplace(key, definition);
    return true;
}


bool Application::attachGltfCharacterRagdoll(GameObject& object, const GltfAsset& asset,
                                              std::size_t skinIndex, Vec3 worldOffset,
                                              float uniformScale, std::string* error) {
    JoltRagdollDefinition definition;
    if (!buildGltfRagdollDefinition(asset, skinIndex, worldOffset, uniformScale,
                                    definition, error)) return false;
    if (!attachCharacterRagdoll(object, definition)) {
        if (error) *error = "Could not attach the generated GLB ragdoll to this scene object";
        return false;
    }
    if (error) error->clear();
    return true;
}

bool Application::setCharacterRagdollPose(Entity entity,
                                           const std::vector<Quat>& localJointTargets) {
    const std::uint64_t key = (static_cast<std::uint64_t>(entity.generation) << 32U) |
                              static_cast<std::uint64_t>(entity.index);
    const auto found = characterRagdolls_.find(key);
    return found != characterRagdolls_.end() &&
           joltPhysics_.setRagdollPose(found->second, localJointTargets);
}


bool Application::driveCharacterRagdollAnimation(Entity entity, const GltfAsset& asset,
                                                   std::size_t skinIndex,
                                                   std::size_t animationIndex,
                                                   float timeSeconds, std::string* error) {
    std::vector<Quat> targets;
    if (!sampleGltfRagdollPose(asset, skinIndex, animationIndex, timeSeconds, targets, error))
        return false;
    if (!setCharacterRagdollPose(entity, targets)) {
        if (error) *error = "Could not apply sampled GLB animation to ragdoll motors";
        return false;
    }
    if (error) error->clear();
    return true;
}

bool Application::setCharacterRagdollMotorized(Entity entity, bool motorized) {
    const std::uint64_t key = (static_cast<std::uint64_t>(entity.generation) << 32U) |
                              static_cast<std::uint64_t>(entity.index);
    const auto found = characterRagdolls_.find(key);
    return found != characterRagdolls_.end() &&
           joltPhysics_.setRagdollMotorsEnabled(found->second, motorized);
}

bool Application::balanceCharacterRagdoll(Entity entity, float strength, float angularDamping) {
    const std::uint64_t key = (static_cast<std::uint64_t>(entity.generation) << 32U) |
                              static_cast<std::uint64_t>(entity.index);
    const auto found = characterRagdolls_.find(key);
    return found != characterRagdolls_.end() &&
           joltPhysics_.applyRagdollBalance(found->second, strength, angularDamping);
}

bool Application::recoverCharacterRagdoll(Entity entity, float blend) {
    const std::uint64_t key = (static_cast<std::uint64_t>(entity.generation) << 32U) |
                              static_cast<std::uint64_t>(entity.index);
    const auto found = characterRagdolls_.find(key);
    return found != characterRagdolls_.end() &&
           joltPhysics_.recoverRagdoll(found->second, blend);
}

bool Application::getCharacterRagdollSegment(Entity entity, std::size_t segmentIndex,
                                              Vec3& position, Quat& rotation) const {
    const std::uint64_t key = (static_cast<std::uint64_t>(entity.generation) << 32U) |
                              static_cast<std::uint64_t>(entity.index);
    const auto found = characterRagdolls_.find(key);
    return found != characterRagdolls_.end() &&
           joltPhysics_.getRagdollSegmentTransform(found->second, segmentIndex, position, rotation);
}


bool Application::getCharacterRagdollSkinPalette(Entity entity, const GltfAsset& asset,
                                                  std::size_t skinIndex,
                                                  std::vector<Mat4>& palette,
                                                  std::string* error) const {
    const std::uint64_t key = (static_cast<std::uint64_t>(entity.generation) << 32U) |
                              static_cast<std::uint64_t>(entity.index);
    const auto handle = characterRagdolls_.find(key);
    const auto definition = characterRagdollDefinitions_.find(key);
    if (handle == characterRagdolls_.end() || definition == characterRagdollDefinitions_.end()) {
        if (error) *error = "No physics ragdoll is attached to this entity";
        return false;
    }
    return buildGltfRagdollSkinPalette(asset, skinIndex, definition->second,
                                       handle->second, joltPhysics_, palette, error);
}


bool Application::deformCharacterGltfMeshes(Entity entity, const GltfAsset& asset,
                                             std::size_t skinIndex,
                                             std::vector<MeshData>& meshes,
                                             std::string* error) const {
    const std::uint64_t key = (static_cast<std::uint64_t>(entity.generation) << 32U) |
                              static_cast<std::uint64_t>(entity.index);
    const auto handle = characterRagdolls_.find(key);
    const auto definition = characterRagdollDefinitions_.find(key);
    if (handle == characterRagdolls_.end() || definition == characterRagdollDefinitions_.end()) {
        if (error) *error = "No physics ragdoll is attached to this entity";
        return false;
    }
    return deformGltfPrimitivesWithRagdoll(asset, skinIndex, definition->second,
                                           handle->second, joltPhysics_, meshes, error);
}

bool Application::attachRigidBody(GameObject& object, const RigidBodyDesc& description,
                                  bool drivesTransform) {
    if (scene_.find(object.entity()) != &object ||
        scene_.registry().has<PhysicsBodyComponent>(object.entity())) {
        return false;
    }
    const BodyHandle body = physics_.createBody(description);
    scene_.registry().emplace<PhysicsBodyComponent>(
        object.entity(), PhysicsBodyComponent{body, drivesTransform});
    if (description.mass <= 0.0f && joltPhysics_.isInitialized()) {
        const JoltBodyHandle proxy = joltPhysics_.createBox(
            description.position, description.halfExtents, 0.0f,
            description.friction, description.restitution, false);
        if (proxy) {
            const std::uint64_t key = (static_cast<std::uint64_t>(object.entity().generation) << 32U) |
                                      static_cast<std::uint64_t>(object.entity().index);
            joltStaticBodies_[key] = proxy;
        }
    }
    return true;
}

bool Application::removeObject(GameObject& object) {
    if (scene_.find(object.entity()) != &object) return false;
    if (PhysicsBodyComponent* component =
            scene_.registry().tryGet<PhysicsBodyComponent>(object.entity())) {
        physics_.destroyBody(component->handle);
    }
    const std::uint64_t key = (static_cast<std::uint64_t>(object.entity().generation) << 32U) |
                              static_cast<std::uint64_t>(object.entity().index);
    vehicleSimulations_.erase(key);
    const auto staticProxy = joltStaticBodies_.find(key);
    if (staticProxy != joltStaticBodies_.end()) {
        joltPhysics_.destroyBody(staticProxy->second);
        joltStaticBodies_.erase(staticProxy);
    }
    const auto ragdoll = characterRagdolls_.find(key);
    if (ragdoll != characterRagdolls_.end()) {
        joltPhysics_.destroyRagdoll(ragdoll->second);
        characterRagdolls_.erase(ragdoll);
        characterRagdollDefinitions_.erase(key);
    }
    return scene_.removeObject(&object);
}

void Application::shutdown() {
    if (!initialized_) return;
    scene_.clear();
    vehicleSimulations_.clear();
    for (const auto& entry : characterRagdolls_) joltPhysics_.destroyRagdoll(entry.second);
    characterRagdolls_.clear();
    characterRagdollDefinitions_.clear();
    for (const auto& entry : joltStaticBodies_) joltPhysics_.destroyBody(entry.second);
    joltStaticBodies_.clear();
    physics_ = PhysicsWorld{};
    joltPhysics_.shutdown();
    initialized_ = false;
    Logger::info("Application shutdown");
}

} // namespace meshy
