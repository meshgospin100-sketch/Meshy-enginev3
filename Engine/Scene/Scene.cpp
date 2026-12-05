#include "Engine/Scene/Scene.h"

#include <algorithm>

#include "Engine/ECS/Component.h"

namespace meshy {

GameObject& Scene::createObject(const std::string& name) {
    auto object = std::make_unique<GameObject>(name);
    object->entity_ = registry_.create();
    registry_.emplace<NameComponent>(object->entity_, NameComponent{name});
    registry_.emplace<TransformComponent>(object->entity_);
    objects_.push_back(std::move(object));
    synchronizeEcs();
    return *objects_.back();
}

bool Scene::removeObject(const GameObject* object) {
    for (auto it = objects_.begin(); it != objects_.end(); ++it) {
        if (it->get() != object) continue;
        GameObject* removed = it->get();
        // Reparent children to the scene root before destroying the parent.
        for (GameObject* child : removed->children()) child->setParent(nullptr);
        removed->setParent(nullptr);
        registry_.destroy(removed->entity());
        objects_.erase(it);
        synchronizeEcs();
        return true;
    }
    return false;
}

GameObject* Scene::find(Entity entity) {
    if (!registry_.valid(entity)) return nullptr;
    for (const auto& object : objects_) {
        if (object->entity() == entity) return object.get();
    }
    return nullptr;
}

const GameObject* Scene::find(Entity entity) const {
    if (!registry_.valid(entity)) return nullptr;
    for (const auto& object : objects_) {
        if (object->entity() == entity) return object.get();
    }
    return nullptr;
}

void Scene::synchronizeEcs() {
    for (const auto& object : objects_) {
        const Entity entity = object->entity();
        if (NameComponent* name = registry_.tryGet<NameComponent>(entity)) {
            name->value = object->name();
        }
        if (TransformComponent* transform = registry_.tryGet<TransformComponent>(entity)) {
            transform->position = object->transform().position();
            transform->rotation = object->transform().rotation();
            transform->scale = object->transform().scale();
            const GameObject* parent = object->parent();
            transform->parent = parent ? parent->entity() : Entity{};
            transform->worldMatrix = object->transform().worldMatrix();
        }
    }
}

void Scene::clear() {
    objects_.clear();
    registry_.clear();
}

} // namespace meshy
