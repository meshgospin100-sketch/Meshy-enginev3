#include "Engine/World/WorldPartition.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace meshy {

std::size_t WorldCellCoordHash::operator()(WorldCellCoord value) const noexcept {
    const std::uint64_t x = static_cast<std::uint32_t>(value.x);
    const std::uint64_t z = static_cast<std::uint32_t>(value.z);
    std::uint64_t hash = (x << 32U) | z;
    hash ^= hash >> 30U;
    hash *= 0xbf58476d1ce4e5b9ULL;
    hash ^= hash >> 27U;
    hash *= 0x94d049bb133111ebULL;
    hash ^= hash >> 31U;
    return static_cast<std::size_t>(hash);
}

WorldPartition::WorldPartition(float cellSize) {
    setCellSize(cellSize);
}

bool WorldPartition::setCellSize(float cellSize) {
    if (!std::isfinite(cellSize) || cellSize <= 0.001f || !cells_.empty())
        return false;
    cellSize_ = cellSize;
    return true;
}

WorldCellCoord WorldPartition::coordinateFor(Vec3 worldPosition) const {
    if (!std::isfinite(worldPosition.x) || !std::isfinite(worldPosition.z))
        return {};
    const double x = std::floor(static_cast<double>(worldPosition.x) / cellSize_);
    const double z = std::floor(static_cast<double>(worldPosition.z) / cellSize_);
    const double low = static_cast<double>(std::numeric_limits<std::int32_t>::min());
    const double high = static_cast<double>(std::numeric_limits<std::int32_t>::max());
    return {
        static_cast<std::int32_t>(std::clamp(x, low, high)),
        static_cast<std::int32_t>(std::clamp(z, low, high))
    };
}

bool WorldPartition::addCell(WorldCell cell) {
    if (cells_.find(cell.coord) != cells_.end()) return false;
    cells_.emplace(cell.coord, std::move(cell));
    return true;
}

bool WorldPartition::removeCell(WorldCellCoord coord) {
    return cells_.erase(coord) != 0;
}

WorldCell* WorldPartition::findCell(WorldCellCoord coord) {
    const auto it = cells_.find(coord);
    return it == cells_.end() ? nullptr : &it->second;
}

const WorldCell* WorldPartition::findCell(WorldCellCoord coord) const {
    const auto it = cells_.find(coord);
    return it == cells_.end() ? nullptr : &it->second;
}

float WorldPartition::distanceToCellCenterXZ(Vec3 position,
                                              WorldCellCoord coord) const {
    const float half = cellSize_ * 0.5f;
    const float centerX = (static_cast<float>(coord.x) * cellSize_) + half;
    const float centerZ = (static_cast<float>(coord.z) * cellSize_) + half;
    return std::sqrt((position.x - centerX) * (position.x - centerX) +
                     (position.z - centerZ) * (position.z - centerZ));
}

std::vector<WorldStreamingEvent> WorldPartition::updateStreaming(
    Vec3 cameraPosition, float loadRadius, float unloadRadius,
    std::size_t maxLoadsPerUpdate) {
    std::vector<WorldStreamingEvent> events;
    if (!std::isfinite(cameraPosition.x) || !std::isfinite(cameraPosition.z) ||
        !std::isfinite(loadRadius) || !std::isfinite(unloadRadius) ||
        loadRadius < 0.0f || unloadRadius < loadRadius) {
        return events;
    }

    struct Candidate {
        WorldCell* cell = nullptr;
        float distance = 0.0f;
    };
    std::vector<Candidate> loads;
    for (auto& entry : cells_) {
        WorldCell& cell = entry.second;
        const float distance = distanceToCellCenterXZ(cameraPosition, cell.coord);
        if (cell.state == WorldCellState::Loaded) {
            if (distance > unloadRadius) {
                cell.state = WorldCellState::Unloaded;
                events.push_back({WorldStreamingAction::Unload, cell.coord, distance});
            }
        } else if (distance <= loadRadius) {
            loads.push_back({&cell, distance});
        }
    }

    std::sort(loads.begin(), loads.end(), [](const Candidate& a, const Candidate& b) {
        if (a.distance != b.distance) return a.distance < b.distance;
        if (a.cell->coord.x != b.cell->coord.x)
            return a.cell->coord.x < b.cell->coord.x;
        return a.cell->coord.z < b.cell->coord.z;
    });

    const std::size_t count = std::min(maxLoadsPerUpdate, loads.size());
    for (std::size_t i = 0; i < count; ++i) {
        Candidate& candidate = loads[i];
        candidate.cell->state = WorldCellState::Loaded;
        events.push_back({WorldStreamingAction::Load,
                          candidate.cell->coord, candidate.distance});
    }
    return events;
}

std::size_t WorldPartition::loadedCellCount() const {
    std::size_t count = 0;
    for (const auto& entry : cells_)
        if (entry.second.state == WorldCellState::Loaded) ++count;
    return count;
}

void WorldPartition::unloadAll() {
    for (auto& entry : cells_) entry.second.state = WorldCellState::Unloaded;
}

} // namespace meshy
