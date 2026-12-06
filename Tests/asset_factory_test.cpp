#include "Engine/Assets/AssetFactory.h"
#include "Engine/ECS/Component.h"

#include <cassert>
#include <cmath>

int main() {
    meshy::Scene scene;

    meshy::CharacterAssetSettings characterSettings;
    characterSettings.sourceAsset = "characters/player.glb";
    characterSettings.controller.walkSpeed = 5.25f;
    auto& character = meshy::AssetFactory::createCharacter(scene, "Player", characterSettings);
    const auto* characterAsset = scene.registry().tryGet<meshy::AssetComponent>(character.entity());
    const auto* controller = scene.registry().tryGet<meshy::CharacterControllerComponent>(character.entity());
    assert(characterAsset && characterAsset->kind == meshy::AssetKind::Character);
    assert(characterAsset->sourceAsset == "characters/player.glb");
    assert(controller && std::abs(controller->walkSpeed - 5.25f) < 0.001f);
    assert(scene.registry().has<meshy::BoxColliderComponent>(character.entity()));

    meshy::VehicleAssetSettings vehicleSettings;
    vehicleSettings.sourceAsset = "vehicles/sports_car.glb";
    vehicleSettings.vehicle.mass = 1550.0f;
    vehicleSettings.playerControlled = true;
    auto& vehicle = meshy::AssetFactory::createVehicle(scene, "Sports Car", vehicleSettings);
    const auto* vehicleAsset = scene.registry().tryGet<meshy::AssetComponent>(vehicle.entity());
    const auto* vehicleComponent = scene.registry().tryGet<meshy::VehicleComponent>(vehicle.entity());
    assert(vehicleAsset && vehicleAsset->kind == meshy::AssetKind::Vehicle);
    assert(vehicleComponent && vehicleComponent->playerControlled);
    assert(std::abs(vehicleComponent->config.mass - 1550.0f) < 0.001f);

    meshy::PropAssetSettings propSettings;
    propSettings.physics.mass = 12.0f;
    propSettings.physics.interactive = true;
    propSettings.physics.colliderHalfExtents = {0.4f, 0.8f, 0.3f};
    auto& prop = meshy::AssetFactory::createProp(scene, "Crate", propSettings);
    const auto* propAsset = scene.registry().tryGet<meshy::AssetComponent>(prop.entity());
    const auto* propComponent = scene.registry().tryGet<meshy::PropComponent>(prop.entity());
    assert(propAsset && propAsset->kind == meshy::AssetKind::Prop);
    assert(propComponent && propComponent->interactive && !propComponent->staticCollider);
    assert(scene.registry().has<meshy::BoxColliderComponent>(prop.entity()));
    assert(scene.objects().size() == 3);
    return 0;
}
