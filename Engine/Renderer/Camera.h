#pragma once
#include <array>
namespace meshy {
struct Vec3 { float x=0, y=0, z=0; };
class Camera {
public:
    void setPosition(Vec3 position) { position_ = position; }
    Vec3 position() const { return position_; }
    void setPerspective(float fovDegrees, float aspect, float nearPlane, float farPlane);
    std::array<float,16> projection() const { return projection_; }
private:
    Vec3 position_{0,0,3};
    std::array<float,16> projection_{};
};
}
