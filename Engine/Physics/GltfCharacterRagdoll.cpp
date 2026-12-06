#include "Engine/Physics/GltfCharacterRagdoll.h"

#include <algorithm>
#include <cmath>

namespace meshy {

GltfCharacterRagdoll::~GltfCharacterRagdoll() { destroy(); }

bool GltfCharacterRagdoll::create(JoltPhysicsWorld& physics, const GltfAsset& asset,
                                  std::size_t skinIndex, Vec3 worldOffset,
                                  float uniformScale, std::string* error) {
    destroy();
    if (!physics.isInitialized()) {
        if (error) *error = "Jolt physics must be initialized before creating a GLB ragdoll";
        return false;
    }
    JoltRagdollDefinition definition;
    if (!buildGltfRagdollDefinition(asset, skinIndex, worldOffset, uniformScale,
                                    definition, error)) return false;
    const JoltRagdollHandle created = physics.createRagdoll(definition);
    if (!created) {
        if (error) *error = "Jolt could not create the GLB ragdoll bodies and joints";
        return false;
    }
    physics_ = &physics;
    handle_ = created;
    definition_ = std::move(definition);
    if (!physics_->setRagdollMotorsEnabled(handle_, true)) {
        destroy();
        if (error) *error = "Jolt could not enable active-ragdoll joint motors";
        return false;
    }
    if (error) error->clear();
    return true;
}

void GltfCharacterRagdoll::destroy() {
    if (physics_ && handle_ && physics_->isInitialized())
        physics_->destroyRagdoll(handle_);
    physics_ = nullptr;
    handle_ = {};
    definition_ = {};
}

bool GltfCharacterRagdoll::driveAnimation(const GltfAsset& asset, std::size_t skinIndex,
                                           std::size_t animationIndex, float timeSeconds,
                                           float animationBlend, std::string* error) {
    if (!valid() || !std::isfinite(animationBlend)) {
        if (error) *error = "GLB ragdoll is not valid or animation blend is not finite";
        return false;
    }
    const float blend = std::clamp(animationBlend, 0.0f, 1.0f);
    std::vector<Quat> targets;
    if (!sampleGltfRagdollPose(asset, skinIndex, animationIndex, timeSeconds, targets, error))
        return false;
    if (!physics_->setRagdollMotorsEnabled(handle_, blend > 0.0f) ||
        (blend > 0.0f && !physics_->setRagdollMotorStrength(
            handle_, 5.0f, 0.85f, std::max(0.1f, 180.0f * blend))) ||
        !physics_->setRagdollPose(handle_, targets)) {
        if (error) *error = "Could not blend the sampled GLB pose into Jolt joint motors";
        return false;
    }
    if (error) error->clear();
    return true;
}

bool GltfCharacterRagdoll::setMotorized(bool enabled) {
    return valid() && physics_->setRagdollMotorsEnabled(handle_, enabled);
}

bool GltfCharacterRagdoll::setMotorStrength(float frequency, float damping, float maxTorque) {
    return valid() && physics_->setRagdollMotorStrength(handle_, frequency, damping, maxTorque);
}

bool GltfCharacterRagdoll::balance(float strength, float angularDamping) {
    return valid() && physics_->applyRagdollBalance(handle_, strength, angularDamping);
}

bool GltfCharacterRagdoll::recover(float blend) {
    return valid() && physics_->recoverRagdoll(handle_, blend);
}

bool GltfCharacterRagdoll::applyImpulse(std::size_t segmentIndex, Vec3 impulse) {
    return valid() && physics_->applyRagdollImpulse(handle_, segmentIndex, impulse);
}

bool GltfCharacterRagdoll::skinPalette(const GltfAsset& asset, std::size_t skinIndex,
                                        std::vector<Mat4>& palette, std::string* error) const {
    if (!valid()) {
        if (error) *error = "GLB ragdoll is not valid";
        return false;
    }
    return buildGltfRagdollSkinPalette(asset, skinIndex, definition_, handle_,
                                       *physics_, palette, error);
}

bool GltfCharacterRagdoll::deformMeshes(const GltfAsset& asset, std::size_t skinIndex,
                                         std::vector<MeshData>& meshes, std::string* error) const {
    if (!valid()) {
        if (error) *error = "GLB ragdoll is not valid";
        return false;
    }
    return deformGltfPrimitivesWithRagdoll(asset, skinIndex, definition_, handle_,
                                            *physics_, meshes, error);
}

} // namespace meshy
