# Meshy Engine V3

**Meshy Engine V3** is an Android-first native C++17 game-engine project by **MESH**. The Android shell is Java; the engine systems and renderer are native C++ and OpenGL ES 2.0. It does not use a WebView.

## Implemented engine foundations

- **Core and math:** explicit engine/application lifecycle, vectors, quaternions, column-major matrices, projection/view math and TRS composition.
- **Scene graph and ECS:** generational entity handles, typed component pools, parent/child hierarchy, cycle rejection, world transforms and scene/ECS synchronization.
- **Editor operations:** entity selection, transform editing, reparenting and a command-based transform undo/redo history.
- **Static mesh import:** Wavefront OBJ files, polygon triangulation, normals/UVs, negative indices and validation.
- **glTF/GLB 2.0 import:** GLB container validation; JSON glTF/GLB buffers; external and base64 buffers; buffer views/accessors; triangle list/strip/fan meshes; positions, normals, UVs, skin attributes, morph position/normal deltas, nodes, parent relationships, skins/inverse-bind matrices, PBR factors, image byte sources and LINEAR/STEP TRS animation tracks.
- **Skeleton and deformation:** validated bone hierarchy, global/inverse-bind joint-palette construction, four-influence vertex skinning, and weighted morph-target deformation.
- **Animation:** time-based translation/rotation/scale tracks with LINEAR and STEP interpolation and loop/non-loop playback.
- **Materials and textures:** metallic-roughness PBR material data, a CPU Cook-Torrance lighting evaluator, RGBA8 texture sampling and glTF image-source retention.
- **Physics foundations:** fixed-step AABB rigid bodies, gravity, forces, impulses, sweep-and-prune, contact response, a distance-joint constraint solver and a swept-AABB time-of-impact query.
- **Terrain:** heightfield creation, Raise/Lower/Smooth/Flatten brushes, normal generation and indexed terrain mesh generation.
- **Scripting:** native C++ behaviour lifecycle hooks (onCreate, onUpdate, onDestroy) and scene-owned script runtime.
- **Audio:** PCM mono/stereo clip validation, voice management, resampling and a software stereo mixer.
- **Lighting and shadows:** directional-light data, Cook-Torrance lighting evaluation, CPU shadow-depth storage and 3x3 percentage-closer visibility sampling.
- **Android host and rendering:** landscape GLSurfaceView, JNI bridge, native GLES2 renderer, indexed GPU mesh buffers, depth testing, back-face culling and a rendered preview cube.
- **Automated tests:** scene/ECS/transform/physics/renderer/serialization/OBJ tests plus runtime-system and GLB-importer tests.

## Build and test

Requirements:
- JDK 17
- Gradle 8.9
- Android SDK platform 35 and build tools 35.0.0
- Android NDK 27.2.12479018
- CMake 3.22.1

Run the native host tests:

    cmake -S . -B build/host -DCMAKE_BUILD_TYPE=Release
    cmake --build build/host --parallel
    ctest --test-dir build/host --output-on-failure

Build the Android debug APK:

    gradle --no-daemon :app:assembleDebug

The APK is written to Android/app/build/outputs/apk/debug/. GitHub Actions runs the host tests and Android build on pushes to main, pull requests and manual workflow dispatches.

## Important integration boundaries

This repository now contains working, testable foundations for each category in the initial missing-systems checklist. It is **not yet a finished production engine**, and some systems still need further integration:

- **Physics:** sparse accessors, matrix-authored nodes, CUBICSPLINE interpolation, animation weight channels, Draco/meshopt compression and automatic submesh splitting are not supported. The importer stores encoded image bytes; it does not decode PNG/JPEG images.
- **Skinning:** joint palettes and CPU vertex deformation are implemented. A per-vertex normalized weight-paint API is implemented; a visual weight-painting editor and GPU skinning path are not yet present.
- **Morph targets and animation:** CPU morph deformation and TRS clips are implemented. Morph-weight animation, animation blending/state machines, IK, retargeting and animation events are not yet connected.
- **Materials and textures:** PBR data and a CPU BRDF evaluator are implemented. The GLES2 renderer now has a metallic-roughness PBR shader and RGBA8 texture upload/sampling path. The importer still retains compressed image bytes rather than decoding PNG/JPEG, and sampler-specific settings, UV transforms and complete alpha handling remain unfinished.
- **Physics:** AABB rigid-body contacts, a distance constraint and a swept-AABB query are implemented. The joint/query helpers are not yet a full constraint graph/CCD pipeline inside every physics step. Rotated/convex shapes, articulated constraints and a dynamic BVH remain unfinished.
- **Terrain and editor:** terrain sculpting produces mesh data, and transform history is implemented. The Android app now includes viewport tap-picking, a native editor toolbar and transform panel for adding/selecting cubes, moving/rotating/scaling the selected object, transform undo/redo and Play/Stop. A complete editor still needs viewport picking, manipulators/gizmos, a real hierarchy/outliner and inspector, asset browser/import UI, scene-aware GLB rendering, terrain brush UI and weight-painting UI.
- **Scripting and audio:** scripting has native C++ behaviours and a bounded 16-register bytecode VM, but no source-language parser, debugger or hot reload. Audio has a tested software PCM mixer and an Android OpenSL ES output backend; a game-facing audio asset importer/clip browser is not present.
- **Lighting:** CPU shadow-map storage and filtered visibility sampling are implemented. The GLES2 PBR path currently uses directional direct lighting but does not yet render or sample GPU shadow maps.
- **Persistence:** version 1 .mshy scene files preserve object names, local transforms and parent relationships. Full asset/material/animation/audio references are not yet serialized.

These boundaries are intentional and documented so that a passing compile or a data structure is not mistaken for a finished editor or GPU feature.

## Repository layout

- Engine/Core/ — engine/application lifecycle and logging.
- Engine/Math/ — math primitives.
- Engine/Renderer/ — camera, mesh data and GLES2 renderer.
- Engine/Scene/ — object hierarchy and scene serialization.
- Engine/ECS/ — entities and components.
- Engine/Physics/ — rigid-body simulation.
- Engine/Assets/ — OBJ and glTF/GLB importers.
- Engine/Runtime/ — animation, deformation, materials, terrain, scripting, audio and lighting foundations.
- Engine/Platform/Android/ — Android platform integration.
- Android/app/ — Java activity, JNI bridge and Android build target.
- Editor/ — scene selection, transform operations and history.
- Assets/ — project asset directories.
- Tests/ — host-side C++ tests.

## Creator

Created for the Meshy Engine project by **MESH**.
