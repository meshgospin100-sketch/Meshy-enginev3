#include "Engine/Scene/GameObject.h"
#include <utility>
namespace meshy {
GameObject::GameObject(std::string name) : name_(std::move(name)) {}
}
