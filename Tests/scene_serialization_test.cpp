#include "Engine/Scene/Scene.h"
#include "Engine/Scene/SceneSerializer.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <string>

int main() {
    const std::string path = "meshy_scene_roundtrip_test.mshy";
    meshy::Scene source;
    auto& parent = source.createObject("Parent with spaces");
    auto& child = source.createObject("Child");
    parent.transform().setPosition({3.25f, 1.0f, -2.0f});
    child.transform().setPosition({0.0f, 4.0f, 1.0f});
    child.transform().setScale({2.0f, 0.5f, 1.0f});
    assert(child.setParent(&parent));

    std::string error;
    assert(meshy::SceneSerializer::save(source, path, &error));
    meshy::Scene loaded;
    assert(meshy::SceneSerializer::load(loaded, path, &error));
    assert(loaded.objects().size() == 2);
    assert(loaded.objects()[0]->name() == "Parent with spaces");
    assert(loaded.objects()[1]->parent() == loaded.objects()[0].get());
    const meshy::Vec3 world = loaded.objects()[1]->transform().worldPosition();
    assert(std::abs(world.x - 3.25f) < 0.001f);
    assert(std::abs(world.y - 5.0f) < 0.001f);

    // Invalid/cyclic input must not replace the already loaded scene.
    {
        FILE* file = std::fopen(path.c_str(), "wb");
        assert(file);
        const char* invalid =
            "MESHY_SCENE 1\n2\n"
            "\"A\" 0 0 0 0 0 0 1 1 1 1\n"
            "\"B\" 0 0 0 0 0 0 1 1 1 0\n";
        std::fputs(invalid, file);
        std::fclose(file);
    }
    assert(!meshy::SceneSerializer::load(loaded, path, &error));
    assert(loaded.objects().size() == 2);
    std::remove(path.c_str());
}
