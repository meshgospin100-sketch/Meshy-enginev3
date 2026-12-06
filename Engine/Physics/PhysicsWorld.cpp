#include "Engine/Physics/PhysicsWorld.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace meshy {

BodyHandle PhysicsWorld::createBody(const RigidBodyDesc& description) {
    std::uint32_t index;
    if (freeSlots_.empty()) {
        index = static_cast<std::uint32_t>(slots_.size());
        slots_.push_back({});
    } else {
        index = freeSlots_.back();
        freeSlots_.pop_back();
    }

    Slot& slot = slots_[index];
    slot.alive = true;
    slot.value = {};
    slot.value.position = description.position;
    slot.value.halfExtents = {
        std::max(std::abs(description.halfExtents.x), 1.0e-4f),
        std::max(std::abs(description.halfExtents.y), 1.0e-4f),
        std::max(std::abs(description.halfExtents.z), 1.0e-4f)
    };
    slot.value.velocity = description.velocity;
    slot.value.isStatic = description.mass <= 0.0f;
    slot.value.inverseMass = slot.value.isStatic ? 0.0f : 1.0f / std::max(description.mass, 1.0e-4f);
    slot.value.restitution = std::clamp(description.restitution, 0.0f, 1.0f);
    slot.value.friction = std::max(0.0f, description.friction);
    slot.value.useGravity = description.useGravity && !slot.value.isStatic;
    return {index, slot.generation};
}

bool PhysicsWorld::valid(BodyHandle handle) const {
    return handle.index < slots_.size() &&
           slots_[handle.index].alive &&
           slots_[handle.index].generation == handle.generation;
}

bool PhysicsWorld::destroyBody(BodyHandle handle) {
    if (!valid(handle)) return false;
    Slot& slot = slots_[handle.index];
    slot.alive = false;
    ++slot.generation;
    slot.value = {};
    freeSlots_.push_back(handle.index);
    return true;
}

PhysicsBody* PhysicsWorld::body(BodyHandle handle) {
    return valid(handle) ? &slots_[handle.index].value : nullptr;
}

const PhysicsBody* PhysicsWorld::body(BodyHandle handle) const {
    return valid(handle) ? &slots_[handle.index].value : nullptr;
}

void PhysicsWorld::setFixedTimeStep(float seconds) {
    fixedTimeStep_ = std::clamp(seconds, 1.0e-4f, 0.1f);
    accumulator_ = std::min(accumulator_, fixedTimeStep_);
}

void PhysicsWorld::setMaxSubSteps(std::uint32_t count) {
    maxSubSteps_ = std::clamp<std::uint32_t>(count, 1, 32);
}

void PhysicsWorld::addForce(BodyHandle handle, Vec3 force) {
    if (PhysicsBody* target = body(handle); target && !target->isStatic) {
        target->accumulatedForce += force;
    }
}

void PhysicsWorld::applyImpulse(BodyHandle handle, Vec3 impulse) {
    if (PhysicsBody* target = body(handle); target && !target->isStatic) {
        target->velocity += impulse * target->inverseMass;
    }
}

