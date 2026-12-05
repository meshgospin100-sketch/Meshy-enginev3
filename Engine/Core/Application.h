#pragma once

#include "Engine/Physics/PhysicsWorld.h"
#include "Engine/Scene/Scene.h"

namespace meshy {

class Application {
public:
    bool initialize();
    void update(float deltaSeconds);
    void shutdown();
    bool isInitialized() const { return initialized_; }

    Scene& scene() { return scene_; }
    const Scene& scene() const { return scene_; }
    PhysicsWorld& physics() { return physics_; }
    const PhysicsWorld& physics() const { return physics_; }

    bool attachRigidBody(GameObject& object, const RigidBodyDesc& description,
                         bool drivesTransform = true);
    bool removeObject(GameObject& object);

private:
    Scene scene_;
    PhysicsWorld physics_;
    bool initialized_ = false;
};

} // namespace meshy
