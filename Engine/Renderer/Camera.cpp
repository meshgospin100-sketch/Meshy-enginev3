#include "Engine/Renderer/Camera.h"

#include <algorithm>

namespace meshy {

void Camera::setPerspective(float fovDegrees, float aspect, float nearPlane, float farPlane) {
    fovDegrees_ = std::clamp(fovDegrees, 1.0f, 179.0f);
    aspect_ = std::max(aspect, 1.0e-4f);
    nearPlane_ = std::max(nearPlane, 1.0e-4f);
    farPlane_ = std::max(farPlane, nearPlane_ + 1.0e-3f);
    projection_ = perspectiveMatrix(fovDegrees_, aspect_, nearPlane_, farPlane_);
}

} // namespace meshy
