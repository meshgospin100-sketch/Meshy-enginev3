#include "Engine/Scene/Scene.h"
namespace meshy {
GameObject& Scene::createObject(const std::string& name) {
 objects_.push_back(std::make_unique<GameObject>(name));
 return *objects_.back();
}
bool Scene::removeObject(const GameObject* object) {
 for(auto it=objects_.begin();it!=objects_.end();++it) if(it->get()==object){objects_.erase(it);return true;}
 return false;
}
void Scene::clear(){objects_.clear();}
}
