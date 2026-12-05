#pragma once
#include "Engine/Renderer/Camera.h"
namespace meshy {
struct Aabb { Vec3 minimum; Vec3 maximum; };
class PhysicsWorld { public: static bool overlaps(const Aabb& a, const Aabb& b); };
}
