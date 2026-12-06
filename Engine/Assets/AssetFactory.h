#pragma once

#include <string>
#include "Engine/Scene/Scene.h"
#include "Engine/ECS/Component.h"

namespace meshy {

struct CharacterAssetSettings {
    CharacterControllerComponent controller{};
    std::string sourceAsset;
};

struct VehicleAssetSettings {
    VehicleConfig vehicle{};
    std::string sourceAsset;
    bool playerControlled = false;
};

struct PropAssetSettings {
    PropComponent physics{};
    std::string sourceAsset;
};

class AssetFactory {
public:
    static GameObject& createCharacter(Scene& scene, const std::string& name,
                                       const CharacterAssetSettings& settings = {});
    static GameObject& createVehicle(Scene& scene, const std::string& name,
                                     const VehicleAssetSettings& settings = {});
    static GameObject& createProp(Scene& scene, const std::string& name,
                                  const PropAssetSettings& settings = {});
};

} // namespace meshy
