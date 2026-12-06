#include "Engine/Scene/Scene.h"
#include "Engine/ECS/Component.h"

#include <cassert>

int main() {
    meshy::Scene scene;
    auto& parent = scene.createObject("Parent");
    auto& child = scene.createObject("Child");
    parent.transform().setPosition({10.0f, 0.0f, 0.0f});
    child.transform().setPosition({0.0f, 2.0f, 0.0f});

    assert(child.setParent(&parent));
    assert(child.parent() == &parent);
    const meshy::Vec3 world = child.transform().worldPosition();
    assert(std::abs(world.x - 10.0f) < 0.001f);
    assert(std::abs(world.y - 2.0f) < 0.001f);

    // A parent cannot be attached beneath one of its descendants.
    assert(!parent.setParent(&child));
    scene.synchronizeEcs();
    const auto* childTransform = scene.registry().tryGet<meshy::TransformComponent>(child.entity());
    assert(childTransform != nullptr);
    assert(childTransform->parent == parent.entity());
    const meshy::Vec3 ecsWorld = meshy::transformPoint(childTransform->worldMatrix, {});
    assert(std::abs(ecsWorld.x - 10.0f) < 0.001f);

    assert(scene.removeObject(&parent));
    assert(child.parent() == nullptr);
    assert(scene.objects().size() == 1);
    assert(scene.removeObject(&child));
    assert(scene.objects().empty());
    assert(scene.registry().entityCount() == 0);
}
