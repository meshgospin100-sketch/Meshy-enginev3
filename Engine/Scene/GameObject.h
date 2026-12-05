#pragma once
#include <string>
#include "Engine/Renderer/Camera.h"
namespace meshy {
struct Transform {
    Vec3 position{};
    Vec3 rotation{};
    Vec3 scale{1,1,1};
};
class GameObject {
public:
    explicit GameObject(std::string name="GameObject");
    const std::string& name() const { return name_; }
    void setName(std::string name) { name_ = std::move(name); }
    Transform& transform() { return transform_; }
    const Transform& transform() const { return transform_; }
private:
    std::string name_;
    Transform transform_{};
};
}
