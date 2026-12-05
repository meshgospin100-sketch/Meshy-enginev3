#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Engine/Runtime/RuntimeSystems.h"

namespace meshy {

struct GltfPrimitive {
    MeshData mesh;
    std::vector<SkinInfluence> skin;
    std::vector<MorphTarget> morphTargets;
    std::int32_t materialIndex = -1;
    std::uint32_t sourceMeshIndex = 0;
};

struct GltfNode {
    std::string name;
    std::int32_t parent = -1;
    std::int32_t mesh = -1;
    std::int32_t skin = -1;
    Vec3 translation{};
    Vec3 rotation{};
    Vec3 scale{1.0f, 1.0f, 1.0f};
};

struct GltfImageSource {
    std::string uri;
    std::string mimeType;
    std::vector<std::uint8_t> encodedBytes;
};

struct GltfMaterial {
    PbrMaterial pbr;
    std::int32_t baseColorImage = -1;
    std::int32_t metallicRoughnessImage = -1;
};

struct GltfSkin {
    std::string name;
    // glTF JOINTS_0 values index this skin-local list, not the global node array.
    std::vector<std::uint32_t> jointNodeIndices;
    std::vector<Mat4> inverseBindMatrices;
};

struct GltfAsset {
    std::vector<GltfPrimitive> primitives;
    std::vector<GltfNode> nodes;
    Skeleton skeleton;
    std::vector<GltfSkin> skins;
    std::vector<AnimationClip> animations;
    std::vector<GltfMaterial> materials;
    std::vector<GltfImageSource> images;

    bool buildSkinPalette(std::size_t skinIndex, std::vector<Mat4>& palette,
                          std::string* error = nullptr) const;
};

class GltfImporter {
public:
    static bool loadFile(const std::string& path, GltfAsset& destination,
                         std::string* error = nullptr);
    static bool loadGlbBytes(const std::vector<std::uint8_t>& bytes,
                             GltfAsset& destination,
                             std::string* error = nullptr);
};

} // namespace meshy
