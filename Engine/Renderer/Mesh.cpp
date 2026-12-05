#include "Engine/Renderer/Mesh.h"

namespace meshy {

MeshData makeCubeMesh(float size) {
    const float h = size * 0.5f;
    MeshData mesh;
    const auto face = [&mesh, h](Vec3 normal, Vec3 a, Vec3 b, Vec3 c, Vec3 d) {
        const std::uint16_t base = static_cast<std::uint16_t>(mesh.vertices.size());
        mesh.vertices.push_back({a, normal, {0, 0}});
        mesh.vertices.push_back({b, normal, {1, 0}});
        mesh.vertices.push_back({c, normal, {1, 1}});
        mesh.vertices.push_back({d, normal, {0, 1}});
        mesh.indices.insert(mesh.indices.end(), {
            base, static_cast<std::uint16_t>(base+1), static_cast<std::uint16_t>(base+2),
            base, static_cast<std::uint16_t>(base+2), static_cast<std::uint16_t>(base+3)
        });
    };
    face({0,0,1}, {-h,-h,h}, {h,-h,h}, {h,h,h}, {-h,h,h});
    face({0,0,-1}, {h,-h,-h}, {-h,-h,-h}, {-h,h,-h}, {h,h,-h});
    face({1,0,0}, {h,-h,h}, {h,-h,-h}, {h,h,-h}, {h,h,h});
    face({-1,0,0}, {-h,-h,-h}, {-h,-h,h}, {-h,h,h}, {-h,h,-h});
    face({0,1,0}, {-h,h,h}, {h,h,h}, {h,h,-h}, {-h,h,-h});
    face({0,-1,0}, {-h,-h,-h}, {h,-h,-h}, {h,-h,h}, {-h,-h,h});
    return mesh;
}

} // namespace meshy
