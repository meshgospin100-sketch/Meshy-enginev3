#pragma once
#include "Engine/Math/Math.h"

namespace meshy {
struct Ray { Vec3 origin{}; Vec3 direction{0,0,-1}; };
enum class GizmoOperation { Translate, Rotate, Scale };
enum class GizmoConstraint { X, Y, Z, XY, XZ, YZ, View };
struct TransformSnapshot { Vec3 position{}; Vec3 rotation{}; Vec3 scale{1,1,1}; };

bool intersectRayPlane(const Ray& ray, Vec3 point, Vec3 normal, Vec3& hit);
bool closestRayAxisPoint(const Ray& ray, Vec3 pivot, Vec3 axis,
                         float& axisParameter, float& rayParameter);

class TransformGizmoDrag {
public:
    bool begin(GizmoOperation operation, GizmoConstraint constraint,
               const Ray& ray, Vec3 pivot, Vec3 cameraForward,
               TransformSnapshot initial);
    bool update(const Ray& ray, TransformSnapshot& result) const;
    void end() { active_ = false; }
    bool active() const { return active_; }
private:
    GizmoOperation operation_ = GizmoOperation::Translate;
    GizmoConstraint constraint_ = GizmoConstraint::X;
    TransformSnapshot initial_{};
    Vec3 pivot_{};
    Vec3 axisU_{1,0,0}, axisV_{0,1,0}, planeNormal_{0,0,1};
    Vec3 startHit_{};
    float startAngle_ = 0.0f;
    bool active_ = false;
};
} // namespace meshy
