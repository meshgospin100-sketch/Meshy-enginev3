#pragma once

#include "Engine/Physics/GltfRagdollBuilder.h"

namespace meshy {

// Runtime owner for a GLB skin driven by Jolt active-ragdoll motors.
// Blend 0 is fully physics-driven; blend 1 applies full animation motor authority.
class GltfCharacterRagdoll {
public:
    GltfCharacterRagdoll() = default;
    ~GltfCharacterRagdoll();
    GltfCharacterRagdoll(const GltfCharacterRagdoll&) = delete;
    GltfCharacterRagdoll& operator=(const GltfCharacterRagdoll&) = delete;

    bool create(JoltPhysicsWorld& physics, const GltfAsset& asset,
                std::size_t skinIndex, Vec3 worldOffset, float uniformScale,
                std::string* error = nullptr);
    void destroy();
    bool valid() const { return physics_ != nullptr && static_cast<bool>(handle_); }
    JoltRagdollHandle handle() const { return handle_; }

    bool driveAnimation(const GltfAsset& asset, std::size_t skinIndex,
                        std::size_t animationIndex, float timeSeconds,
                        float animationBlend = 1.0f,
                        std::string* error = nullptr);
    bool setMotorized(bool enabled);
    bool setMotorStrength(float frequency, float damping, float maxTorque);
    bool balance(float strength, float angularDamping);
    bool recover(float blend);
    bool applyImpulse(std::size_t segmentIndex, Vec3 impulse);
    bool skinPalette(const GltfAsset& asset, std::size_t skinIndex,
                     std::vector<Mat4>& palette, std::string* error = nullptr) const;
    bool deformMeshes(const GltfAsset& asset, std::size_t skinIndex,
                      std::vector<MeshData>& meshes, std::string* error = nullptr) const;

private:
    JoltPhysicsWorld* physics_ = nullptr;
    JoltRagdollHandle handle_{};
    JoltRagdollDefinition definition_;
};

} // namespace meshy
