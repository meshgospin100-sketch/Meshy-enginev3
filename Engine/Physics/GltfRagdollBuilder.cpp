#include "Engine/Physics/GltfRagdollBuilder.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <unordered_map>
#include <vector>

namespace meshy {
namespace {

bool fail(std::string* error, const std::string& message) {
    if (error) *error = message;
    return false;
}

Quat rotationFromY(Vec3 direction) {
    direction = normalized(direction);
    if (lengthSquared(direction) < 1.0e-8f) return {};
    const Vec3 up{0.0f, 1.0f, 0.0f};
    const float cosine = std::clamp(dot(up, direction), -1.0f, 1.0f);
    if (cosine < -0.9999f) return {1.0f, 0.0f, 0.0f, 0.0f};
    const Vec3 axis = cross(up, direction);
    return normalized({axis.x, axis.y, axis.z, 1.0f + cosine});
}

Vec3 rotateVector(Quat rotation, Vec3 value) {
    rotation = normalized(rotation);
    const Quat inverse{-rotation.x, -rotation.y, -rotation.z, rotation.w};
    const Quat vector{value.x, value.y, value.z, 0.0f};
    const Quat result = rotation * vector * inverse;
    return {result.x, result.y, result.z};
}

} // namespace

bool buildGltfRagdollDefinition(const GltfAsset& asset, std::size_t skinIndex,
                                Vec3 worldOffset, float uniformScale,
                                JoltRagdollDefinition& destination,
                                std::string* error) {
    if (skinIndex >= asset.skins.size()) return fail(error, "GLB skin index is out of range");
    if (!std::isfinite(uniformScale) || uniformScale <= 0.0f ||
        !std::isfinite(worldOffset.x) || !std::isfinite(worldOffset.y) ||
        !std::isfinite(worldOffset.z))
        return fail(error, "Ragdoll scale and offset must be finite and scale must be positive");

    const auto& skin = asset.skins[skinIndex];
    if (skin.jointNodeIndices.empty() || skin.jointNodeIndices.size() > 256)
        return fail(error, "GLB skin must contain between 1 and 256 joints");

    std::vector<Mat4> worldMatrices(asset.nodes.size(), Mat4::identity());
    std::vector<Quat> worldRotations(asset.nodes.size());
    std::vector<unsigned char> visit(asset.nodes.size(), 0);
    std::function<bool(std::size_t)> resolve = [&](std::size_t index) {
        if (index >= asset.nodes.size()) return false;
        if (visit[index] == 2) return true;
        if (visit[index] == 1) return false;
        visit[index] = 1;
        const auto& node = asset.nodes[index];
        const Mat4 local = compose(node.translation, node.rotation, node.scale);
        const Quat localRotation = quaternionFromEuler(node.rotation);
        if (node.parent >= 0) {
            const auto parent = static_cast<std::size_t>(node.parent);
            if (parent >= asset.nodes.size() || !resolve(parent)) return false;
            worldMatrices[index] = worldMatrices[parent] * local;
            worldRotations[index] = normalized(worldRotations[parent] * localRotation);
        } else {
            worldMatrices[index] = local;
            worldRotations[index] = localRotation;
        }
        visit[index] = 2;
        return true;
    };

    for (std::size_t i = 0; i < skin.jointNodeIndices.size(); ++i) {
        const auto node = skin.jointNodeIndices[i];
        if (node >= asset.nodes.size())
            return fail(error, "GLB skin contains an invalid or duplicate joint node");
        if (!resolve(node)) return fail(error, "GLB node hierarchy contains a cycle or invalid parent");
    }

    std::vector<std::uint32_t> orderedNodes = skin.jointNodeIndices;
    auto depth = [&](std::uint32_t node) {
        std::size_t value = 0;
        std::int32_t parent = asset.nodes[node].parent;
        while (parent >= 0 && value <= asset.nodes.size()) {
            ++value;
            parent = asset.nodes[static_cast<std::size_t>(parent)].parent;
        }
        return value;
    };
    std::stable_sort(orderedNodes.begin(), orderedNodes.end(),
                     [&](std::uint32_t a, std::uint32_t b) { return depth(a) < depth(b); });

    std::unordered_map<std::uint32_t, std::int32_t> orderedIndex;
    for (std::size_t i = 0; i < orderedNodes.size(); ++i)
        orderedIndex[orderedNodes[i]] = static_cast<std::int32_t>(i);

    std::vector<std::uint32_t> firstChild(orderedNodes.size(), UINT32_MAX);
    std::vector<std::int32_t> parentIndices(orderedNodes.size(), -1);
    for (std::size_t i = 0; i < orderedNodes.size(); ++i) {
        std::int32_t parent = asset.nodes[orderedNodes[i]].parent;
        while (parent >= 0) {
            const auto found = orderedIndex.find(static_cast<std::uint32_t>(parent));
            if (found != orderedIndex.end()) {
                parentIndices[i] = found->second;
                if (firstChild[static_cast<std::size_t>(found->second)] == UINT32_MAX)
                    firstChild[static_cast<std::size_t>(found->second)] = static_cast<std::uint32_t>(i);
                break;
            }
            parent = asset.nodes[static_cast<std::size_t>(parent)].parent;
        }
    }

    JoltRagdollDefinition result;
    result.segments.reserve(orderedNodes.size());
    std::vector<Vec3> jointPositions(orderedNodes.size());
    for (std::size_t i = 0; i < orderedNodes.size(); ++i) {
        const Vec3 p = transformPoint(worldMatrices[orderedNodes[i]], {});
        jointPositions[i] = worldOffset + p * uniformScale;
    }

    for (std::size_t i = 0; i < orderedNodes.size(); ++i) {
        const std::int32_t parent = parentIndices[i];
        const std::uint32_t child = firstChild[i];
        Vec3 from = jointPositions[i];
        Vec3 to = jointPositions[i];
        if (child != UINT32_MAX) to = jointPositions[child];
        else if (parent >= 0) {
            const Vec3 parentPosition = jointPositions[static_cast<std::size_t>(parent)];
            const Vec3 outward = normalized(from - parentPosition);
            to = from + outward * (0.16f * uniformScale);
        } else {
            to = from + Vec3{0.0f, 0.2f * uniformScale, 0.0f};
        }

        Vec3 axis = to - from;
        float boneLength = length(axis);
        if (!std::isfinite(boneLength) || boneLength < 0.025f) {
            boneLength = 0.12f * uniformScale;
            axis = {0.0f, boneLength, 0.0f};
        }

        JoltRagdollSegmentDesc segment;
        segment.parentIndex = parent;
        segment.position = (from + to) * 0.5f;
        segment.jointAnchor = jointPositions[i];
        const float radius = std::clamp(boneLength * 0.13f, 0.035f, 0.22f);
        segment.halfExtents = {radius, std::max(boneLength * 0.5f, 0.04f), radius};
        segment.rotation = rotationFromY(axis);
        const Quat inverseRotation{-segment.rotation.x, -segment.rotation.y,
                                   -segment.rotation.z, segment.rotation.w};
        segment.jointAnchorLocal = rotateVector(inverseRotation,
                                                segment.jointAnchor - segment.position);
        segment.mass = std::clamp(boneLength * 8.0f, 0.35f, 12.0f);
        segment.swingLimitRadians = 0.95f;
        segment.twistMinRadians = -0.65f;
        segment.twistMaxRadians = 0.65f;
        result.segments.push_back(segment);
    }

    destination = std::move(result);
    if (error) error->clear();
    return true;
}



bool buildGltfRagdollSkinPalette(const GltfAsset& asset, std::size_t skinIndex,
                                  const JoltRagdollDefinition& definition,
                                  JoltRagdollHandle ragdoll,
                                  const JoltPhysicsWorld& physics,
                                  std::vector<Mat4>& palette,
                                  std::string* error) {
    if (skinIndex >= asset.skins.size()) return fail(error, "GLB skin index is out of range");
    const auto& skin = asset.skins[skinIndex];
    if (!ragdoll || definition.segments.size() != skin.jointNodeIndices.size() ||
        skin.inverseBindMatrices.size() != skin.jointNodeIndices.size())
        return fail(error, "Ragdoll definition does not match the selected GLB skin");

    std::vector<std::uint32_t> ordered = skin.jointNodeIndices;
    for (const auto node : ordered)
        if (node >= asset.nodes.size()) return fail(error, "GLB skin references an invalid joint node");
    auto depth = [&](std::uint32_t node) {
        std::size_t value = 0;
        std::int32_t parent = asset.nodes[node].parent;
        while (parent >= 0 && value <= asset.nodes.size()) {
            ++value;
            parent = asset.nodes[static_cast<std::size_t>(parent)].parent;
        }
        return value;
    };
    std::stable_sort(ordered.begin(), ordered.end(),
                     [&](std::uint32_t a, std::uint32_t b) { return depth(a) < depth(b); });

    std::vector<Mat4> result(skin.jointNodeIndices.size(), Mat4::identity());
    for (std::size_t skinJoint = 0; skinJoint < skin.jointNodeIndices.size(); ++skinJoint) {
        const auto found = std::find(ordered.begin(), ordered.end(), skin.jointNodeIndices[skinJoint]);
        if (found == ordered.end()) return fail(error, "GLB skin joint could not be mapped to ragdoll segment");
        const std::size_t segmentIndex = static_cast<std::size_t>(found - ordered.begin());
        Vec3 bodyPosition;
        Quat bodyRotation;
        if (!physics.getRagdollSegmentTransform(ragdoll, segmentIndex, bodyPosition, bodyRotation))
            return fail(error, "Could not read simulated ragdoll segment transform");
        const Vec3 jointPosition = bodyPosition +
            rotateVector(bodyRotation, definition.segments[segmentIndex].jointAnchorLocal);
        const Mat4 jointWorld = translationMatrix(jointPosition) * rotationMatrix(bodyRotation);
        result[skinJoint] = jointWorld * skin.inverseBindMatrices[skinJoint];
    }
    palette = std::move(result);
    if (error) error->clear();
    return true;
}


bool deformGltfPrimitivesWithRagdoll(const GltfAsset& asset, std::size_t skinIndex,
                                    const JoltRagdollDefinition& definition,
                                    JoltRagdollHandle ragdoll,
                                    const JoltPhysicsWorld& physics,
                                    std::vector<MeshData>& deformedMeshes,
                                    std::string* error) {
    std::vector<Mat4> palette;
    if (!buildGltfRagdollSkinPalette(asset, skinIndex, definition, ragdoll,
                                     physics, palette, error)) return false;
    std::vector<MeshData> result;
    result.reserve(asset.primitives.size());
    for (const auto& primitive : asset.primitives) {
        MeshData mesh = primitive.mesh;
        if (!primitive.skin.empty() &&
            !applySkinning(mesh.vertices, primitive.skin, palette, error)) return false;
        result.push_back(std::move(mesh));
    }
    deformedMeshes = std::move(result);
    if (error) error->clear();
    return true;
}

bool sampleGltfRagdollPose(const GltfAsset& asset, std::size_t skinIndex,
                           std::size_t animationIndex, float timeSeconds,
                           std::vector<Quat>& localJointTargets,
                           std::string* error) {
    if (skinIndex >= asset.skins.size()) return fail(error, "GLB skin index is out of range");
    if (animationIndex >= asset.animations.size()) return fail(error, "GLB animation index is out of range");
    if (!std::isfinite(timeSeconds)) return fail(error, "Animation sample time must be finite");

    std::vector<std::uint32_t> ordered = asset.skins[skinIndex].jointNodeIndices;
    for (const auto node : ordered)
        if (node >= asset.nodes.size()) return fail(error, "GLB skin references an invalid joint node");
    auto depth = [&](std::uint32_t node) {
        std::size_t value = 0;
        std::int32_t parent = asset.nodes[node].parent;
        while (parent >= 0 && value <= asset.nodes.size()) {
            ++value;
            parent = asset.nodes[static_cast<std::size_t>(parent)].parent;
        }
        return value;
    };
    std::stable_sort(ordered.begin(), ordered.end(),
                     [&](std::uint32_t a, std::uint32_t b) { return depth(a) < depth(b); });

    const AnimationClip& clip = asset.animations[animationIndex];
    float sampleTime = std::max(0.0f, timeSeconds);
    if (clip.duration > 0.0f) sampleTime = std::fmod(sampleTime, clip.duration);
    std::vector<Quat> result;
    result.reserve(ordered.size());
    for (const auto node : ordered) {
        bool hasJointParent = false;
        std::int32_t parent = asset.nodes[node].parent;
        while (parent >= 0) {
            if (std::find(asset.skins[skinIndex].jointNodeIndices.begin(),
                          asset.skins[skinIndex].jointNodeIndices.end(),
                          static_cast<std::uint32_t>(parent)) !=
                asset.skins[skinIndex].jointNodeIndices.end()) {
                hasJointParent = true;
                break;
            }
            parent = asset.nodes[static_cast<std::size_t>(parent)].parent;
        }
        if (!hasJointParent) continue; // The root segment has no parent joint motor.
        Vec3 euler = asset.nodes[node].rotation;
        for (const auto& track : clip.tracks) {
            if (track.bone != node || track.path != AnimationPath::Rotation || track.keys.empty())
                continue;
            if (sampleTime <= track.keys.front().time) {
                euler = track.keys.front().value;
                break;
            }
            if (sampleTime >= track.keys.back().time) {
                euler = track.keys.back().value;
                break;
            }
            for (std::size_t key = 1; key < track.keys.size(); ++key) {
                if (sampleTime > track.keys[key].time) continue;
                const auto& a = track.keys[key - 1];
                const auto& b = track.keys[key];
                if (track.step || b.time <= a.time) euler = a.value;
                else {
                    const float t = std::clamp((sampleTime - a.time) / (b.time - a.time), 0.0f, 1.0f);
                    euler = a.value * (1.0f - t) + b.value * t;
                }
                break;
            }
            break;
        }
        result.push_back(quaternionFromEuler(euler));
    }
    localJointTargets = std::move(result);
    if (error) error->clear();
    return true;
}


} // namespace meshy
