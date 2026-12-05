#pragma once
#include <memory>
#include <vector>
#include "Engine/Scene/GameObject.h"
namespace meshy {
class Scene {
public:
    GameObject& createObject(const std::string& name);
    bool removeObject(const GameObject* object);
    const std::vector<std::unique_ptr<GameObject>>& objects() const { return objects_; }
    void clear();
private:
    std::vector<std::unique_ptr<GameObject>> objects_;
};
}
