#include "Engine/World/WorldPartition.h"
#include "Engine/Scene/Scene.h"
#include <cassert>

int main() {
    meshy::Scene scene;
    meshy::GameObject& cityBlock = scene.createObject("City Block");
    meshy::GameObject& lamp = scene.createObject("Street Lamp");
    meshy::WorldPartition world(100.0f);
    meshy::WorldCell cell;
    cell.coord = {0,0};
    cell.actorIds = {meshy::WorldPartition::actorId(cityBlock.entity()),
                     meshy::WorldPartition::actorId(lamp.entity())};
    assert(world.addCell(cell));
    assert(cityBlock.active() && lamp.active());

    const auto load = world.updateStreaming({50,0,50}, 100, 150, 1);
    assert(world.applyStreamingEvents(scene, load) == 0);
    assert(cityBlock.active() && lamp.active());

    const auto unload = world.updateStreaming({900,0,900}, 10, 20, 0);
    assert(unload.size() == 1);
    assert(world.applyStreamingEvents(scene, unload) == 2);
    assert(!cityBlock.active() && !lamp.active());

    const auto reload = world.updateStreaming({50,0,50}, 100, 150, 1);
    assert(world.applyStreamingEvents(scene, reload) == 2);
    assert(cityBlock.active() && lamp.active());

    const auto encoded = meshy::WorldPartition::actorId(cityBlock.entity());
    assert(meshy::WorldPartition::entityFromActorId(encoded) == cityBlock.entity());
    return 0;
}
