#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include "Engine/Renderer/Mesh.h"
#include "Engine/Math/Math.h"

namespace meshy {

struct Bounds3 {
    Vec3 minimum{};
    Vec3 maximum{};
    bool valid = false;
};

inline Bounds3 calculateBounds(const std::vector<MeshVertex>& vertices) {
    Bounds3 bounds;
    if (vertices.empty()) return bounds;
    const float inf = std::numeric_limits<float>::infinity();
    bounds.minimum = {inf, inf, inf};
    bounds.maximum = {-inf, -inf, -inf};
    for (const MeshVertex& vertex : vertices) {
        const Vec3 p = vertex.position;
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z))
            return {};
        bounds.minimum.x = std::min(bounds.minimum.x, p.x);
        bounds.minimum.y = std::min(bounds.minimum.y, p.y);
        bounds.minimum.z = std::min(bounds.minimum.z, p.z);
        bounds.maximum.x = std::max(bounds.maximum.x, p.x);
        bounds.maximum.y = std::max(bounds.maximum.y, p.y);
        bounds.maximum.z = std::max(bounds.maximum.z, p.z);
    }
    bounds.valid = true;
    return bounds;
}

// Conservative homogeneous clip-space AABB test. The box is rejected only
// when all eight transformed corners lie outside the same clip plane.
inline bool visibleInFrustum(const Bounds3& bounds, const Mat4& viewProjection,
                             const Mat4& model) {
    if (!bounds.valid) return true;
    const Mat4 mvp = viewProjection * model;
    std::array<std::array<float, 4>, 8> clip{};
    for (unsigned mask = 0; mask < 8; ++mask) {
        const float x = (mask & 1U) ? bounds.maximum.x : bounds.minimum.x;
        const float y = (mask & 2U) ? bounds.maximum.y : bounds.minimum.y;
        const float z = (mask & 4U) ? bounds.maximum.z : bounds.minimum.z;
        for (std::size_t row = 0; row < 4; ++row) {
            clip[mask][row] = mvp.at(row,0)*x + mvp.at(row,1)*y +
                              mvp.at(row,2)*z + mvp.at(row,3);
        }
    }
    for (unsigned plane = 0; plane < 6; ++plane) {
        bool allOutside = true;
        for (const auto& p : clip) {
            const float w = p[3];
            float distance = 0.0f;
            switch (plane) {
                case 0: distance = p[0] + w; break;
                case 1: distance = w - p[0]; break;
                case 2: distance = p[1] + w; break;
                case 3: distance = w - p[1]; break;
                case 4: distance = p[2] + w; break;
                default: distance = w - p[2]; break;
            }
            if (distance >= 0.0f) { allOutside = false; break; }
        }
        if (allOutside) return false;
    }
    return true;
}

} // namespace meshy
