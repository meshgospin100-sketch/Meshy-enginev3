#include "Engine/Scene/Scene.h"
#include "Engine/Scene/SceneSerializer.h"
#include "Engine/Runtime/RuntimeSystems.h"
#include "Engine/ECS/Component.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <fstream>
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

    // Attach real compiled gameplay source and an event handler to the child.
    meshy::ScriptProgram updateProgram;
    std::string error;
    assert(meshy::ScriptCompiler::compile("translate 1 0 0\nhalt\n", updateProgram, &error));
    meshy::ScriptProgram interactProgram;
    assert(meshy::ScriptCompiler::compile("translate 0 2 0\nhalt\n", interactProgram, &error));
    meshy::GameplayScriptSystem sourceRuntime;
    assert(sourceRuntime.attach(source, child.entity(), updateProgram, &error));
    assert(sourceRuntime.bindEvent(source, child.entity(), "interact", interactProgram, &error));

    assert(meshy::SceneSerializer::save(source, path, &error));
    meshy::Scene loaded;
    assert(meshy::SceneSerializer::load(loaded, path, &error));
    assert(loaded.objects().size() == 2);
    assert(loaded.objects()[0]->name() == "Parent with spaces");
    assert(loaded.objects()[1]->parent() == loaded.objects()[0].get());
    const meshy::Vec3 world = loaded.objects()[1]->transform().worldPosition();
    assert(std::abs(world.x - 3.25f) < 0.001f);
    assert(std::abs(world.y - 5.0f) < 0.001f);

    const meshy::ScriptComponent* savedScript =
        loaded.registry().tryGet<meshy::ScriptComponent>(loaded.objects()[1]->entity());
    assert(savedScript);
    assert(savedScript->updateSource == "translate 1 0 0\nhalt\n");
    assert(savedScript->eventSources.size() == 1);
    assert(savedScript->eventSources.at("interact") == "translate 0 2 0\nhalt\n");

    // Rebuild executable bytecode from the serialized source and exercise it.
    meshy::GameplayScriptSystem restoredRuntime;
    assert(restoredRuntime.restoreFromScene(loaded, &error));
    restoredRuntime.update(loaded, 1.0f / 60.0f);
    assert(std::abs(loaded.objects()[1]->transform().position().x - 1.0f) < 0.001f);
    assert(restoredRuntime.dispatchEventForEntity(
        loaded, loaded.objects()[1]->entity(), "interact", 0.0f, &error));
    assert(std::abs(loaded.objects()[1]->transform().position().y - 6.0f) < 0.001f);

    // Version 1 scenes remain loadable without script data.
    {
        std::ofstream legacy(path, std::ios::out | std::ios::trunc);
        legacy << "MESHY_SCENE 1\n1\n\"Legacy object\" 0 0 0 0 0 0 1 1 1 -1\n";
    }
    assert(meshy::SceneSerializer::load(loaded, path, &error));
    assert(loaded.objects().size() == 1);
    assert(loaded.objects()[0]->name() == "Legacy object");
    assert(!loaded.registry().has<meshy::ScriptComponent>(loaded.objects()[0]->entity()));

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
    assert(loaded.objects().size() == 1);
    std::remove(path.c_str());
}
