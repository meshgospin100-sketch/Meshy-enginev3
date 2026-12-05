#pragma once
#include <cstdint>
namespace meshy {
struct Entity {
    std::uint32_t index=0, generation=0;
    friend bool operator==(Entity a, Entity b) { return a.index==b.index && a.generation==b.generation; }
};
}
