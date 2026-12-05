#pragma once

#include "Engine/Scene/Scene.h"

namespace meshy {

class Editor {
public:
    explicit Editor(Scene& scene) : scene_(scene) {}

    GameObject& createObject(const std::string& name);
    bool select(GameObject* object);
    GameObject* selected() const { return scene_.find(selectedEntity_); }
    void translateSelected(Vec3 delta);
    void rotateSelected(Vec3 deltaDegrees);
    void scaleSelected(Vec3 multiplier);
    bool parentSelectedTo(GameObject* parent);
    Mat4 selectedWorldMatrix() const;

private:
    Scene& scene_;
    Entity selectedEntity_{};
};

} // namespace meshy
