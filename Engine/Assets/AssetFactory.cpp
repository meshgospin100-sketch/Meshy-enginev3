#include "Engine/Assets/AssetFactory.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace meshy {
namespace {
bool finitePositive(float value) {
    return std::isfinite(value) && value > 0.0f;
}
}

GameObject& AssetFactory::createCharacter(Scene& scene, const std::string& name,
                                          const CharacterAssetSettings& settings) {
    GameObject& object = scene.createObject(name.empty() ? "Character" : name);
    CharacterControllerComponent controller = settings.controller;
    controller.capsuleRadius = finitePositive(controller.capsuleRadius)
        ? std::clamp(controller.capsuleRadius, 0.05f, 2.0f) : 0.35f;
    controller.capsuleHeight = finitePositive(controller.capsuleHeight)
        ? std::clamp(controller.capsuleHeight, controller.capsuleRadius * 2.0f, 10.0f) : 1.8f;
    controller.walkSpeed = std::clamp(std::isfinite(controller.walkSpeed) ? controller.walkSpeed : 4.5f, 0.0f, 50.0f);
    controller.runSpeed = std::clamp(std::isfinite(controller.runSpeed) ? controller.runSpeed : 7.0f, controller.walkSpeed, 70.0f);
    controller.acceleration = std::clamp(std::isfinite(controller.acceleration) ? controller.acceleration : 18.0f, 0.0f, 200.0f);
    controller.airControl = std::clamp(std::isfinite(controller.airControl) ? controller.airControl : 0.25f, 0.0f, 1.0f);
    controller.jumpSpeed = std::clamp(std::isfinite(controller.jumpSpeed) ? controller.jumpSpeed : 5.5f, 0.0f, 40.0f);
    controller.stepHeight = std::clamp(std::isfinite(controller.stepHeight) ? controller.stepHeight : 0.3f, 0.0f, 1.5f);
    controller.slopeLimitDegrees = std::clamp(std::isfinite(controller.slopeLimitDegrees) ? controller.slopeLimitDegrees : 48.0f, 0.0f, 89.0f);
    scene.registry().emplace<AssetComponent>(object.entity(), AssetComponent{AssetKind::Character, settings.sourceAsset, 1});
    scene.registry().emplace<CharacterControllerComponent>(object.entity(), controller);
    scene.registry().emplace<BoxColliderComponent>(object.entity(),
        BoxColliderComponent{{controller.capsuleRadius, controller.capsuleHeight * 0.5f, controller.capsuleRadius}, {}, 0.0f});
    scene.synchronizeEcs();
    return object;
}

GameObject& AssetFactory::createVehicle(Scene& scene, const std::string& name,
                                        const VehicleAssetSettings& settings) {
    GameObject& object = scene.createObject(name.empty() ? "Vehicle" : name);
    VehicleComponent vehicle;
    vehicle.config = settings.vehicle;
    vehicle.playerControlled = settings.playerControlled;
    vehicle.config.mass = std::clamp(std::isfinite(vehicle.config.mass) ? vehicle.config.mass : 1400.0f, 100.0f, 50000.0f);
    vehicle.config.wheelRadius = std::clamp(std::isfinite(vehicle.config.wheelRadius) ? vehicle.config.wheelRadius : 0.34f, 0.08f, 2.0f);
    vehicle.config.wheelbase = std::clamp(std::isfinite(vehicle.config.wheelbase) ? vehicle.config.wheelbase : 2.65f, 0.5f, 12.0f);
    vehicle.config.trackWidth = std::clamp(std::isfinite(vehicle.config.trackWidth) ? vehicle.config.trackWidth : 1.58f, 0.5f, 8.0f);
    vehicle.config.suspensionRestLength = std::clamp(std::isfinite(vehicle.config.suspensionRestLength) ? vehicle.config.suspensionRestLength : 0.32f, 0.05f, 1.5f);
    if (std::abs(object.transform().position().y) < 1.0e-4f)
        object.transform().setPosition({object.transform().position().x, 0.85f, object.transform().position().z});
    vehicle.state.position = object.transform().position();
    scene.registry().emplace<AssetComponent>(object.entity(), AssetComponent{AssetKind::Vehicle, settings.sourceAsset, 1});
    scene.registry().emplace<VehicleComponent>(object.entity(), vehicle);
    scene.registry().emplace<BoxColliderComponent>(object.entity(),
        BoxColliderComponent{{vehicle.config.wheelbase * 0.5f, 0.45f, vehicle.config.trackWidth * 0.75f}, {}, 0.0f});
    scene.synchronizeEcs();
    return object;
}

GameObject& AssetFactory::createProp(Scene& scene, const std::string& name,
                                     const PropAssetSettings& settings) {
    GameObject& object = scene.createObject(name.empty() ? "Prop" : name);
    PropComponent prop = settings.physics;
    const auto safeExtent = [](float v) {
        return std::clamp(std::isfinite(v) ? std::abs(v) : 0.5f, 0.01f, 1000.0f);
    };
    prop.colliderHalfExtents = {safeExtent(prop.colliderHalfExtents.x),
                                safeExtent(prop.colliderHalfExtents.y),
                                safeExtent(prop.colliderHalfExtents.z)};
    prop.mass = std::clamp(std::isfinite(prop.mass) ? prop.mass : 0.0f, 0.0f, 1000000.0f);
    prop.friction = std::clamp(std::isfinite(prop.friction) ? prop.friction : 0.6f, 0.0f, 4.0f);
    prop.restitution = std::clamp(std::isfinite(prop.restitution) ? prop.restitution : 0.05f, 0.0f, 1.0f);
    prop.staticCollider = prop.mass <= 0.0f;
    scene.registry().emplace<AssetComponent>(object.entity(), AssetComponent{AssetKind::Prop, settings.sourceAsset, 1});
    scene.registry().emplace<PropComponent>(object.entity(), prop);
    scene.registry().emplace<BoxColliderComponent>(object.entity(),
        BoxColliderComponent{prop.colliderHalfExtents, {}, prop.restitution});
    scene.synchronizeEcs();
    return object;
}

} // namespace meshy