bool PhysicsWorld::raycast(Vec3 origin, Vec3 direction, float maxDistance, RaycastHit& hit) const {
    const float directionLength = length(direction);
    if (!std::isfinite(directionLength) || directionLength <= 1.0e-7f ||
        !std::isfinite(maxDistance) || maxDistance <= 0.0f) return false;
    direction = direction / directionLength;
    float closest = maxDistance;
    bool found = false;
    for (std::uint32_t index = 0; index < slots_.size(); ++index) {
        const Slot& slot = slots_[index];
        if (!slot.alive) continue;
        const Aabb box = bounds(slot.value);
        float tMin = 0.0f, tMax = closest;
        Vec3 normal{};
        const float o[3]{origin.x, origin.y, origin.z};
        const float d[3]{direction.x, direction.y, direction.z};
        const float mn[3]{box.minimum.x, box.minimum.y, box.minimum.z};
        const float mx[3]{box.maximum.x, box.maximum.y, box.maximum.z};
        for (int axis = 0; axis < 3; ++axis) {
            if (std::abs(d[axis]) < 1.0e-8f) {
                if (o[axis] < mn[axis] || o[axis] > mx[axis]) { tMin = maxDistance + 1.0f; break; }
                continue;
            }
            float a = (mn[axis] - o[axis]) / d[axis];
            float b = (mx[axis] - o[axis]) / d[axis];
            float sign = -1.0f;
            if (a > b) { std::swap(a, b); sign = 1.0f; }
            if (a > tMin) {
                tMin = a;
                normal = {};
                if (axis == 0) normal.x = sign;
                if (axis == 1) normal.y = sign;
                if (axis == 2) normal.z = sign;
            }
            tMax = std::min(tMax, b);
            if (tMin > tMax) break;
        }
        if (tMin < 0.0f || tMin > tMax || tMin >= closest) continue;
        closest = tMin;
        hit.distance = tMin;
        hit.point = origin + direction * tMin;
        hit.normal = lengthSquared(normal) > 0.0f ? normal : -direction;
        hit.friction = slot.value.friction;
        hit.body = {index, slot.generation};
        found = true;
    }
    return found;
}

Aabb PhysicsWorld::bounds(const PhysicsBody& target) {
    return {target.position - target.halfExtents, target.position + target.halfExtents};
}

bool PhysicsWorld::overlaps(const Aabb& a, const Aabb& b) {
    return a.minimum.x <= b.maximum.x && a.maximum.x >= b.minimum.x &&
           a.minimum.y <= b.maximum.y && a.maximum.y >= b.minimum.y &&
           a.minimum.z <= b.maximum.z && a.maximum.z >= b.minimum.z;
}

void PhysicsWorld::step(float deltaSeconds) {
    if (!std::isfinite(deltaSeconds) || deltaSeconds <= 0.0f) return;
    accumulator_ += std::min(deltaSeconds, 0.25f);
    std::uint32_t steps = 0;
    while (accumulator_ >= fixedTimeStep_ && steps < maxSubSteps_) {
        stepFixed(fixedTimeStep_);
        accumulator_ -= fixedTimeStep_;
        ++steps;
    }
    if (steps == maxSubSteps_ && accumulator_ >= fixedTimeStep_) {
        // Drop excessive backlog instead of allowing a spiral of death.
        accumulator_ = std::fmod(accumulator_, fixedTimeStep_);
    }
}

void PhysicsWorld::stepFixed(float deltaSeconds) {
    contacts_.clear();

    for (Slot& slot : slots_) {
        if (!slot.alive || slot.value.isStatic) continue;
        PhysicsBody& target = slot.value;
        Vec3 acceleration = target.accumulatedForce * target.inverseMass;
        if (target.useGravity) acceleration += gravity_;
        target.velocity += acceleration * deltaSeconds;
        target.position += target.velocity * deltaSeconds;
        target.accumulatedForce = {};
    }

    // Sweep-and-prune on the X axis avoids testing every possible pair when
    // bodies are spatially separated.
    struct Candidate {
        std::uint32_t index;
        float minimumX;
        float maximumX;
    };
    std::vector<Candidate> candidates;
    candidates.reserve(slots_.size());
    for (std::uint32_t index = 0; index < slots_.size(); ++index) {
        if (!slots_[index].alive) continue;
        const Aabb box = bounds(slots_[index].value);
        candidates.push_back({index, box.minimum.x, box.maximum.x});
    }
    std::sort(candidates.begin(), candidates.end(),
              [](const Candidate& a, const Candidate& b) { return a.minimumX < b.minimumX; });

    for (std::size_t i = 0; i < candidates.size(); ++i) {
        const Candidate& first = candidates[i];
        for (std::size_t j = i + 1; j < candidates.size(); ++j) {
            const Candidate& second = candidates[j];
            if (second.minimumX > first.maximumX) break;

            Slot& slotA = slots_[first.index];
            Slot& slotB = slots_[second.index];
            PhysicsBody& a = slotA.value;
            PhysicsBody& b = slotB.value;
            if (a.isStatic && b.isStatic) continue;
            if (!overlaps(bounds(a), bounds(b))) continue;

            BodyHandle handleA{first.index, slotA.generation};
            BodyHandle handleB{second.index, slotB.generation};
            solveContact(handleA, handleB, a, b);
        }
    }
}

