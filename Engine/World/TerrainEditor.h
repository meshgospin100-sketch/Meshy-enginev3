#pragma once

#include "Engine/Runtime/RuntimeSystems.h"

#include <cstdint>
#include <string>
#include <vector>

namespace meshy {

enum class TerrainTool {
    Raise, Lower, Smooth, Flatten, Ramp, Terrace,
    HydraulicErosion, ThermalErosion, Weathering,
    Noise, Ridge, Valley, Slope
};
enum class TerrainPaintLayer : std::uint8_t { Grass, Rock, Sand, Mud, Snow, Count };
enum class TerrainFoliageType : std::uint8_t { Grass, Tree, Rock };

struct TerrainFoliageInstance {
    TerrainFoliageType type = TerrainFoliageType::Grass;
    Vec3 position{};
    float scale = 1.0f;
    float yaw = 0.0f;
    std::uint32_t seed = 0;
};
struct TerrainChunk {
    std::uint32_t x = 0, z = 0, width = 0, height = 0;
    MeshData mesh;
};
struct TerrainRayHit {
    bool hit = false;
    Vec3 point{};
    Vec3 normal{0,1,0};
    float distance = 0.0f;
};

class TerrainEditor {
public:
    explicit TerrainEditor(TerrainHeightfield& field);
    bool apply(TerrainTool tool, float centerX, float centerZ, float radius,
               float strength, float targetHeight = 0.0f,
               std::uint32_t seed = 1);
    bool paint(TerrainPaintLayer layer, float centerX, float centerZ,
               float radius, float strength, bool erase = false);
    float paintWeight(TerrainPaintLayer layer, std::uint32_t x,
                      std::uint32_t z) const;
    bool scatter(TerrainFoliageType type, float minX, float minZ,
                 float maxX, float maxZ, float spacing, float density,
                 std::uint32_t seed);
    void clearFoliage(TerrainFoliageType type);
    const std::vector<TerrainFoliageInstance>& foliage() const { return foliage_; }
    std::vector<TerrainChunk> buildChunks(std::uint32_t chunkQuads) const;
    bool saveHeightmap(const std::string& path) const;
    bool loadHeightmap(const std::string& path);
    // Complete terrain persistence: heightfield, material weights and foliage instances.
    bool saveState(const std::string& path) const;
    bool loadState(const std::string& path);
    bool exportHeightmapPgm(const std::string& path) const;
    bool importHeightmapPgm(const std::string& path);
    float groundHeight(float x, float z) const;
    Vec3 groundNormal(float x, float z) const;
    TerrainRayHit raycast(Vec3 origin, Vec3 direction,
                          float maxDistance, float step = 0.25f) const;
    MeshData collisionMesh() const;
    bool updateCollisionMesh(MeshData& destination) const;
    std::uint64_t revision() const { return revision_; }
private:
    std::size_t index(std::uint32_t x, std::uint32_t z) const;
    float sampleGrid(float x, float z) const;
    void markChanged() { ++revision_; }
    TerrainHeightfield& field_;
    std::vector<float> paintWeights_[static_cast<std::size_t>(TerrainPaintLayer::Count)];
    std::vector<TerrainFoliageInstance> foliage_;
    std::uint64_t revision_ = 0;
};

} // namespace meshy
