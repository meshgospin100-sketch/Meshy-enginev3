# Meshy Engine V3

Meshy Engine V3 is an Android-first native C++17 game-engine project by MESH. The Android shell is Java; engine systems and rendering are native C++ and OpenGL ES 2.0. It does not use a WebView.

## Implemented systems

- Explicit engine and application lifecycle.
- Vector, quaternion, matrix, camera projection, view, and TRS math.
- Parent/child scene hierarchy, cycle rejection, and recursively evaluated world transforms.
- Generational ECS entities, typed component pools, component lifecycle, multi-component iteration, and stale-handle rejection.
- Scene/ECS synchronization for names, local transforms, parent handles, and world matrices.
- Editor selection by entity handle, translation, rotation, scaling, reparenting, and world-matrix access.
- Fixed-step rigid-body simulation with gravity, forces, impulses, sweep-and-prune broad phase, AABB contacts, restitution, friction, and positional correction.
- OpenGL ES 2.0 shader compilation, GPU vertex/index buffers, indexed triangle drawing, depth testing, back-face culling, per-object color, and diffuse lighting.
- Indexed cube generation and file-backed Wavefront OBJ import with polygon triangulation, normal/UV loading, negative indices, and validation.
- Versioned scene serialization with names, transforms, hierarchy, validation, and cycle checks.
- Android landscape GLSurfaceView, JNI host, native engine startup, viewport resize, and a rendered 3D preview cube.
- Eight host-side C++ tests covering hierarchy, editor transforms, ECS lifecycle, physics, rendering data, scene serialization, scene/physics integration, and OBJ import.

## Build requirements

JDK 17, Gradle 8.9, Android SDK platform 35, build tools 35.0.0, Android NDK 27.2.12479018, and CMake 3.22.1.

Host tests: run cmake -S . -B build/host -DCMAKE_BUILD_TYPE=Release, then cmake --build build/host --parallel, then ctest --test-dir build/host --output-on-failure.

Android APK: run gradle --no-daemon :app:assembleDebug. The APK output directory is Android/app/build/outputs/apk/debug/.

GitHub Actions runs host tests and an Android debug build on pushes to main, pull requests, and manual workflow dispatches.

## Current system boundaries

- Static OBJ meshes are supported. GLB/glTF, skeletal meshes, skinning, morph targets, and animation clips are not implemented yet.
- Physics currently uses axis-aligned box colliders. Convex/rotated collision shapes, joints, continuous collision detection, and a production broad-phase tree are not implemented yet.
- The GLES2 renderer is a working indexed-mesh renderer. PBR, shadow maps, clustered lighting, texture sampling, post-processing, and editor gizmos remain future systems.
- C++ editor operations exist, but a complete on-device visual editor and input/action system are not implemented yet.
- Version 1 scene files store names, local transforms, and hierarchy; asset references, materials, and physics settings are not serialized yet.

The implemented systems are real and testable, but this repository is not described as a finished production engine.

## Repository layout

Engine/Core contains lifecycle code; Engine/Math contains math primitives; Engine/Renderer contains camera, mesh data, and GLES2 renderer; Engine/Scene contains hierarchy and serialization; Engine/ECS contains entities and components; Engine/Physics contains AABB simulation; Engine/Assets contains the OBJ importer; Android/app contains the Java, JNI, and CMake Android host; Editor contains scene operations; Tests contains native tests.

Created for the Meshy Engine project by MESH.
