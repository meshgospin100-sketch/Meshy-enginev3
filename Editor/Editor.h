#pragma once
#include "Engine/Scene/Scene.h"
namespace meshy {
class Editor {
public:
 explicit Editor(Scene& scene) : scene_(scene) {}
 GameObject& createObject(const std::string& name);
 bool select(GameObject* object);
 GameObject* selected() const { return selected_; }
 void translateSelected(Vec3 delta);
private: Scene& scene_; GameObject* selected_=nullptr;
};
}
