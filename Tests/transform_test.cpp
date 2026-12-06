#include "Editor/Editor.h"

#include <cassert>
#include <cmath>

int main() {
    meshy::Scene scene;
    meshy::Editor editor(scene);
    auto& parent = editor.createObject("Parent");
    auto& child = editor.createObject("Mover");

    assert(editor.select(&child));
    editor.translateSelected({1.0f, 2.0f, 3.0f});
    editor.rotateSelected({0.0f, 45.0f, 0.0f});
    editor.scaleSelected({2.0f, 1.0f, 1.0f});
    assert(child.transform().position().x == 1.0f);
    assert(child.transform().rotation().y == 45.0f);
    assert(child.transform().scale().x == 2.0f);

    parent.transform().setPosition({5.0f, 0.0f, 0.0f});
    assert(editor.parentSelectedTo(&parent));
    const meshy::Vec3 world = child.transform().worldPosition();
    assert(std::abs(world.x - 6.0f) < 0.001f);
    assert(std::abs(world.y - 2.0f) < 0.001f);

    assert(!editor.parentSelectedTo(&child));
    assert(editor.select(nullptr));
    return 0;
}
