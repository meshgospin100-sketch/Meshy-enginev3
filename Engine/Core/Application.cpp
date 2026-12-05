#include "Engine/Core/Application.h"
#include "Engine/Core/Logger.h"
#include "Engine/ECS/Component.h"

#include <cmath>

namespace meshy {

bool Application::initialize() {
    if (initialized_) return true;
    initialized_ = true;
    Logger::info("Application initialized");
    return true;
}

void Application::update(float deltaSeconds) {
    if (!initialized_ || !std::isfinite(deltaSeconds) || deltaSeconds <= 0.0f) return;
    physics_.step(deltaSeconds);

    // Physics owns the simulation state; opted-in ECS entities receive the
    // resulting world-space body position before scene transforms are synced.
    scene_.registry().each<PhysicsBodyComponent>(
        [this](Entity entity, PhysicsBodyComponent& component) {
            if (!component.drivesTransform) return;
            PhysicsBody* body = physics_.body(component.handle);
            GameObject* object = scene_.find(entity);
            if (body && object) object->transform().setPosition(body->position);
        });
    scene_.synchronizeEcs();
}

bool Application::attachRigidBody(GameObject& object, const RigidBodyDesc& description,
                                  bool drivesTransform) {
    if (scene_.find(object.entity()) != &object ||
        scene_.registry().has<PhysicsBodyComponent>(object.entity())) {
        return false;
    }
    const BodyHandle body = physics_.createBody(description);
    scene_.registry().emplace<PhysicsBodyComponent>(
        object.entity(), PhysicsBodyComponent{body, drivesTransform});
    return true;
}

bool Application::removeObject(GameObject& object) {
    if (scene_.find(object.entity()) != &object) return false;
    if (PhysicsBodyComponent* component =
            scene_.registry().tryGet<PhysicsBodyComponent>(object.entity())) {
        physics_.destroyBody(component->handle);
    }
    return scene_.removeObject(&object);
}

void Application::shutdown() {
    if (!initialized_) return;
    scene_.clear();
    physics_ = PhysicsWorld{};
    initialized_ = false;
    Logger::info("Application shutdown");
}

} // namespace meshy
