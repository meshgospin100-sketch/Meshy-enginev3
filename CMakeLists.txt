cmake_minimum_required(VERSION 3.22.1)
project(MeshyEngineV3 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)

# Jolt is pinned to a tagged release so Android and host builds use the same API.
set(ENABLE_ALL_WARNINGS OFF CACHE BOOL "" FORCE)
set(GENERATE_DEBUG_SYMBOLS OFF CACHE BOOL "" FORCE)
set(INTERPROCEDURAL_OPTIMIZATION OFF CACHE BOOL "" FORCE)
set(ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(OVERRIDE_CXX_FLAGS OFF CACHE BOOL "" FORCE)
set(CPP_RTTI_ENABLED OFF CACHE BOOL "" FORCE)
set(CPP_EXCEPTIONS_ENABLED OFF CACHE BOOL "" FORCE)
set(TARGET_UNIT_TESTS OFF CACHE BOOL "" FORCE)
set(TARGET_HELLO_WORLD OFF CACHE BOOL "" FORCE)
set(TARGET_PERFORMANCE_TEST OFF CACHE BOOL "" FORCE)
set(TARGET_SAMPLES OFF CACHE BOOL "" FORCE)
set(TARGET_VIEWER OFF CACHE BOOL "" FORCE)
set(JPH_USE_DX12 OFF CACHE BOOL "" FORCE)
set(JPH_USE_VK OFF CACHE BOOL "" FORCE)
set(JPH_USE_MTL OFF CACHE BOOL "" FORCE)
set(JPH_USE_CPU_COMPUTE OFF CACHE BOOL "" FORCE)
set(USE_SSE4_1 OFF CACHE BOOL "" FORCE)
set(USE_SSE4_2 OFF CACHE BOOL "" FORCE)
set(USE_AVX OFF CACHE BOOL "" FORCE)
set(USE_AVX2 OFF CACHE BOOL "" FORCE)
set(USE_AVX512 OFF CACHE BOOL "" FORCE)
set(USE_LZCNT OFF CACHE BOOL "" FORCE)
set(USE_TZCNT OFF CACHE BOOL "" FORCE)
set(USE_F16C OFF CACHE BOOL "" FORCE)
set(USE_FMADD OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
    joltphysics
    GIT_REPOSITORY https://github.com/jrouwe/JoltPhysics.git
    GIT_TAG v5.7.0
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR Build
)
FetchContent_MakeAvailable(joltphysics)

add_library(meshy_engine STATIC
    Engine/Core/Engine.cpp
    Engine/Core/Application.cpp
    Engine/Core/Logger.cpp
    Engine/Renderer/Renderer.cpp
    Engine/Renderer/Camera.cpp
    Engine/Renderer/Mesh.cpp
    Engine/Assets/ObjImporter.cpp
    Engine/Assets/GltfImporter.cpp
    Engine/Assets/AssetFactory.cpp
    Engine/Scene/Scene.cpp
    Engine/Scene/SceneSerializer.cpp
    Engine/Scene/GameObject.cpp
    Engine/ECS/Registry.cpp
    Engine/Physics/PhysicsWorld.cpp
    Engine/Physics/JoltPhysicsWorld.cpp
    Engine/Physics/GltfRagdollBuilder.cpp
    Engine/Physics/GltfCharacterRagdoll.cpp
    Engine/Physics/VehiclePhysics.cpp
    Engine/Runtime/RuntimeSystems.cpp
    Engine/World/WorldPartition.cpp
    Engine/World/TerrainEditor.cpp
    Engine/World/RoadNetwork.cpp
    Engine/Platform/Android/AndroidPlatform.cpp
    Engine/Platform/Android/AndroidAudioOutput.cpp
    Editor/Editor.cpp
    Editor/TransformGizmo.cpp
    Editor/TransformGizmo.cpp
)
target_include_directories(meshy_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(meshy_engine PUBLIC Jolt)
target_compile_options(meshy_engine PRIVATE -Wall -Wextra -Wpedantic)

if(ANDROID)
    add_library(meshy_native SHARED Android/app/src/main/cpp/native_engine.cpp)
    target_include_directories(meshy_native PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(meshy_native PRIVATE meshy_engine android log GLESv2 OpenSLES)
endif()

include(CTest)
if(BUILD_TESTING AND NOT ANDROID)
    add_executable(scene_test Tests/scene_test.cpp)
    target_link_libraries(scene_test PRIVATE meshy_engine)
    add_test(NAME scene_test COMMAND scene_test)

    add_executable(transform_test Tests/transform_test.cpp)
    target_link_libraries(transform_test PRIVATE meshy_engine)
    add_test(NAME transform_test COMMAND transform_test)

    add_executable(ecs_test Tests/ecs_test.cpp)
    target_link_libraries(ecs_test PRIVATE meshy_engine)
    add_test(NAME ecs_test COMMAND ecs_test)

    add_executable(gltf_ragdoll_builder_test Tests/gltf_ragdoll_builder_test.cpp)
    target_link_libraries(gltf_ragdoll_builder_test PRIVATE meshy_engine)
    add_test(NAME gltf_ragdoll_builder_test COMMAND gltf_ragdoll_builder_test)

    add_executable(gltf_character_ragdoll_runtime_test Tests/gltf_character_ragdoll_runtime_test.cpp)
    target_link_libraries(gltf_character_ragdoll_runtime_test PRIVATE meshy_engine)
    add_test(NAME gltf_character_ragdoll_runtime_test COMMAND gltf_character_ragdoll_runtime_test)

    add_executable(jolt_physics_test Tests/jolt_physics_test.cpp)
    target_link_libraries(jolt_physics_test PRIVATE meshy_engine)
    add_test(NAME jolt_physics_test COMMAND jolt_physics_test)

    add_executable(physics_test Tests/physics_test.cpp)
    target_link_libraries(physics_test PRIVATE meshy_engine)
    add_test(NAME physics_test COMMAND physics_test)

    add_executable(vehicle_physics_test Tests/vehicle_physics_test.cpp)
    target_link_libraries(vehicle_physics_test PRIVATE meshy_engine)
    add_test(NAME vehicle_physics_test COMMAND vehicle_physics_test)

    add_executable(renderer_test Tests/renderer_test.cpp)
    target_link_libraries(renderer_test PRIVATE meshy_engine)
    add_test(NAME renderer_test COMMAND renderer_test)

    add_executable(scene_serialization_test Tests/scene_serialization_test.cpp)
    target_link_libraries(scene_serialization_test PRIVATE meshy_engine)
    add_test(NAME scene_serialization_test COMMAND scene_serialization_test)

    add_executable(application_physics_test Tests/application_physics_test.cpp)
    target_link_libraries(application_physics_test PRIVATE meshy_engine)
    add_test(NAME application_physics_test COMMAND application_physics_test)

    add_executable(obj_importer_test Tests/obj_importer_test.cpp)
    target_link_libraries(obj_importer_test PRIVATE meshy_engine)
    add_test(NAME obj_importer_test COMMAND obj_importer_test)

    add_executable(runtime_systems_test Tests/runtime_systems_test.cpp)
    target_link_libraries(runtime_systems_test PRIVATE meshy_engine)
    add_test(NAME runtime_systems_test COMMAND runtime_systems_test)

    add_executable(gltf_importer_test Tests/gltf_importer_test.cpp)
    target_link_libraries(gltf_importer_test PRIVATE meshy_engine)
    add_test(NAME gltf_importer_test COMMAND gltf_importer_test)

    add_executable(transform_gizmo_test Tests/transform_gizmo_test.cpp)
    target_link_libraries(transform_gizmo_test PRIVATE meshy_engine)
    add_test(NAME transform_gizmo_test COMMAND transform_gizmo_test)

    add_executable(terrain_editor_test Tests/terrain_editor_test.cpp)
    target_link_libraries(terrain_editor_test PRIVATE meshy_engine)
    add_test(NAME terrain_editor_test COMMAND terrain_editor_test)

    add_executable(world_partition_test Tests/world_partition_test.cpp)
    target_link_libraries(world_partition_test PRIVATE meshy_engine)
    add_test(NAME world_partition_test COMMAND world_partition_test)

    add_executable(gameplay_runtime_test Tests/gameplay_runtime_test.cpp)
    target_link_libraries(gameplay_runtime_test PRIVATE meshy_engine)
    add_test(NAME gameplay_runtime_test COMMAND gameplay_runtime_test)

    add_executable(ncc_game_test Tests/ncc_game_test.cpp)\n    target_link_libraries(ncc_game_test PRIVATE meshy_engine)\n    add_test(NAME ncc_game_test COMMAND ncc_game_test)\n\n    add_executable(asset_factory_test Tests/asset_factory_test.cpp)
    target_link_libraries(asset_factory_test PRIVATE meshy_engine)
    add_test(NAME asset_factory_test COMMAND asset_factory_test)

    add_executable(road_network_test Tests/road_network_test.cpp)
    target_link_libraries(road_network_test PRIVATE meshy_engine)
    add_test(NAME road_network_test COMMAND road_network_test)

    add_executable(world_partition_scene_test Tests/world_partition_scene_test.cpp)
    target_link_libraries(world_partition_scene_test PRIVATE meshy_engine)
    add_test(NAME world_partition_scene_test COMMAND world_partition_scene_test)

    set(MESHY_TEST_TARGETS
        scene_test
        transform_test
        ecs_test
        physics_test
        jolt_physics_test
        gltf_ragdoll_builder_test
        gltf_character_ragdoll_runtime_test
        vehicle_physics_test
        renderer_test
        scene_serialization_test
        application_physics_test
        obj_importer_test
        runtime_systems_test
        gltf_importer_test
        transform_gizmo_test
        terrain_editor_test
        world_partition_test
        world_partition_scene_test
        road_network_test
        asset_factory_test
        gameplay_runtime_test
    )
    if(NOT MSVC)
        foreach(test_target IN LISTS MESHY_TEST_TARGETS)
            target_compile_options(${test_target} PRIVATE -UNDEBUG)
        endforeach()
    endif()
endif()
