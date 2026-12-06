#include "Engine/Assets/AssetFactory.h"
#include "Engine/ECS/Component.h"
#include "Engine/Scene/SceneSerializer.h"
#include <cstdio>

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

    const char* file = "asset_factory_roundtrip.mshy";
    std::string error;
    assert(meshy::SceneSerializer::save(scene, file, &error));
    meshy::Scene restored;
    assert(meshy::SceneSerializer::load(restored, file, &error));
    assert(restored.objects().size() == 3);
    const auto* restoredCharacter = restored.registry().tryGet<meshy::CharacterControllerComponent>(restored.objects()[0]->entity());
    const auto* restoredVehicle = restored.registry().tryGet<meshy::VehicleComponent>(restored.objects()[1]->entity());
    const auto* restoredProp = restored.registry().tryGet<meshy::PropComponent>(restored.objects()[2]->entity());
    assert(restoredCharacter && std::abs(restoredCharacter->walkSpeed - 5.25f) < 0.001f);
    assert(restoredVehicle && restoredVehicle->playerControlled);
    assert(std::abs(restoredVehicle->config.mass - 1550.0f) < 0.001f);
    assert(restoredProp && restoredProp->interactive && std::abs(restoredProp->mass - 12.0f) < 0.001f);
    std::remove(file);
    return 0;
}
