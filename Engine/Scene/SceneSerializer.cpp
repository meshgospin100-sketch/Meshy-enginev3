#include "Engine/Scene/SceneSerializer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <limits>
#include <map>
#include <sstream>
#include <vector>
#include <utility>

#include "Engine/Scene/Scene.h"
#include "Engine/ECS/Component.h"

namespace meshy {
namespace {

struct SerializedObject {
    std::string name;
    Vec3 position;
    Vec3 rotation;
    Vec3 scale;
    std::int64_t parentIndex = -1;
    bool hasScript = false;
    ScriptComponent script;
    bool hasAsset = false;
    AssetComponent asset;
    bool hasCharacter = false;
    CharacterControllerComponent character;
    bool hasVehicle = false;
    VehicleComponent vehicle;
    bool hasProp = false;
    PropComponent prop;
};

bool fail(std::string* error, const std::string& message) {
    if (error) *error = message;
    return false;
}

bool finite(Vec3 value) {
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

bool validScriptData(const ScriptComponent& script) {
    if (script.updateSource.size() > 1024U * 1024U ||
        script.eventSources.size() > 256U) return false;
    for (const auto& event : script.eventSources) {
        if (event.first.empty() || event.first.size() > 96U ||
            event.second.size() > 1024U * 1024U) return false;
    }
    return true;
}

} // namespace

bool SceneSerializer::save(const Scene& scene, const std::string& filePath,
                           std::string* error) {
    std::ofstream output(filePath, std::ios::out | std::ios::trunc);
    if (!output) return fail(error, "Could not open scene file for writing");

    const auto& objects = scene.objects();
    output << "MESHY_SCENE 3\n";
    output << objects.size() << '\n';
    output << std::setprecision(std::numeric_limits<float>::max_digits10);

    for (const auto& object : objects) {
        const Transform& transform = object->transform();
        std::int64_t parentIndex = -1;
        if (GameObject* parent = object->parent()) {
            for (std::size_t i = 0; i < objects.size(); ++i) {
                if (objects[i].get() == parent) {
                    parentIndex = static_cast<std::int64_t>(i);
                    break;
                }
            }
            if (parentIndex < 0) return fail(error, "Scene contains a parent outside its object list");
        }

        const Vec3 p = transform.position();
        const Vec3 r = transform.rotation();
        const Vec3 s = transform.scale();
        output << std::quoted(object->name()) << ' '
               << p.x << ' ' << p.y << ' ' << p.z << ' '
               << r.x << ' ' << r.y << ' ' << r.z << ' '
               << s.x << ' ' << s.y << ' ' << s.z << ' '
               << parentIndex << '\n';

        const ScriptComponent* script =
            scene.registry().tryGet<ScriptComponent>(object->entity());
        if (!script || (script->updateSource.empty() && script->eventSources.empty() && script->enabled)) {
            output << "0\n";
        } else {
            if (!validScriptData(*script)) return fail(error, "Script data exceeds scene serialization limits");
            output << "1 " << (script->enabled ? 1 : 0) << ' ' << std::quoted(script->updateSource)
                   << ' ' << script->eventSources.size() << '\n';
            std::map<std::string, std::string> orderedEvents(script->eventSources.begin(), script->eventSources.end());
            for (const auto& event : orderedEvents)
                output << std::quoted(event.first) << ' ' << std::quoted(event.second) << '\n';
        }

        const Registry& registry = scene.registry();
        const AssetComponent* asset = registry.tryGet<AssetComponent>(object->entity());
        output << (asset ? 1 : 0);
        if (asset) output << ' ' << static_cast<unsigned>(asset->kind) << ' '
                         << asset->schemaVersion << ' ' << std::quoted(asset->sourceAsset);
        output << '\n';

        const auto* character = registry.tryGet<CharacterControllerComponent>(object->entity());
        output << (character ? 1 : 0);
        if (character) output << ' ' << character->capsuleRadius << ' ' << character->capsuleHeight
            << ' ' << character->walkSpeed << ' ' << character->runSpeed << ' ' << character->acceleration
            << ' ' << character->airControl << ' ' << character->jumpSpeed << ' ' << character->stepHeight
            << ' ' << character->slopeLimitDegrees << ' ' << (character->enabled ? 1 : 0);
        output << '\n';

        const auto* vehicle = registry.tryGet<VehicleComponent>(object->entity());
        output << (vehicle ? 1 : 0);
        if (vehicle) {
            const auto& c = vehicle->config; const auto& in = vehicle->input;
            output << ' ' << c.mass << ' ' << c.wheelbase << ' ' << c.trackWidth << ' ' << c.wheelRadius
                << ' ' << c.suspensionRestLength << ' ' << c.suspensionTravel << ' ' << c.springRate
                << ' ' << c.compressionDamping << ' ' << c.reboundDamping << ' ' << c.steeringLockDegrees
                << ' ' << c.tireGrip << ' ' << c.engineIdleRpm << ' ' << c.engineRedlineRpm
                << ' ' << c.finalDrive << ' ' << c.drivetrainEfficiency << ' ' << c.brakeTorque
                << ' ' << c.handbrakeTorque << ' ' << (c.allWheelDrive ? 1 : 0) << ' '
                << (c.rearWheelDrive ? 1 : 0) << ' ' << (c.automaticTransmission ? 1 : 0) << ' '
                << (c.absEnabled ? 1 : 0) << ' ' << (c.tractionControlEnabled ? 1 : 0)
                << ' ' << in.throttle << ' ' << in.brake << ' ' << in.steering << ' ' << in.handbrake
                << ' ' << (vehicle->enabled ? 1 : 0) << ' ' << (vehicle->playerControlled ? 1 : 0);
        }
        output << '\n';

        const auto* prop = registry.tryGet<PropComponent>(object->entity());
        output << (prop ? 1 : 0);
        if (prop) output << ' ' << prop->colliderHalfExtents.x << ' ' << prop->colliderHalfExtents.y
            << ' ' << prop->colliderHalfExtents.z << ' ' << prop->mass << ' ' << prop->friction
            << ' ' << prop->restitution << ' ' << (prop->useGravity ? 1 : 0)
            << ' ' << (prop->interactive ? 1 : 0) << ' ' << (prop->staticCollider ? 1 : 0);
        output << '\n';
    }

    if (!output.good()) return fail(error, "An error occurred while writing the scene file");
    if (error) error->clear();
    return true;
}

bool SceneSerializer::load(Scene& scene, const std::string& filePath,
                           std::string* error) {
    std::ifstream input(filePath);
    if (!input) return fail(error, "Could not open scene file for reading");

    std::string magic;
    unsigned version = 0;
    std::size_t count = 0;
    if (!(input >> magic >> version) || magic != "MESHY_SCENE" ||
        (version != 1 && version != 2 && version != 3)) {
        return fail(error, "Unsupported or invalid Meshy scene header");
    }
    if (!(input >> count) || count > 100000) {
        return fail(error, "Invalid scene object count");
    }

    std::vector<SerializedObject> parsed;
    parsed.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        SerializedObject object;
        if (!(input >> std::quoted(object.name)
                    >> object.position.x >> object.position.y >> object.position.z
                    >> object.rotation.x >> object.rotation.y >> object.rotation.z
                    >> object.scale.x >> object.scale.y >> object.scale.z
                    >> object.parentIndex)) {
            return fail(error, "Scene file ended or became invalid while reading an object");
        }
        if (!finite(object.position) || !finite(object.rotation) || !finite(object.scale)) {
            return fail(error, "Scene contains a non-finite transform value");
        }
        if (object.parentIndex < -1 ||
            object.parentIndex >= static_cast<std::int64_t>(count) ||
            object.parentIndex == static_cast<std::int64_t>(i)) {
            return fail(error, "Scene contains an invalid parent index");
        }

        if (version >= 2) {
            int hasScript = 0;
            if (!(input >> hasScript) || (hasScript != 0 && hasScript != 1))
                return fail(error, "Scene contains an invalid script component marker");
            object.hasScript = hasScript == 1;
            if (object.hasScript) {
                int enabled = 0;
                std::size_t eventCount = 0;
                if (!(input >> enabled >> std::quoted(object.script.updateSource) >> eventCount) ||
                    (enabled != 0 && enabled != 1) || eventCount > 256U ||
                    object.script.updateSource.size() > 1024U * 1024U) {
                    return fail(error, "Scene contains invalid script component data");
                }
                object.script.enabled = enabled == 1;
                for (std::size_t eventIndex = 0; eventIndex < eventCount; ++eventIndex) {
                    std::string eventName;
                    std::string eventSource;
                    if (!(input >> std::quoted(eventName) >> std::quoted(eventSource)) ||
                        eventName.empty() || eventName.size() > 96U ||
                        eventSource.size() > 1024U * 1024U ||
                        !object.script.eventSources.emplace(eventName, eventSource).second) {
                        return fail(error, "Scene contains an invalid or duplicate script event");
                    }
                }
            }
        }
        if (version >= 3) {
            int marker = 0;
            if (!(input >> marker) || (marker != 0 && marker != 1)) return fail(error, "Invalid asset marker");
            object.hasAsset = marker == 1;
            if (object.hasAsset) {
                unsigned kind = 0;
                if (!(input >> kind >> object.asset.schemaVersion >> std::quoted(object.asset.sourceAsset)) ||
                    kind > 3 || object.asset.schemaVersion == 0 || object.asset.sourceAsset.size() > 4096U)
                    return fail(error, "Invalid asset component data");
                object.asset.kind = static_cast<AssetKind>(kind);
            }
            if (!(input >> marker) || (marker != 0 && marker != 1)) return fail(error, "Invalid character marker");
            object.hasCharacter = marker == 1;
            if (object.hasCharacter) {
                int enabled = 0; auto& c = object.character;
                if (!(input >> c.capsuleRadius >> c.capsuleHeight >> c.walkSpeed >> c.runSpeed
                    >> c.acceleration >> c.airControl >> c.jumpSpeed >> c.stepHeight >> c.slopeLimitDegrees >> enabled) ||
                    (enabled != 0 && enabled != 1) || !std::isfinite(c.capsuleRadius) ||
                    !std::isfinite(c.capsuleHeight) || !std::isfinite(c.walkSpeed) ||
                    !std::isfinite(c.runSpeed) || !std::isfinite(c.acceleration) ||
                    !std::isfinite(c.airControl) || !std::isfinite(c.jumpSpeed) ||
                    !std::isfinite(c.stepHeight) || !std::isfinite(c.slopeLimitDegrees) ||
                    c.capsuleRadius <= 0.0f || c.capsuleHeight < c.capsuleRadius * 2.0f)
                    return fail(error, "Invalid character controller data");
                c.enabled = enabled == 1;
            }
            if (!(input >> marker) || (marker != 0 && marker != 1)) return fail(error, "Invalid vehicle marker");
            object.hasVehicle = marker == 1;
            if (object.hasVehicle) {
                auto& v = object.vehicle; auto& c = v.config; auto& in = v.input;
                int awd=0,rwd=0,automatic=0,abs=0,traction=0,enabled=0,player=0;
                if (!(input >> c.mass >> c.wheelbase >> c.trackWidth >> c.wheelRadius
                    >> c.suspensionRestLength >> c.suspensionTravel >> c.springRate
                    >> c.compressionDamping >> c.reboundDamping >> c.steeringLockDegrees
                    >> c.tireGrip >> c.engineIdleRpm >> c.engineRedlineRpm >> c.finalDrive
                    >> c.drivetrainEfficiency >> c.brakeTorque >> c.handbrakeTorque
                    >> awd >> rwd >> automatic >> abs >> traction >> in.throttle >> in.brake
                    >> in.steering >> in.handbrake >> enabled >> player) ||
                    awd<0 || awd>1 || rwd<0 || rwd>1 || automatic<0 || automatic>1 ||
                    abs<0 || abs>1 || traction<0 || traction>1 || enabled<0 || enabled>1 ||
                    player<0 || player>1 || !std::isfinite(c.mass) || !std::isfinite(c.wheelbase) ||
                    !std::isfinite(c.trackWidth) || !std::isfinite(c.wheelRadius) ||
                    !std::isfinite(c.suspensionRestLength) || !std::isfinite(c.suspensionTravel) ||
                    !std::isfinite(c.springRate) || !std::isfinite(c.compressionDamping) ||
                    !std::isfinite(c.reboundDamping) || !std::isfinite(c.steeringLockDegrees) ||
                    !std::isfinite(c.tireGrip) || !std::isfinite(c.engineIdleRpm) ||
                    !std::isfinite(c.engineRedlineRpm) || !std::isfinite(c.finalDrive) ||
                    !std::isfinite(c.drivetrainEfficiency) || !std::isfinite(c.brakeTorque) ||
                    !std::isfinite(c.handbrakeTorque) || !std::isfinite(in.throttle) ||
                    !std::isfinite(in.brake) || !std::isfinite(in.steering) ||
                    !std::isfinite(in.handbrake) || c.mass<=0.0f || c.wheelRadius<=0.0f ||
                    c.wheelbase<=0.0f || c.trackWidth<=0.0f)
                    return fail(error, "Invalid vehicle component data");
                c.allWheelDrive=awd==1; c.rearWheelDrive=rwd==1; c.automaticTransmission=automatic==1;
                c.absEnabled=abs==1; c.tractionControlEnabled=traction==1;
                v.enabled=enabled==1; v.playerControlled=player==1;
                v.input.throttle=std::clamp(in.throttle,-1.0f,1.0f);
                v.input.brake=std::clamp(in.brake,0.0f,1.0f);
                v.input.steering=std::clamp(in.steering,-1.0f,1.0f);
                v.input.handbrake=std::clamp(in.handbrake,0.0f,1.0f);
            }
            if (!(input >> marker) || (marker != 0 && marker != 1)) return fail(error, "Invalid prop marker");
            object.hasProp = marker == 1;
            if (object.hasProp) {
                auto& p = object.prop; int gravity=0,interactive=0,isStatic=0;
                if (!(input >> p.colliderHalfExtents.x >> p.colliderHalfExtents.y >> p.colliderHalfExtents.z
                    >> p.mass >> p.friction >> p.restitution >> gravity >> interactive >> isStatic) ||
                    gravity<0 || gravity>1 || interactive<0 || interactive>1 || isStatic<0 || isStatic>1 ||
                    !finite(p.colliderHalfExtents) || !std::isfinite(p.mass) ||
                    !std::isfinite(p.friction) || !std::isfinite(p.restitution) ||
                    p.colliderHalfExtents.x<=0.0f || p.colliderHalfExtents.y<=0.0f ||
                    p.colliderHalfExtents.z<=0.0f || p.mass<0.0f || p.friction<0.0f ||
                    p.restitution<0.0f || p.restitution>1.0f)
                    return fail(error, "Invalid prop component data");
                p.useGravity=gravity==1; p.interactive=interactive==1; p.staticCollider=isStatic==1;
            }
        }
        parsed.push_back(std::move(object));
    }

