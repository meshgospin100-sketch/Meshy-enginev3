#pragma once

#include <cstdint>
#include <vector>
#include "Engine/Math/Math.h"

namespace meshy {

struct MeshVertex {
    Vec3 position{};
    Vec3 normal{0.0f, 1.0f, 0.0f};
    Vec2 uv{};
};

struct MeshData {
    std::vector<MeshVertex> vertices;
    std::vector<std::uint16_t> indices;
};

struct Color {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    float a = 1.0f;
};

struct MeshHandle {
    std::uint32_t id = 0;
    explicit operator bool() const { return id != 0; }
};

struct TextureHandle {
    std::uint32_t id = 0;
    explicit operator bool() const { return id != 0; }
};

MeshData makeCubeMesh(float size = 1.0f);

} // namespace meshy
