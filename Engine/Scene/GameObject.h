#pragma once

#include <string>
#include <utility>
#include <vector>
#include "Engine/Math/Math.h"
#include "Engine/ECS/Entity.h"

namespace meshy {

class GameObject;

class Transform {
public:
    Transform() = default;
    Transform(const Transform&) = delete;
    Transform& operator=(const Transform&) = delete;
    ~Transform();

    bool setParent(Transform* parent);
    Transform* parent() const { return parent_; }
    const std::vector<Transform*>& children() const { return children_; }
    GameObject* owner() const { return owner_; }

    Vec3 position() const { return position_; }
    Vec3 rotation() const { return rotation_; }
    Vec3 scale() const { return scale_; }
    void setPosition(Vec3 value) { position_ = value; }
    void setRotation(Vec3 value) { rotation_ = value; }
    void setScale(Vec3 value) { scale_ = value; }

    Mat4 localMatrix() const { return compose(position_, rotation_, scale_); }
    Mat4 worldMatrix() const;
    Vec3 worldPosition() const;

private:
    friend class GameObject;
    void setOwner(GameObject* owner) { owner_ = owner; }
    bool isDescendantOf(const Transform* candidate) const;
    void detachChildren();

    Vec3 position_{};
    Vec3 rotation_{};
    Vec3 scale_{1.0f, 1.0f, 1.0f};
    Transform* parent_ = nullptr;
    std::vector<Transform*> children_;
    GameObject* owner_ = nullptr;
};

class GameObject {
public:
    explicit GameObject(std::string name = "GameObject");
    ~GameObject() = default;
    GameObject(const GameObject&) = delete;
    GameObject& operator=(const GameObject&) = delete;

    const std::string& name() const { return name_; }
    bool active() const { return active_; }
    void setActive(bool active) { active_ = active; }\n    bool active() const { return active_; }\n    void setActive(bool active) { active_ = active; }
    void setName(std::string name) { name_ = std::move(name); }

    Entity entity() const { return entity_; }
    Transform& transform() { return transform_; }
    const Transform& transform() const { return transform_; }
    bool setParent(GameObject* parent) {
        return transform_.setParent(parent ? &parent->transform_ : nullptr);
    }
    GameObject* parent() const;
    std::vector<GameObject*> children() const;

private:
    friend class Scene;
    Entity entity_{};
    std::string name_;
    Transform transform_;
    bool active_ = true;
};

} // namespace meshy
