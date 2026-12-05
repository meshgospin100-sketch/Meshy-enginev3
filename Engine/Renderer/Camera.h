#pragma once

#include "Engine/Math/Math.h"

namespace meshy {

class Camera {
public:
    void setPosition(Vec3 position) { position_ = position; }
    Vec3 position() const { return position_; }
    void setTarget(Vec3 target) { target_ = target; }
    Vec3 target() const { return target_; }
    void setUp(Vec3 up) { up_ = normalized(up); }
    void lookAt(Vec3 target) { target_ = target; }

    void setPerspective(float fovDegrees, float aspect, float nearPlane, float farPlane);
    Mat4 projection() const { return projection_; }
    Mat4 view() const { return lookAtMatrix(position_, target_, up_); }
    Mat4 viewProjection() const { return projection_ * view(); }
    Vec3 forward() const { return normalized(target_ - position_); }
    Vec3 right() const { return normalized(cross(forward(), up_)); }

private:
    Vec3 position_{0.0f, 2.0f, 5.0f};
    Vec3 target_{0.0f, 0.0f, 0.0f};
    Vec3 up_{0.0f, 1.0f, 0.0f};
    float fovDegrees_ = 60.0f;
    float aspect_ = 1.0f;
    float nearPlane_ = 0.1f;
    float farPlane_ = 1000.0f;
    Mat4 projection_ = perspectiveMatrix(60.0f, 1.0f, 0.1f, 1000.0f);
};

} // namespace meshy
