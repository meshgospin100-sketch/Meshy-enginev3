# Meshy Engine V3

A native C++17, Android-first game-engine foundation by MESH.

## Current implementation

- C++17 engine lifecycle and logging
- Scene graph with hierarchical transforms
- Small generational entity/component registry
- Camera math and an OpenGL ES 2.0 Android renderer
- Basic AABB collision queries
- Android Java/JNI application host
- Editor scene-selection and transform operations
- Host-side scene and transform tests
- GitHub Actions Android debug-APK workflow

This is an initial working foundation, not a finished production engine. Advanced rendering, rigid-body simulation, GLB/glTF import, animation, production material/texture pipelines, asset serialization, and a complete visual editor are not implemented yet.

## Build

The Android project uses Gradle, Android SDK, NDK, CMake, JNI, and C++17. Pushes to `main` and pull requests run the Android build workflow. The workflow installs the Android toolchain and builds the debug APK.

## Layout

- `Engine/` — portable C++ engine systems.
- `Android/app/` — Android app, JNI bridge, and native renderer entry point.
- `Editor/` — editor-facing scene operations.
- `Assets/` — models, textures, materials, scenes, and shaders.
- `Tests/` — host-side C++ tests.

## Creator

Created for the Meshy Engine project by **MESH**.
