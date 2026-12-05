#include "Engine/Core/Application.h"
#include "Engine/ECS/Component.h"

#include <cassert>
#include <cmath>

int main() {
    meshy::Application app;
    assert(app.initialize());

    auto& floor = app.scene().createObject("Floor");
    auto& box = app.scene().createObject("Falling Box");

    meshy::RigidBodyDesc floorBody;
    floorBody.position = {0.0f, -1.0f, 0.0f};
    floorBody.halfExtents = {4.0f, 0.5f, 4.0f};
    floorBody.mass = 0.0f;
    floorBody.useGravity = false;
    assert(app.attachRigidBody(floor, floorBody));

    meshy::RigidBodyDesc dynamicBody;
    dynamicBody.position = {0.0f, 3.0f, 0.0f};
    dynamicBody.halfExtents = {0.5f, 0.5f, 0.5f};
    dynamicBody.mass = 1.0f;
    assert(app.attachRigidBody(box, dynamicBody));

    for (int i = 0; i < 240; ++i) app.update(1.0f / 60.0f);
    assert(std::abs(box.transform().position().y) < 0.1f);
    const auto* transform =
        app.scene().registry().tryGet<meshy::TransformComponent>(box.entity());
    assert(transform != nullptr);
    assert(std::abs(transform->position.y) < 0.1f);

    assert(app.removeObject(box));
    assert(app.scene().registry().entityCount() == 1);
    app.shutdown();
}
