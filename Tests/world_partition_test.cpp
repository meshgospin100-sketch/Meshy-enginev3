#include "Engine/World/WorldPartition.h"

#include <cassert>
#include <cmath>

int main() {
    meshy::WorldPartition world(100.0f);
    assert(std::abs(world.cellSize() - 100.0f) < 0.001f);
    assert(!world.setCellSize(0.0f));

    const auto negative = world.coordinateFor({-0.1f, 0.0f, -100.1f});
    assert(negative.x == -1);
    assert(negative.z == -2);

    for (int x = -2; x <= 2; ++x) {
        for (int z = -2; z <= 2; ++z) {
            meshy::WorldCell cell;
            cell.coord = {x, z};
            cell.name = "Cell";
            cell.actorIds.push_back(static_cast<std::uint64_t>((x + 3) * 10 + z + 3));
            assert(world.addCell(cell));
            assert(!world.addCell(cell));
        }
    }
    assert(world.cellCount() == 25);

    // A one-cell budget loads the nearest cell first, with deterministic ties.
    const auto first = world.updateStreaming({50.0f, 0.0f, 50.0f},
                                               180.0f, 260.0f, 1);
    assert(first.size() == 1);
    assert(first[0].action == meshy::WorldStreamingAction::Load);
    assert(first[0].cell.x == 0 && first[0].cell.z == 0);
    assert(world.loadedCellCount() == 1);

    const auto next = world.updateStreaming({50.0f, 0.0f, 50.0f},
                                              180.0f, 260.0f, 8);
    assert(next.size() == 8);
    assert(world.loadedCellCount() == 9);

    // Hysteresis keeps cells loaded between the two radii.
    const auto stable = world.updateStreaming({170.0f, 0.0f, 50.0f},
                                                100.0f, 260.0f, 0);
    assert(world.loadedCellCount() == 9);
    (void)stable;

    // Moving far away unloads old cells; load budget is still respected.
    const auto moved = world.updateStreaming({850.0f, 0.0f, 850.0f},
                                               120.0f, 180.0f, 2);
    assert(world.loadedCellCount() <= 2);
    assert(moved.size() >= 9);
    for (const auto& event : moved)
        assert(event.action == meshy::WorldStreamingAction::Unload ||
               event.action == meshy::WorldStreamingAction::Load);

    world.unloadAll();
    assert(world.loadedCellCount() == 0);
    assert(world.removeCell({0, 0}));
    assert(world.findCell({0, 0}) == nullptr);
    return 0;
}
