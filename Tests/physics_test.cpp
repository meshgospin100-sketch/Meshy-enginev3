#include "Engine/Physics/PhysicsWorld.h"

#include <cassert>
#include <cmath>

int main() {
    meshy::PhysicsWorld world;
    world.setGravity({0.0f, -9.81f, 0.0f});

    meshy::RigidBodyDesc floorDesc;
    floorDesc.position = {0.0f, -1.0f, 0.0f};
    floorDesc.halfExtents = {5.0f, 0.5f, 5.0f};
    floorDesc.mass = 0.0f;
    floorDesc.useGravity = false;
    const meshy::BodyHandle floor = world.createBody(floorDesc);

    meshy::RigidBodyDesc boxDesc;
    boxDesc.position = {0.0f, 3.0f, 0.0f};
    boxDesc.halfExtents = {0.5f, 0.5f, 0.5f};
    boxDesc.mass = 1.0f;
    boxDesc.restitution = 0.0f;
    const meshy::BodyHandle box = world.createBody(boxDesc);

    for (int i = 0; i < 240; ++i) world.step(1.0f / 60.0f);
    const meshy::PhysicsBody* settled = world.body(box);
    assert(settled != nullptr);
    assert(settled->position.y > -0.1f);
    assert(settled->position.y < 0.1f);
    assert(!world.contacts().empty());

    assert(world.destroyBody(floor));
    assert(!world.valid(floor));
    assert(world.valid(box));

    meshy::PhysicsBody a;
    meshy::PhysicsBody b;
    a.position = {0,0,0};
    b.position = {0.5f,0,0};
    assert(meshy::PhysicsWorld::overlaps(meshy::PhysicsWorld::bounds(a),
                                         meshy::PhysicsWorld::bounds(b)));
}
