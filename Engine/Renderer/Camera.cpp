#include "Engine/Renderer/Camera.h"
#include <cmath>
#include <algorithm>
namespace meshy {
void Camera::setPerspective(float fov, float aspect, float nearPlane, float farPlane) {
    aspect = std::max(aspect, 0.0001f);
    nearPlane = std::max(nearPlane, 0.001f);
    farPlane = std::max(farPlane, nearPlane + 0.001f);
    const float radians = fov * 0.01745329251994329577f;
    const float f = 1.0f / std::tan(radians * 0.5f);
    projection_.fill(0.0f);
    projection_[0] = f / aspect;
    projection_[5] = f;
    projection_[10] = (farPlane + nearPlane) / (nearPlane - farPlane);
    projection_[11] = -1.0f;
    projection_[14] = (2.0f * farPlane * nearPlane) / (nearPlane - farPlane);
}
}
