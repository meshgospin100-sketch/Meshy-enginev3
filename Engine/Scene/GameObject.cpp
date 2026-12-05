#include "Engine/Scene/GameObject.h"

#include <algorithm>

namespace meshy {

Transform::~Transform() {
    detachChildren();
    if (parent_) {
        auto& siblings = parent_->children_;
        siblings.erase(std::remove(siblings.begin(), siblings.end(), this), siblings.end());
        parent_ = nullptr;
    }
}

bool Transform::isDescendantOf(const Transform* candidate) const {
    for (const Transform* node = parent_; node; node = node->parent_) {
        if (node == candidate) return true;
    }
    return false;
}

bool Transform::setParent(Transform* parent) {
    if (parent == this || (parent && parent->isDescendantOf(this))) return false;
    if (parent_ == parent) return true;
    if (parent_) {
        auto& oldChildren = parent_->children_;
        oldChildren.erase(std::remove(oldChildren.begin(), oldChildren.end(), this), oldChildren.end());
    }
    parent_ = parent;
    if (parent_) parent_->children_.push_back(this);
    return true;
}

void Transform::detachChildren() {
    for (Transform* child : children_) {
        if (child) child->parent_ = nullptr;
    }
    children_.clear();
}

Mat4 Transform::worldMatrix() const {
    return parent_ ? parent_->worldMatrix() * localMatrix() : localMatrix();
}

Vec3 Transform::worldPosition() const {
    return transformPoint(worldMatrix(), {});
}

GameObject::GameObject(std::string name) : name_(std::move(name)) {
    transform_.setOwner(this);
}

GameObject* GameObject::parent() const {
    Transform* p = transform_.parent();
    return p ? p->owner() : nullptr;
}

std::vector<GameObject*> GameObject::children() const {
    std::vector<GameObject*> result;
    result.reserve(transform_.children().size());
    for (Transform* child : transform_.children()) {
        if (child && child->owner()) result.push_back(child->owner());
    }
    return result;
}

} // namespace meshy
