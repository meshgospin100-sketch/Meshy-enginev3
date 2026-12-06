#include "Editor/TransformGizmo.h"
#include <cassert>
#include <cmath>
int main() {
    using namespace meshy;
    Vec3 hit;
    assert(intersectRayPlane({{0,0,5},{0,0,-1}}, {}, {0,0,1}, hit));
    assert(std::abs(hit.z)<1e-5f);
    float axisT=0, rayT=0;
    assert(closestRayAxisPoint({{1,0,5},{0,0,-1}}, {}, {1,0,0}, axisT, rayT));
    assert(std::abs(axisT-1.0f)<1e-4f);
    TransformGizmoDrag drag;
    TransformSnapshot initial{{0,0,0},{0,0,0},{1,1,1}}, result;
    assert(drag.begin(GizmoOperation::Translate,GizmoConstraint::X,
        {{0,0,5},{0,0,-1}}, {}, {0,0,-1}, initial));
    assert(drag.update({{2,0,5},{0,0,-1}},result));
    assert(std::abs(result.position.x-2.0f)<1e-4f);
    drag.end();
    assert(!drag.active());
    return 0;
}
