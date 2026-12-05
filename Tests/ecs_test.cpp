#include "Engine/ECS/Registry.h"
#include "Engine/ECS/Component.h"

#include <cassert>

int main() {
    meshy::Registry registry;
    const meshy::Entity first = registry.create();
    registry.emplace<meshy::NameComponent>(first, meshy::NameComponent{"First"});
    registry.emplace<meshy::TransformComponent>(first);
    assert(registry.valid(first));
    assert(registry.has<meshy::NameComponent>(first));

    std::size_t visited = 0;
    registry.each<meshy::NameComponent, meshy::TransformComponent>(
        [&visited](meshy::Entity, meshy::NameComponent& name, meshy::TransformComponent&) {
            assert(name.value == "First");
            ++visited;
        });
    assert(visited == 1);

    assert(registry.destroy(first));
    assert(!registry.valid(first));
    assert(registry.tryGet<meshy::NameComponent>(first) == nullptr);

    const meshy::Entity reused = registry.create();
    assert(reused.index == first.index);
    assert(reused.generation != first.generation);
    assert(registry.tryGet<meshy::NameComponent>(reused) == nullptr);
    assert(!registry.destroy(first));
    registry.clear();
    assert(registry.entityCount() == 0);
}
