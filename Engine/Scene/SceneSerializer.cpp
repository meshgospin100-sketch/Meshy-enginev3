#include "Engine/Scene/SceneSerializer.h"

#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>
#include <vector>
#include <utility>

#include "Engine/Scene/Scene.h"

namespace meshy {
namespace {

struct SerializedObject {
    std::string name;
    Vec3 position;
    Vec3 rotation;
    Vec3 scale;
    std::int64_t parentIndex = -1;
};

bool fail(std::string* error, const std::string& message) {
    if (error) *error = message;
    return false;
}

bool finite(Vec3 value) {
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

} // namespace

bool SceneSerializer::save(const Scene& scene, const std::string& filePath,
                           std::string* error) {
    std::ofstream output(filePath, std::ios::out | std::ios::trunc);
    if (!output) return fail(error, "Could not open scene file for writing");

    const auto& objects = scene.objects();
    output << "MESHY_SCENE 1\n";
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
    if (!(input >> magic >> version) || magic != "MESHY_SCENE" || version != 1) {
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
