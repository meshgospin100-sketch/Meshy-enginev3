#pragma once

#include <cstdint>
#include <functional>
#include <limits>

namespace meshy {

struct Entity {
    static constexpr std::uint32_t InvalidIndex = std::numeric_limits<std::uint32_t>::max();
    std::uint32_t index = InvalidIndex;
    std::uint32_t generation = 0;

    explicit operator bool() const { return index != InvalidIndex; }
    friend bool operator==(Entity a, Entity b) {
        return a.index == b.index && a.generation == b.generation;
    }
    friend bool operator!=(Entity a, Entity b) { return !(a == b); }
};

struct EntityHash {
    std::size_t operator()(Entity entity) const noexcept {
        const std::uint64_t packed =
            (static_cast<std::uint64_t>(entity.generation) << 32U) |
            static_cast<std::uint64_t>(entity.index);
        return std::hash<std::uint64_t>{}(packed);
    }
};

} // namespace meshy
