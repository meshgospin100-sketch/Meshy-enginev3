#pragma once

#include <memory>
#include <string>
#include <vector>

#include "Engine/ECS/Registry.h"
#include "Engine/Scene/GameObject.h"

namespace meshy {

class Scene {
public:
    GameObject& createObject(const std::string& name);
    bool removeObject(const GameObject* object);
    GameObject* find(Entity entity);
    const GameObject* find(Entity entity) const;
    const std::vector<std::unique_ptr<GameObject>>& objects() const { return objects_; }

    Registry& registry() { return registry_; }
    const Registry& registry() const { return registry_; }
    void synchronizeEcs();
    void clear();

private:
    std::vector<std::unique_ptr<GameObject>> objects_;
    Registry registry_;
};

} // namespace meshy
