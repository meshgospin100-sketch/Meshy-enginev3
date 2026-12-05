#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "Engine/Math/Math.h"
#include "Engine/ECS/Entity.h"\n#include "Engine/ECS/Entity.h"

namespace meshy {

class Scene;

struct WorldCellCoord {
    std::int32_t x = 0;
    std::int32_t z = 0;

    bool operator==(const WorldCellCoord& rhs) const {
        return x == rhs.x && z == rhs.z;
    }
};

struct WorldCellCoordHash {
    std::size_t operator()(WorldCellCoord value) const noexcept;
};

enum class WorldCellState : std::uint8_t { Unloaded, Loaded };

struct WorldCell {
    WorldCellCoord coord{};
    std::string name;
    std::vector<std::uint64_t> actorIds;
    WorldCellState state = WorldCellState::Unloaded;
};

enum class WorldStreamingAction : std::uint8_t { Load, Unload };

struct WorldStreamingEvent {
    WorldStreamingAction action = WorldStreamingAction::Load;
    WorldCellCoord cell{};
    float distance = 0.0f;
};

// CPU-side world partition planner. It keeps persistent cell/actor identity and
// produces deterministic load/unload requests around a moving camera. The host
// decides how cell payloads are read and instantiated.
class WorldPartition {
public:
    explicit WorldPartition(float cellSize = 128.0f);

    bool setCellSize(float cellSize);
    float cellSize() const { return cellSize_; }

    WorldCellCoord coordinateFor(Vec3 worldPosition) const;
    bool addCell(WorldCell cell);
    bool removeCell(WorldCellCoord coord);
    WorldCell* findCell(WorldCellCoord coord);
    const WorldCell* findCell(WorldCellCoord coord) const;

    // loadRadius/unloadRadius are measured from camera to cell center in XZ.
    // unloadRadius should be >= loadRadius to prevent boundary thrashing.
    std::vector<WorldStreamingEvent> updateStreaming(
        Vec3 cameraPosition, float loadRadius, float unloadRadius,
        std::size_t maxLoadsPerUpdate);

    std::size_t cellCount() const { return cells_.size(); }
    std::size_t loadedCellCount() const;
    void unloadAll();
    static std::uint64_t actorId(Entity entity);
    static Entity entityFromActorId(std::uint64_t actorId);
    std::size_t applyStreamingEvents(Scene& scene,
        const std::vector<WorldStreamingEvent>& events) const;

private:
    float distanceToCellCenterXZ(Vec3 position, WorldCellCoord coord) const;

    float cellSize_ = 128.0f;
    std::unordered_map<WorldCellCoord, WorldCell, WorldCellCoordHash> cells_;
};

} // namespace meshy
