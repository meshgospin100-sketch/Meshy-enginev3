#include "Editor/TransformGizmo.h"
#include <algorithm>
#include <cmath>

namespace meshy {
namespace {
void basisFor(GizmoConstraint c, Vec3& u, Vec3& v, Vec3& n) {
    switch (c) {
        case GizmoConstraint::X: u={1,0,0}; v={0,1,0}; n={0,0,1}; break;
        case GizmoConstraint::Y: u={0,1,0}; v={0,0,1}; n={1,0,0}; break;
        case GizmoConstraint::Z: u={0,0,1}; v={1,0,0}; n={0,1,0}; break;
        case GizmoConstraint::XY: u={1,0,0}; v={0,1,0}; n={0,0,1}; break;
        case GizmoConstraint::XZ: u={1,0,0}; v={0,0,1}; n={0,1,0}; break;
        case GizmoConstraint::YZ: u={0,1,0}; v={0,0,1}; n={1,0,0}; break;
        case GizmoConstraint::View: u={1,0,0}; v={0,1,0}; n={0,0,1}; break;
    }
}
bool isAxis(GizmoConstraint c) {
    return c==GizmoConstraint::X || c==GizmoConstraint::Y || c==GizmoConstraint::Z;
}
}
bool intersectRayPlane(const Ray& ray, Vec3 point, Vec3 normal, Vec3& hit) {
    const float denominator=dot(ray.direction,normal);
    if (std::abs(denominator)<1.0e-6f) return false;
    const float t=dot(point-ray.origin,normal)/denominator;
    if (t<0.0f || !std::isfinite(t)) return false;
    hit=ray.origin+ray.direction*t;
    return true;
}
bool closestRayAxisPoint(const Ray& ray, Vec3 pivot, Vec3 axis,
                         float& axisParameter, float& rayParameter) {
    axis=normalized(axis);
    const Vec3 w=ray.origin-pivot;
    const float b=dot(ray.direction,axis), d=dot(ray.direction,w), e=dot(axis,w);
    const float denominator=1.0f-b*b;
    if (denominator<1.0e-6f) return false;
    rayParameter=(b*e-d)/denominator;
    axisParameter=(e-b*d)/denominator;
    return rayParameter>=0.0f && std::isfinite(axisParameter) && std::isfinite(rayParameter);
}
bool TransformGizmoDrag::begin(GizmoOperation op, GizmoConstraint constraint,
    const Ray& ray, Vec3 pivot, Vec3 cameraForward, TransformSnapshot initial) {
    operation_=op; constraint_=constraint; initial_=initial; pivot_=pivot;
    basisFor(constraint,axisU_,axisV_,planeNormal_);
    if (op==GizmoOperation::Rotate) {
        if (constraint==GizmoConstraint::X) { axisU_={0,1,0}; axisV_={0,0,1}; planeNormal_={1,0,0}; }
        else if (constraint==GizmoConstraint::Y) { axisU_={0,0,1}; axisV_={1,0,0}; planeNormal_={0,1,0}; }
        else if (constraint==GizmoConstraint::Z) { axisU_={1,0,0}; axisV_={0,1,0}; planeNormal_={0,0,1}; }
        else return false;
    } else if (isAxis(constraint)) {
        planeNormal_=normalized(cross(axisU_,cross(cameraForward,axisU_)));
        axisV_=normalized(cross(planeNormal_,axisU_));
        if (lengthSquared(planeNormal_)<1.0e-8f) return false;
    }
    Vec3 hit;
    if (op==GizmoOperation::Rotate) {
        if (!intersectRayPlane(ray,pivot_,planeNormal_,hit)) return false;
        const Vec3 radial=normalized(hit-pivot_);
        if (lengthSquared(radial)<1.0e-8f) return false;
        startAngle_=std::atan2(dot(radial,axisV_),dot(radial,axisU_));
    } else if (isAxis(constraint)) {
        float axisT=0, rayT=0;
        if (!closestRayAxisPoint(ray,pivot_,axisU_,axisT,rayT)) return false;
        startHit_=pivot_+axisU_*axisT;
    } else {
        if (!intersectRayPlane(ray,pivot_,planeNormal_,hit)) return false;
        startHit_=hit;
    }
    active_=true;
    return true;
}
bool TransformGizmoDrag::update(const Ray& ray, TransformSnapshot& out) const {
    if (!active_) return false;
    out=initial_;
    if (operation_==GizmoOperation::Rotate) {
        Vec3 hit;
        if (!intersectRayPlane(ray,pivot_,planeNormal_,hit)) return false;
        const Vec3 radial=normalized(hit-pivot_);
        if (lengthSquared(radial)<1.0e-8f) return false;
        const float angle=std::atan2(dot(radial,axisV_),dot(radial,axisU_));
        const float delta=degrees(std::remainder(angle-startAngle_,2.0f*kPi));
        if (constraint_==GizmoConstraint::X) out.rotation.x+=delta;
        else if (constraint_==GizmoConstraint::Y) out.rotation.y+=delta;
        else out.rotation.z+=delta;
        return true;
    }
    Vec3 hit;
    if (isAxis(constraint_)) {
        float axisT=0, rayT=0;
        if (!closestRayAxisPoint(ray,pivot_,axisU_,axisT,rayT)) return false;
        hit=pivot_+axisU_*axisT;
    } else if (!intersectRayPlane(ray,pivot_,planeNormal_,hit)) return false;
    const Vec3 delta=hit-startHit_;
    const float du=dot(delta,axisU_);
    const float dv=isAxis(constraint_) ? 0.0f : dot(delta,axisV_);
    if (operation_==GizmoOperation::Translate) {
        out.position=initial_.position+axisU_*du+axisV_*dv;
    } else {
        const float factor=std::clamp(std::exp((du+dv)*0.8f),0.01f,100.0f);
        if (constraint_==GizmoConstraint::X) out.scale.x=std::max(0.001f,initial_.scale.x*factor);
        else if (constraint_==GizmoConstraint::Y) out.scale.y=std::max(0.001f,initial_.scale.y*factor);
        else if (constraint_==GizmoConstraint::Z) out.scale.z=std::max(0.001f,initial_.scale.z*factor);
        else if (constraint_==GizmoConstraint::XY) { out.scale.x=std::max(0.001f,initial_.scale.x*factor); out.scale.y=std::max(0.001f,initial_.scale.y*factor); }
        else if (constraint_==GizmoConstraint::XZ) { out.scale.x=std::max(0.001f,initial_.scale.x*factor); out.scale.z=std::max(0.001f,initial_.scale.z*factor); }
        else if (constraint_==GizmoConstraint::YZ) { out.scale.y=std::max(0.001f,initial_.scale.y*factor); out.scale.z=std::max(0.001f,initial_.scale.z*factor); }
    }
    return true;
}
} // namespace meshy
