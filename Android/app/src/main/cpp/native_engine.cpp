#include <jni.h>
#include <chrono>

#include "Engine/Core/Engine.h"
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
meshy::Camera camera;
meshy::MeshHandle cubeMesh{};
meshy::GameObject* cubeObject = nullptr;
float elapsedSeconds = 0.0f;
std::chrono::steady_clock::time_point previousFrame{};
bool ready = false;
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
    engine.update(frameDelta);
    elapsedSeconds += frameDelta;

    cubeObject->transform().setRotation({
        18.0f,
        elapsedSeconds * 32.0f,
        elapsedSeconds * 11.0f
    });

    renderer.beginFrame(0.055f, 0.075f, 0.105f, 1.0f);
    renderer.drawMeshPbr(cubeMesh, camera.viewProjection(),
                         cubeObject->transform().worldMatrix(),
                         camera.position(),
                         {0.95f, 0.56f, 0.16f, 1.0f},
                         0.18f, 0.34f);
}

extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeShutdown(JNIEnv*, jclass) {
    ready = false;
    audioOutput.shutdown();
    cubeObject = nullptr;
    if (cubeMesh) renderer.destroyMesh(cubeMesh);
    cubeMesh = {};
    renderer.shutdown();
    engine.shutdown();
}
