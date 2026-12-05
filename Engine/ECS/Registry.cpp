#include "Engine/ECS/Registry.h"

namespace meshy {

Entity Registry::create() {
    std::uint32_t index = 0;
    if (!freeIndices_.empty()) {
        index = freeIndices_.back();
        freeIndices_.pop_back();
        alive_[index] = true;
    } else {
        index = static_cast<std::uint32_t>(alive_.size());
        alive_.push_back(true);
        generations_.push_back(0);
    }
    ++aliveCount_;
    return {index, generations_[index]};
}

bool Registry::valid(Entity entity) const {
    return entity.index < alive_.size() &&
           alive_[entity.index] &&
           generations_[entity.index] == entity.generation;
}

bool Registry::destroy(Entity entity) {
    if (!valid(entity)) return false;
    for (auto& entry : pools_) entry.second->erase(entity.index);
    alive_[entity.index] = false;
    ++generations_[entity.index];
    freeIndices_.push_back(entity.index);
    --aliveCount_;
    return true;
}

void Registry::clear() {
    for (std::uint32_t index = 0; index < alive_.size(); ++index) {
        if (alive_[index]) {
            alive_[index] = false;
            ++generations_[index];
        }
    }
    for (auto& entry : pools_) {
        for (std::uint32_t index = 0; index < alive_.size(); ++index) {
            entry.second->erase(index);
        }
    }
    freeIndices_.clear();
    for (std::uint32_t index = 0; index < alive_.size(); ++index) freeIndices_.push_back(index);
    aliveCount_ = 0;
}

} // namespace meshy
