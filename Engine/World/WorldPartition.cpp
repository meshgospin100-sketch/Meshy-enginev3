#include "Engine/World/WorldPartition.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "Engine/Scene/Scene.h"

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

WorldPartition::WorldPartition(float cellSize) { setCellSize(cellSize); }

bool WorldPartition::setCellSize(float cellSize) {
    if (!std::isfinite(cellSize) || cellSize <= 0.001f || !cells_.empty()) return false;
    cellSize_ = cellSize;
    return true;
}

WorldCellCoord WorldPartition::coordinateFor(Vec3 p) const {
    if (!std::isfinite(p.x) || !std::isfinite(p.z)) return {};
    const double low = static_cast<double>(std::numeric_limits<std::int32_t>::min());
    const double high = static_cast<double>(std::numeric_limits<std::int32_t>::max());
    return {static_cast<std::int32_t>(std::clamp(std::floor(static_cast<double>(p.x) / cellSize_), low, high)),
            static_cast<std::int32_t>(std::clamp(std::floor(static_cast<double>(p.z) / cellSize_), low, high))};
}

bool WorldPartition::addCell(WorldCell cell) {
    return cells_.emplace(cell.coord, std::move(cell)).second;
}
bool WorldPartition::removeCell(WorldCellCoord coord) { return cells_.erase(coord) != 0; }
WorldCell* WorldPartition::findCell(WorldCellCoord coord) {
    auto it = cells_.find(coord); return it == cells_.end() ? nullptr : &it->second;
}
const WorldCell* WorldPartition::findCell(WorldCellCoord coord) const {
    auto it = cells_.find(coord); return it == cells_.end() ? nullptr : &it->second;
}

float WorldPartition::distanceToCellCenterXZ(Vec3 p, WorldCellCoord c) const {
    const float x = static_cast<float>(c.x) * cellSize_ + cellSize_ * 0.5f;
    const float z = static_cast<float>(c.z) * cellSize_ + cellSize_ * 0.5f;
    return std::sqrt((p.x-x)*(p.x-x) + (p.z-z)*(p.z-z));
}

std::vector<WorldStreamingEvent> WorldPartition::updateStreaming(
    Vec3 camera, float loadRadius, float unloadRadius, std::size_t maxLoads) {
    std::vector<WorldStreamingEvent> events;
    if (!std::isfinite(camera.x) || !std::isfinite(camera.z) ||
        !std::isfinite(loadRadius) || !std::isfinite(unloadRadius) ||
        loadRadius < 0.0f || unloadRadius < loadRadius) return events;
    struct Candidate { WorldCell* cell; float distance; };
    std::vector<Candidate> loads;
    for (auto& pair : cells_) {
        WorldCell& cell = pair.second;
        const float distance = distanceToCellCenterXZ(camera, cell.coord);
        if (cell.state == WorldCellState::Loaded) {
            if (distance > unloadRadius) {
                cell.state = WorldCellState::Unloaded;
                events.push_back({WorldStreamingAction::Unload, cell.coord, distance});
            }
        } else if (distance <= loadRadius) loads.push_back({&cell, distance});
    }
    std::sort(loads.begin(), loads.end(), [](const Candidate& a, const Candidate& b) {
        if (a.distance != b.distance) return a.distance < b.distance;
        if (a.cell->coord.x != b.cell->coord.x) return a.cell->coord.x < b.cell->coord.x;
        return a.cell->coord.z < b.cell->coord.z;
    });
    const std::size_t count = std::min(maxLoads, loads.size());
    for (std::size_t i=0; i<count; ++i) {
        loads[i].cell->state = WorldCellState::Loaded;
        events.push_back({WorldStreamingAction::Load, loads[i].cell->coord, loads[i].distance});
    }
    return events;
}

std::size_t WorldPartition::loadedCellCount() const {
    std::size_t count=0;
    for (const auto& pair : cells_) if (pair.second.state == WorldCellState::Loaded) ++count;
    return count;
}
void WorldPartition::unloadAll() {
    for (auto& pair : cells_) pair.second.state = WorldCellState::Unloaded;
}

std::uint64_t WorldPartition::actorId(Entity entity) {
    if (!entity) return 0;
    return ((static_cast<std::uint64_t>(entity.generation) << 32U) | entity.index) + 1U;
}
Entity WorldPartition::entityFromActorId(std::uint64_t id) {
    if (id == 0) return {};
    --id;\n    return {static_cast<std::uint32_t>(id), static_cast<std::uint32_t>(id >> 32U)};
}

std::size_t WorldPartition::applyStreamingEvents(
    Scene& scene, const std::vector<WorldStreamingEvent>& events) const {
    std::size_t changed = 0;
    for (const WorldStreamingEvent& event : events) {
        const WorldCell* cell = findCell(event.cell);
        if (!cell) continue;
        const bool active = event.action == WorldStreamingAction::Load;
        for (std::uint64_t id : cell->actorIds) {
            GameObject* object = scene.find(entityFromActorId(id));
            if (!object || object->active() == active) continue;
            object->setActive(active);
            ++changed;
        }
    }
    return changed;
}

} // namespace meshy
