#include "Engine/ECS/Entity.h"
#include <cstdint>
#include <vector>
namespace meshy {
class RegistryStorage {
public:
    Entity create() {
        if (!free_.empty()) { auto i=free_.back(); free_.pop_back(); alive_[i]=true; return {i,generations_[i]}; }
        auto i=static_cast<std::uint32_t>(alive_.size()); alive_.push_back(true); generations_.push_back(0); return {i,0};
    }
    bool valid(Entity e) const { return e.index<alive_.size() && alive_[e.index] && generations_[e.index]==e.generation; }
    bool destroy(Entity e) { if (!valid(e)) return false; alive_[e.index]=false; ++generations_[e.index]; free_.push_back(e.index); return true; }
private:
    std::vector<bool> alive_; std::vector<std::uint32_t> generations_, free_;
};
}
