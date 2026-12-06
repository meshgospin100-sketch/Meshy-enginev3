#include "Engine/Core/Application.h"
#include "Engine/Assets/AssetFactory.h"
#include "Engine/ECS/Component.h"

#include <cassert>
#include <cmath>

int main() {
    meshy::Application app;
    assert(app.initialize());
    assert(app.advancedPhysics().isInitialized());

    auto& floor = app.scene().createObject("Ground");
    meshy::RigidBodyDesc ground;
    ground.position = {0.0f, -0.5f, 0.0f};
    ground.halfExtents = {30.0f, 0.5f, 30.0f};
    ground.mass = 0.0f;
    ground.useGravity = false;
    assert(app.attachRigidBody(floor, ground));

    meshy::PropAssetSettings propSettings;
    propSettings.physics.mass = 8.0f;
    propSettings.physics.colliderHalfExtents = {0.25f, 0.25f, 0.25f};
    auto& prop = meshy::AssetFactory::createProp(app.scene(), "Dynamic Crate", propSettings);
    prop.transform().setPosition({3.0f, 3.0f, 0.0f});

    meshy::CharacterAssetSettings characterSettings;
    auto& character = meshy::AssetFactory::createCharacter(app.scene(), "Player", characterSettings);
    character.transform().setPosition({0.0f, 0.9f, 0.0f});
    assert(app.setCharacterInput(character.entity(), {1.0f, 0.0f, 0.0f}, false, true));

    meshy::VehicleAssetSettings vehicleSettings;
    vehicleSettings.playerControlled = true;
    auto& vehicle = meshy::AssetFactory::createVehicle(app.scene(), "Car", vehicleSettings);
    assert(vehicle.transform().position().y > 0.5f);
    assert(app.setVehicleInput(vehicle.entity(), meshy::VehicleInput{0.7f, 0.0f, 0.15f, 0.0f}));

    for (int i = 0; i < 180; ++i) app.update(1.0f / 60.0f);

    const auto* propBody = app.scene().registry().tryGet<meshy::PhysicsBodyComponent>(prop.entity());
    assert(propBody && app.physics().valid(propBody->handle));
    const auto* characterController = app.scene().registry().tryGet<meshy::CharacterControllerComponent>(character.entity());
    assert(characterController && character.transform().position().x > 0.1f);
    const auto* vehicleComponent = app.scene().registry().tryGet<meshy::VehicleComponent>(vehicle.entity());
    assert(vehicleComponent);
    assert(std::isfinite(vehicleComponent->state.position.y));
    assert(std::isfinite(vehicleComponent->state.speedKph));

    assert(app.removeObject(prop));
    app.shutdown();
    return 0;
}