    // Reject trailing non-whitespace data before mutating the destination scene.
    input >> std::ws;
    if (!input.eof()) return fail(error, "Unexpected trailing data in scene file");

    // Validate the complete parent graph first so malformed input cannot leave
    // the destination scene partially loaded.
    std::vector<unsigned char> visitState(parsed.size(), 0);
    const auto visit = [&](const auto& self, std::size_t index) -> bool {
        if (visitState[index] == 1) return false;
        if (visitState[index] == 2) return true;
        visitState[index] = 1;
        const std::int64_t parent = parsed[index].parentIndex;
        if (parent >= 0 && !self(self, static_cast<std::size_t>(parent))) return false;
        visitState[index] = 2;
        return true;
    };
    for (std::size_t i = 0; i < parsed.size(); ++i) {
        if (!visit(visit, i)) return fail(error, "Scene hierarchy contains a cycle");
    }

    scene.clear();
    std::vector<GameObject*> created;
    created.reserve(parsed.size());
    for (const SerializedObject& source : parsed) {
        GameObject& object = scene.createObject(source.name);
        object.transform().setPosition(source.position);
        object.transform().setRotation(source.rotation);
        object.transform().setScale(source.scale);
        if (source.hasScript)
            scene.registry().emplace<ScriptComponent>(object.entity(), source.script);
        if (source.hasAsset) scene.registry().emplace<AssetComponent>(object.entity(), source.asset);
        if (source.hasCharacter) scene.registry().emplace<CharacterControllerComponent>(object.entity(), source.character);
        if (source.hasVehicle) scene.registry().emplace<VehicleComponent>(object.entity(), source.vehicle);
        if (source.hasProp) scene.registry().emplace<PropComponent>(object.entity(), source.prop);
        created.push_back(&object);
    }

    for (std::size_t i = 0; i < parsed.size(); ++i) {
        const std::int64_t parent = parsed[i].parentIndex;
        if (parent >= 0 && !created[i]->setParent(created[static_cast<std::size_t>(parent)])) {
            scene.clear();
            return fail(error, "Scene hierarchy contains a cycle");
        }
    }

    scene.synchronizeEcs();
    if (error) error->clear();
    return true;
}

} // namespace meshy