void PhysicsWorld::solveContact(BodyHandle aHandle, BodyHandle bHandle,
                                PhysicsBody& a, PhysicsBody& b) {
    const Aabb boxA = bounds(a);
    const Aabb boxB = bounds(b);
    const float overlapX = std::min(boxA.maximum.x, boxB.maximum.x) -
                           std::max(boxA.minimum.x, boxB.minimum.x);
    const float overlapY = std::min(boxA.maximum.y, boxB.maximum.y) -
                           std::max(boxA.minimum.y, boxB.minimum.y);
    const float overlapZ = std::min(boxA.maximum.z, boxB.maximum.z) -
                           std::max(boxA.minimum.z, boxB.minimum.z);

    Vec3 normal{};
    float penetration = overlapX;
    if (overlapY < penetration) penetration = overlapY;
    if (overlapZ < penetration) penetration = overlapZ;

    if (penetration == overlapX) normal = {a.position.x < b.position.x ? 1.0f : -1.0f, 0, 0};
    else if (penetration == overlapY) normal = {0, a.position.y < b.position.y ? 1.0f : -1.0f, 0};
    else normal = {0, 0, a.position.z < b.position.z ? 1.0f : -1.0f};

    contacts_.push_back({aHandle, bHandle, normal, penetration});

    const float inverseMassSum = a.inverseMass + b.inverseMass;
    if (inverseMassSum <= 0.0f) return;

    // Positional correction suppresses persistent sinking while retaining a
    // small slop to avoid jitter at resting contacts.
    constexpr float kPositionSlop = 0.001f;
    constexpr float kPositionCorrection = 0.8f;
    const float correctionMagnitude =
        std::max(penetration - kPositionSlop, 0.0f) * kPositionCorrection / inverseMassSum;
    const Vec3 correction = normal * correctionMagnitude;
    a.position -= correction * a.inverseMass;
    b.position += correction * b.inverseMass;

    Vec3 relativeVelocity = b.velocity - a.velocity;
    const float velocityAlongNormal = dot(relativeVelocity, normal);
    if (velocityAlongNormal > 0.0f) return;

    const float restitution = std::min(a.restitution, b.restitution);
    const float impulseMagnitude = -(1.0f + restitution) * velocityAlongNormal / inverseMassSum;
    const Vec3 impulse = normal * impulseMagnitude;
    a.velocity -= impulse * a.inverseMass;
    b.velocity += impulse * b.inverseMass;

    relativeVelocity = b.velocity - a.velocity;
    const Vec3 tangentVelocity = relativeVelocity - normal * dot(relativeVelocity, normal);
    const Vec3 tangent = normalized(tangentVelocity);
    if (lengthSquared(tangent) <= 1.0e-8f) return;

    float frictionImpulse = -dot(relativeVelocity, tangent) / inverseMassSum;
    const float frictionCoefficient = std::sqrt(a.friction * b.friction);
    const float maximumFriction = impulseMagnitude * frictionCoefficient;
    frictionImpulse = std::clamp(frictionImpulse, -maximumFriction, maximumFriction);
    const Vec3 friction = tangent * frictionImpulse;
    a.velocity -= friction * a.inverseMass;
    b.velocity += friction * b.inverseMass;
}

} // namespace meshy
