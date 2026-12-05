cmake_minimum_required(VERSION 3.22.1)
project(MeshyEngineV3 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(meshy_engine STATIC
    Engine/Core/Engine.cpp
    Engine/Core/Application.cpp
    Engine/Core/Logger.cpp
    Engine/Renderer/Renderer.cpp
    Engine/Renderer/Camera.cpp
    Engine/Scene/Scene.cpp
    Engine/Scene/GameObject.cpp
    Engine/ECS/Registry.cpp
    Engine/Physics/PhysicsWorld.cpp
    Engine/Platform/Android/AndroidPlatform.cpp
    Editor/Editor.cpp
)
target_include_directories(meshy_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(meshy_engine PRIVATE -Wall -Wextra -Wpedantic)

if(ANDROID)
    add_library(meshy_native SHARED Android/app/src/main/cpp/native_engine.cpp)
    target_include_directories(meshy_native PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(meshy_native PRIVATE meshy_engine android log GLESv2)
endif()

include(CTest)
if(BUILD_TESTING AND NOT ANDROID)
    add_executable(scene_test Tests/scene_test.cpp)
    target_link_libraries(scene_test PRIVATE meshy_engine)
    add_test(NAME scene_test COMMAND scene_test)

    add_executable(transform_test Tests/transform_test.cpp)
    target_link_libraries(transform_test PRIVATE meshy_engine)
    add_test(NAME transform_test COMMAND transform_test)
endif()
