#pragma once

#include "Engine/Assets/GltfImporter.h"
#include "Engine/Physics/JoltPhysicsWorld.h"

#include <cstddef>
#include <string>

namespace meshy {

// Builds one rigid segment per skin joint, preserving the GLB joint hierarchy.
// Segment dimensions are estimated from neighbouring joint positions.
bool buildGltfRagdollDefinition(const GltfAsset& asset, std::size_t skinIndex,
                                Vec3 worldOffset, float uniformScale,
                                JoltRagdollDefinition& destination,
                                std::string* error = nullptr);

// Rebuilds a world-space skinning palette from simulated ragdoll body transforms.
bool buildGltfRagdollSkinPalette(const GltfAsset& asset, std::size_t skinIndex,
                                  const JoltRagdollDefinition& definition,
                                  JoltRagdollHandle ragdoll,
                                  const JoltPhysicsWorld& physics,
                                  std::vector<Mat4>& palette,
                                  std::string* error = nullptr);

// Samples imported GLB rotation tracks in the same topological order used by the rig builder.
bool deformGltfPrimitivesWithRagdoll(const GltfAsset& asset, std::size_t skinIndex,
                                    const JoltRagdollDefinition& definition,
                                    JoltRagdollHandle ragdoll,
                                    const JoltPhysicsWorld& physics,
                                    std::vector<MeshData>& deformedMeshes,
                                    std::string* error = nullptr);

// Samples imported GLB rotation tracks in the same topological order used by the rig builder.
bool sampleGltfRagdollPose(const GltfAsset& asset, std::size_t skinIndex,
                           std::size_t animationIndex, float timeSeconds,
                           std::vector<Quat>& localJointTargets,
                           std::string* error = nullptr);

} // namespace meshy
