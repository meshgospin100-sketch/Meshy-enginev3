#include "Engine/Physics/JoltPhysicsWorld.h"

#include <cassert>
#include <cmath>

int main() {
    meshy::JoltPhysicsWorld physics;
    assert(physics.initialize());

    const auto floor = physics.createBox({0.0f, -0.5f, 0.0f}, {8.0f, 0.5f, 8.0f}, 0.0f);
    const auto crate = physics.createBox({0.0f, 4.0f, 0.0f}, {0.5f, 0.5f, 0.5f}, 5.0f);
    assert(floor && crate);

    for (int i = 0; i < 240; ++i) physics.step(1.0f / 60.0f);

    meshy::Vec3 position;
    meshy::Quat rotation;
    assert(physics.getTransform(crate, position, rotation));
    assert(std::isfinite(position.y));
    assert(position.y > 0.35f && position.y < 0.8f);

    assert(physics.addImpulse(crate, {2.0f, 0.0f, 0.0f}));
    physics.step(1.0f / 60.0f);
    meshy::Vec3 afterImpulse;
    assert(physics.getTransform(crate, afterImpulse, rotation));
    assert(afterImpulse.x > position.x);

    assert(physics.destroyBody(crate));
    assert(!physics.getTransform(crate, position, rotation));
    physics.shutdown();
    return 0;
}
