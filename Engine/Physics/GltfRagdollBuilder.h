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

} // namespace meshy
