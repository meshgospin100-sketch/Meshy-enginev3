#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <typeindex>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Engine/ECS/Entity.h"

namespace meshy {

class IComponentPool {
public:
    virtual ~IComponentPool() = default;
    virtual void erase(std::uint32_t entityIndex) = 0;
    virtual bool contains(std::uint32_t entityIndex) const = 0;
};

template <typename T>
class ComponentPool final : public IComponentPool {
public:
    template <typename... Args>
    T& emplace(std::uint32_t entityIndex, Args&&... args) {
        auto result = values_.try_emplace(entityIndex, std::forward<Args>(args)...);
        if (!result.second) {
            throw std::logic_error("Entity already owns this component type");
        }
        return result.first->second;
    }

    T* get(std::uint32_t entityIndex) {
        const auto it = values_.find(entityIndex);
        return it == values_.end() ? nullptr : &it->second;
    }
    const T* get(std::uint32_t entityIndex) const {
        const auto it = values_.find(entityIndex);
        return it == values_.end() ? nullptr : &it->second;
    }
    void erase(std::uint32_t entityIndex) override { values_.erase(entityIndex); }
    bool contains(std::uint32_t entityIndex) const override {
        return values_.find(entityIndex) != values_.end();
    }
private:
    std::unordered_map<std::uint32_t, T> values_;
};

class Registry {
public:
    Entity create();
    bool destroy(Entity entity);
    bool valid(Entity entity) const;
    std::size_t entityCount() const { return aliveCount_; }
    void clear();

    template <typename T, typename... Args>
    T& emplace(Entity entity, Args&&... args) {
        requireValid(entity);
        return pool<T>().emplace(entity.index, std::forward<Args>(args)...);
    }

    template <typename T>
    T* tryGet(Entity entity) {
        if (!valid(entity)) return nullptr;
        auto* componentPool = findPool<T>();
        return componentPool ? componentPool->get(entity.index) : nullptr;
    }

    template <typename T>
    const T* tryGet(Entity entity) const {
        if (!valid(entity)) return nullptr;
        const auto* componentPool = findPool<T>();
        return componentPool ? componentPool->get(entity.index) : nullptr;
    }

    template <typename T>
    T& get(Entity entity) {
        T* value = tryGet<T>(entity);
        if (!value) throw std::out_of_range("Requested component does not exist");
        return *value;
    }

    template <typename T>
    const T& get(Entity entity) const {
        const T* value = tryGet<T>(entity);
        if (!value) throw std::out_of_range("Requested component does not exist");
        return *value;
    }

    template <typename T>
    bool has(Entity entity) const { return tryGet<T>(entity) != nullptr; }

    template <typename T>
    bool remove(Entity entity) {
        if (!valid(entity)) return false;
        auto* componentPool = findPool<T>();
        if (!componentPool || !componentPool->contains(entity.index)) return false;
        componentPool->erase(entity.index);
        return true;
    }

    template <typename... Components, typename Function>
    void each(Function&& function) {
        for (std::uint32_t index = 0; index < alive_.size(); ++index) {
            if (!alive_[index]) continue;
            Entity entity{index, generations_[index]};
            if ((has<Components>(entity) && ...)) {
                function(entity, get<Components>(entity)...);
            }
        }
    }

private:
    void requireValid(Entity entity) const {
        if (!valid(entity)) throw std::out_of_range("Entity handle is invalid or stale");
    }

    template <typename T>
    ComponentPool<T>& pool() {
        const std::type_index key(typeid(T));
        auto it = pools_.find(key);
        if (it == pools_.end()) {
            auto inserted = pools_.emplace(key, std::make_unique<ComponentPool<T>>());
            it = inserted.first;
        }
        return *static_cast<ComponentPool<T>*>(it->second.get());
    }

    template <typename T>
    ComponentPool<T>* findPool() {
        const auto it = pools_.find(std::type_index(typeid(T)));
        return it == pools_.end() ? nullptr : static_cast<ComponentPool<T>*>(it->second.get());
    }

    template <typename T>
    const ComponentPool<T>* findPool() const {
        const auto it = pools_.find(std::type_index(typeid(T)));
        return it == pools_.end() ? nullptr : static_cast<const ComponentPool<T>*>(it->second.get());
    }

    std::vector<bool> alive_;
    std::vector<std::uint32_t> generations_;
    std::vector<std::uint32_t> freeIndices_;
    std::unordered_map<std::type_index, std::unique_ptr<IComponentPool>> pools_;
    std::size_t aliveCount_ = 0;
};

} // namespace meshy
