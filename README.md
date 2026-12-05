# Meshy Engine V3

**Meshy Engine V3** is an Android-first native C++17 game-engine project by **MESH**. The Android shell is Java, but the engine systems and renderer are native C++ and OpenGL ES 2.0. It does not use a WebView.

## Implemented systems

- **Engine lifecycle:** explicit initialize, update, and shutdown flow.
- **Math:** vector operations, quaternions, column-major matrices, perspective projection, look-at view matrices, and TRS composition.
- **Scene graph:** named game objects, parent/child hierarchy, cycle rejection, local transforms, and recursively evaluated world transforms.
- **ECS:** generational entity handles, typed component pools, component add/get/remove, multi-component iteration, and stale-handle rejection.
- **Scene/ECS connection:** scene objects own ECS entities; name, local transform, parent handle, and evaluated world matrix are synchronized into components.
- **Editor operations:** selection by entity handle, translation, rotation, scaling, reparenting, and world-matrix access.
- **Physics:** fixed-step simulation, gravity, force accumulation, impulses, sweep-and-prune broad phase, AABB contacts, restitution, friction, and positional correction. Rigid bodies can drive scene-object transforms through an ECS component.
- **Rendering:** OpenGL ES 2.0 shader compilation, GPU vertex/index buffers, indexed triangle drawing, depth testing, back-face culling, per-object color, and a directional diffuse-light shader.
- **Meshes:** indexed cube generation and file-backed Wavefront OBJ import with polygon triangulation, normal/UV loading, negative indices, validation, and explicit 16-bit submesh limits.
- **Scene files:** versioned `.mshy` scene serialization with quoted names, transforms, hierarchy, parse validation, and cycle checks before replacing a loaded scene.
- **Android host:** landscape `GLSurfaceView`, JNI bridge, native C++ engine startup, surface resize handling, and a rendered 3D preview cube.
- **Automated tests:** scene hierarchy, editor transforms, ECS lifecycle, physics collisions, renderer/mesh data, scene serialization, application-to-physics integration, and OBJ import.

## Build on a computer or CI

Requirements:
- JDK 17
- Gradle 8.9
- Android SDK platform 35 and build tools 35.0.0
- Android NDK 27.2.12479018
- CMake 3.22.1

Build the native host tests:

```sh
cmake -S . -B build/host -DCMAKE_BUILD_TYPE=Release
cmake --build build/host --parallel
ctest --test-dir build/host --output-on-failure
```

Build the Android debug APK:

```sh
gradle --no-daemon :app:assembleDebug
```

The APK is written to `Android/app/build/outputs/apk/debug/`. GitHub Actions runs the host tests and Android build on pushes to `main`, pull requests, and manual workflow dispatches.

## Current format and system boundaries

- **Model import:** static OBJ meshes are supported. GLB/glTF import, skeletal meshes, skinning, morph targets, and animation clips are not implemented yet.
- **Physics:** rigid bodies currently use axis-aligned box colliders. Rotated/convex collision shapes, joints, continuous collision detection, and a production broad-phase tree are not implemented yet.
- **Rendering:** the current renderer is a functional GLES2 indexed-mesh renderer. PBR, shadow maps, clustered lighting, material texture sampling, post-processing, and editor gizmos are future systems.
- **Editor:** the C++ editor operations exist, but a complete on-device visual editor and input/action system are not implemented yet.
- **Persistence:** `.mshy` saves object names, local transforms, and parent relationships. Asset references, material assignments, and physics settings are not part of version 1.

These boundaries are documented deliberately: the implemented systems are real and testable, but this repository is not being described as a finished production engine.

## Repository layout

- `Engine/Core/` — engine and application lifecycle.
- `Engine/Math/` — shared math primitives.
- `Engine/Renderer/` — camera, mesh data, and GLES2 renderer.
- `Engine/Scene/` — object hierarchy and scene serialization.
- `Engine/ECS/` — entities, components, and registry.
- `Engine/Physics/` — AABB rigid-body simulation.
- `Engine/Assets/` — OBJ importer.
- `Engine/Platform/Android/` — Android logging/platform utilities.
- `Android/app/` — Java activity, JNI bridge, and Android CMake target.
- `Editor/` — scene selection and transform operations.
- `Assets/` — project asset directories.
- `Tests/` — host-side C++ tests.

## Creator

Created for the Meshy Engine project by **MESH**.
