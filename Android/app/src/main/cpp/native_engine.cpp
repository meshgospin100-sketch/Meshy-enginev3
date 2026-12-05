#include <jni.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <memory>
#include <string>

#include "Engine/Core/Engine.h"
#include "Editor/Editor.h"
#include "Engine/Runtime/RuntimeSystems.h"
#include "Engine/Platform/Android/AndroidAudioOutput.h"
#include "Engine/Renderer/Camera.h"
#include "Engine/Renderer/Mesh.h"
#include "Engine/Renderer/Renderer.h"
#include "Engine/Scene/GameObject.h"

namespace {
meshy::Engine engine;
meshy::AudioEngine audioEngine;
meshy::AndroidAudioOutput audioOutput(audioEngine);
meshy::Renderer renderer;
std::unique_ptr<meshy::Editor> editor;
std::unique_ptr<meshy::EditorHistory> editorHistory;
meshy::Camera camera;
meshy::MeshHandle cubeMesh{};
meshy::GameObject* cubeObject = nullptr;
float elapsedSeconds = 0.0f;
float nextObjectOffset = 2.0f;
std::chrono::steady_clock::time_point previousFrame{};
bool ready = false;
bool playing = false;
}

extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeInit(JNIEnv*, jclass) {
    // GLSurfaceView may recreate its EGL context after a pause or surface loss.
    // Recreate GPU objects against the newly current context.
    if (renderer.isInitialized()) renderer.shutdown();
    cubeMesh = {};
    ready = false;

    if (!engine.initialize() || !renderer.initialize()) return;
    // The mixer is silent until gameplay queues a PCM clip.
    audioOutput.initialize();

    cubeMesh = renderer.createMesh(meshy::makeCubeMesh(1.5f));
    if (!cubeMesh) {
        renderer.shutdown();
        return;
    }

    camera.setPosition({3.0f, 2.2f, 4.0f});
    camera.lookAt({0.0f, 0.0f, 0.0f});
    camera.setPerspective(55.0f, 1.0f, 0.1f, 100.0f);

    if (!cubeObject) {
        cubeObject = &engine.application().scene().createObject("Meshy Preview Cube");
    }
    cubeObject->transform().setPosition({0.0f, 0.0f, 0.0f});
    cubeObject->transform().setScale({1.0f, 1.0f, 1.0f});
    if (!editor) editor = std::make_unique<meshy::Editor>(engine.application().scene());
    if (!editorHistory) editorHistory = std::make_unique<meshy::EditorHistory>(engine.application().scene());
    if (!editor->selected()) editor->select(cubeObject);
    elapsedSeconds = 0.0f;
    previousFrame = std::chrono::steady_clock::now();
    ready = true;
}

extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeResize(JNIEnv*, jclass, jint width, jint height) {
    renderer.resize(width, height);
    const float aspect = static_cast<float>(width > 0 ? width : 1) /
                         static_cast<float>(height > 0 ? height : 1);
    camera.setPerspective(55.0f, aspect, 0.1f, 100.0f);
}

extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeRender(JNIEnv*, jclass) {
    if (!ready) return;

    const auto now = std::chrono::steady_clock::now();
    float frameDelta = std::chrono::duration<float>(now - previousFrame).count();
    previousFrame = now;
    if (frameDelta <= 0.0f || frameDelta > 0.25f) frameDelta = 1.0f / 60.0f;
    if (playing) {
        engine.update(frameDelta);
        elapsedSeconds += frameDelta;
        cubeObject->transform().setRotation({
            18.0f, elapsedSeconds * 32.0f, elapsedSeconds * 11.0f
        });
    }

    renderer.beginFrame(0.055f, 0.075f, 0.105f, 1.0f);
    for (const auto& object : engine.application().scene().objects()) {
        if (!object) continue;
        const bool selected = editor && editor->selected() == object.get();
        const meshy::Color tint = selected
            ? meshy::Color{1.0f, 0.72f, 0.22f, 1.0f}
            : meshy::Color{0.62f, 0.70f, 0.82f, 1.0f};
        renderer.drawMeshPbr(cubeMesh, camera.viewProjection(),
                             object->transform().worldMatrix(), camera.position(),
                             tint, 0.12f, 0.48f);
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeShutdown(JNIEnv*, jclass) {
    ready = false;
    audioOutput.shutdown();
    editorHistory.reset();
    editor.reset();
    playing = false;
    cubeObject = nullptr;
    if (cubeMesh) renderer.destroyMesh(cubeMesh);
    cubeMesh = {};
    renderer.shutdown();
    engine.shutdown();
}


extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeAddCube(JNIEnv*, jclass) {
    if (!ready || !editor) return;
    meshy::GameObject& object = editor->createObject(
        "Cube " + std::to_string(engine.application().scene().objects().size()));
    object.transform().setPosition({nextObjectOffset, 0.0f, 0.0f});
    nextObjectOffset += 1.8f;
    editor->select(&object);
    engine.application().scene().synchronizeEcs();
}

extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeSelectNext(JNIEnv*, jclass) {
    if (!ready || !editor) return;
    const auto& objects = engine.application().scene().objects();
    if (objects.empty()) { editor->select(nullptr); return; }
    meshy::GameObject* current = editor->selected();
    std::size_t index = 0;
    for (std::size_t i = 0; i < objects.size(); ++i) {
        if (objects[i].get() == current) { index = (i + 1) % objects.size(); break; }
    }
    editor->select(objects[index].get());
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_meshy_engine_NativeBridge_nativeSelectedName(JNIEnv* env, jclass) {
    if (!editor || !editor->selected()) return env->NewStringUTF("No object selected");
    return env->NewStringUTF(editor->selected()->name().c_str());
}

extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeMoveSelected(
    JNIEnv*, jclass, jfloat x, jfloat y, jfloat z) {
    if (!ready || !editor || !editorHistory || !editor->selected()) return;
    meshy::GameObject* object = editor->selected();
    const meshy::Transform& t = object->transform();
    editorHistory->setTransform(object->entity(), {
        t.position() + meshy::Vec3{x, y, z}, t.rotation(), t.scale()
    });
}

extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeRotateSelected(
    JNIEnv*, jclass, jfloat x, jfloat y, jfloat z) {
    if (!ready || !editor || !editorHistory || !editor->selected()) return;
    meshy::GameObject* object = editor->selected();
    const meshy::Transform& t = object->transform();
    editorHistory->setTransform(object->entity(), {
        t.position(), t.rotation() + meshy::Vec3{x, y, z}, t.scale()
    });
}

extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeScaleSelected(
    JNIEnv*, jclass, jfloat x, jfloat y, jfloat z) {
    if (!ready || !editor || !editorHistory || !editor->selected()) return;
    meshy::GameObject* object = editor->selected();
    const meshy::Transform& t = object->transform();
    editorHistory->setTransform(object->entity(), {
        t.position(), t.rotation(),
        {t.scale().x * x, t.scale().y * y, t.scale().z * z}
    });
}

extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeUndo(JNIEnv*, jclass) {
    if (editorHistory) editorHistory->undo();
}

extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeRedo(JNIEnv*, jclass) {
    if (editorHistory) editorHistory->redo();
}

extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeSetPlaying(JNIEnv*, jclass, jboolean value) {
    playing = value == JNI_TRUE;
}


extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeTouch(
    JNIEnv*, jclass, jfloat screenX, jfloat screenY, jint viewportWidth, jint viewportHeight) {
    if (!ready || !editor || viewportWidth <= 0 || viewportHeight <= 0) return;

    const float width = static_cast<float>(viewportWidth);
    const float height = static_cast<float>(viewportHeight);
    const float ndcX = (screenX / width) * 2.0f - 1.0f;
    const float ndcY = 1.0f - (screenY / height) * 2.0f;
    const float aspect = width / height;
    constexpr float pi = 3.14159265358979323846f;
    const float tangent = std::tan(55.0f * pi / 360.0f);

    const meshy::Vec3 forward = camera.forward();
    const meshy::Vec3 right = meshy::normalized(
        meshy::cross(forward, meshy::Vec3{0.0f, 1.0f, 0.0f}));
    const meshy::Vec3 up = meshy::normalized(meshy::cross(right, forward));
    const meshy::Vec3 direction = meshy::normalized(meshy::Vec3{
        forward.x + right.x * ndcX * tangent * aspect + up.x * ndcY * tangent,
        forward.y + right.y * ndcX * tangent * aspect + up.y * ndcY * tangent,
        forward.z + right.z * ndcX * tangent * aspect + up.z * ndcY * tangent
    });
    const meshy::Vec3 origin = camera.position();

    float closest = std::numeric_limits<float>::max();
    meshy::GameObject* picked = nullptr;
    for (const auto& object : engine.application().scene().objects()) {
        if (!object) continue;
        const meshy::Vec3 center = object->transform().position();
        const meshy::Vec3 scale = object->transform().scale();
        const float half[3] = {
            0.75f * std::abs(scale.x),
            0.75f * std::abs(scale.y),
            0.75f * std::abs(scale.z)
        };
        const float o[3] = {origin.x, origin.y, origin.z};
        const float d[3] = {direction.x, direction.y, direction.z};
        const float c0[3] = {center.x, center.y, center.z};
        float entry = 0.0f;
        float exit = std::numeric_limits<float>::max();
        bool hit = true;
        for (int axis = 0; axis < 3; ++axis) {
            const float minimum = c0[axis] - half[axis];
            const float maximum = c0[axis] + half[axis];
            if (std::abs(d[axis]) < 1.0e-7f) {
                if (o[axis] < minimum || o[axis] > maximum) { hit = false; break; }
                continue;
            }
            float a = (minimum - o[axis]) / d[axis];
            float b = (maximum - o[axis]) / d[axis];
            if (a > b) std::swap(a, b);
            entry = std::max(entry, a);
            exit = std::min(exit, b);
            if (entry > exit) { hit = false; break; }
        }
        if (hit && exit >= 0.0f && entry < closest) {
            closest = entry;
            picked = object.get();
        }
    }
    editor->select(picked);
}
