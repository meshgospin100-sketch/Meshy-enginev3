#pragma once

#include "Engine/Physics/PhysicsWorld.h"
#include "Engine/Physics/JoltPhysicsWorld.h"
#include "Engine/Physics/GltfRagdollBuilder.h"
#include "Engine/Physics/VehiclePhysics.h"
#include "Engine/Scene/Scene.h"
#include <unordered_map>

namespace meshy {

class Application {
public:
    bool initialize();
    void update(float deltaSeconds);
    void shutdown();
    bool isInitialized() const { return initialized_; }

    Scene& scene() { return scene_; }
    const Scene& scene() const { return scene_; }
    PhysicsWorld& physics() { return physics_; }
    const PhysicsWorld& physics() const { return physics_; }
    JoltPhysicsWorld& advancedPhysics() { return joltPhysics_; }
    const JoltPhysicsWorld& advancedPhysics() const { return joltPhysics_; }

    bool attachRigidBody(GameObject& object, const RigidBodyDesc& description,
                         bool drivesTransform = true);
    bool removeObject(GameObject& object);
    bool setCharacterInput(Entity entity, Vec3 movement, bool jump, bool sprint = false);
    bool setVehicleInput(Entity entity, const VehicleInput& input);
    bool attachCharacterRagdoll(GameObject& object, const JoltRagdollDefinition& definition);
    bool attachGltfCharacterRagdoll(GameObject& object, const GltfAsset& asset,
                                    std::size_t skinIndex, Vec3 worldOffset, float uniformScale,
                                    std::string* error = nullptr);
    bool setCharacterRagdollPose(Entity entity, const std::vector<Quat>& localJointTargets);
    bool driveCharacterRagdollAnimation(Entity entity, const GltfAsset& asset,
                                        std::size_t skinIndex, std::size_t animationIndex,
                                        float timeSeconds, std::string* error = nullptr);
    bool setCharacterRagdollMotorized(Entity entity, bool motorized);
    bool balanceCharacterRagdoll(Entity entity, float strength, float angularDamping);
    bool recoverCharacterRagdoll(Entity entity, float blend);
    bool getCharacterRagdollSegment(Entity entity, std::size_t segmentIndex,
                                    Vec3& position, Quat& rotation) const;
    bool getCharacterRagdollSkinPalette(Entity entity, const GltfAsset& asset,
                                        std::size_t skinIndex, std::vector<Mat4>& palette,
                                        std::string* error = nullptr) const;
    bool deformCharacterGltfMeshes(Entity entity, const GltfAsset& asset,
                                   std::size_t skinIndex, std::vector<MeshData>& meshes,
                                   std::string* error = nullptr) const;

private:
    Scene scene_;
    PhysicsWorld physics_;
    JoltPhysicsWorld joltPhysics_;
    std::unordered_map<std::uint64_t, VehiclePhysics> vehicleSimulations_;
    std::unordered_map<std::uint64_t, JoltRagdollHandle> characterRagdolls_;
    std::unordered_map<std::uint64_t, JoltRagdollDefinition> characterRagdollDefinitions_;
    std::unordered_map<std::uint64_t, JoltBodyHandle> joltStaticBodies_;
    bool initialized_ = false;
};

} // namespace meshy
