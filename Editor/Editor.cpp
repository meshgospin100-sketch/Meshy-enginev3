#include "Editor/Editor.h"

namespace meshy {

GameObject& Editor::createObject(const std::string& name) {
    return scene_.createObject(name);
}

bool Editor::select(GameObject* object) {
    if (!object) {
        selectedEntity_ = {};
        return true;
    }
    if (scene_.find(object->entity()) != object) return false;
    selectedEntity_ = object->entity();
    return true;
}

void Editor::translateSelected(Vec3 delta) {
    if (GameObject* object = selected()) {
        object->transform().setPosition(object->transform().position() + delta);
        scene_.synchronizeEcs();
    }
}

void Editor::rotateSelected(Vec3 deltaDegrees) {
    if (GameObject* object = selected()) {
        object->transform().setRotation(object->transform().rotation() + deltaDegrees);
        scene_.synchronizeEcs();
    }
}

void Editor::scaleSelected(Vec3 multiplier) {
    if (GameObject* object = selected()) {
        const Vec3 current = object->transform().scale();
        object->transform().setScale({
            current.x * multiplier.x, current.y * multiplier.y, current.z * multiplier.z
        });
        scene_.synchronizeEcs();
    }
}

bool Editor::parentSelectedTo(GameObject* parent) {
    GameObject* object = selected();
    if (!object) return false;
    if (parent && scene_.find(parent->entity()) != parent) return false;
    const bool changed = object->setParent(parent);
    if (changed) scene_.synchronizeEcs();
    return changed;
}

Mat4 Editor::selectedWorldMatrix() const {
    const GameObject* object = selected();
    return object ? object->transform().worldMatrix() : Mat4::identity();
}

} // namespace meshy
