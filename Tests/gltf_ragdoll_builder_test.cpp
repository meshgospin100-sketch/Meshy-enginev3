#include "Engine/Physics/GltfRagdollBuilder.h"

#include <cassert>
#include <cmath>
#include <string>
#include <vector>

int main() {
    meshy::GltfAsset asset;
    asset.nodes.resize(4);
    asset.nodes[0].name = "Hips";
    asset.nodes[0].parent = -1;
    asset.nodes[0].translation = {0.0f, 1.0f, 0.0f};
    asset.nodes[1].name = "Spine";
    asset.nodes[1].parent = 0;
    asset.nodes[1].translation = {0.0f, 0.45f, 0.0f};
    asset.nodes[2].name = "Head";
    asset.nodes[2].parent = 1;
    asset.nodes[2].translation = {0.0f, 0.35f, 0.0f};
    asset.nodes[3].name = "UnskinnedHelper";
    asset.nodes[3].parent = 0;
    asset.nodes[3].translation = {0.2f, 0.1f, 0.0f};

    meshy::GltfSkin skin;
    skin.jointNodeIndices = {2, 0, 1}; // Deliberately not in hierarchy order.
    skin.inverseBindMatrices.resize(3, meshy::Mat4::identity());
    asset.skins.push_back(skin);
    meshy::GltfPrimitive primitive;
    primitive.mesh.vertices = {
        {{0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f}},
        {{0.2f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {1.0f, 0.0f}},
        {{0.0f, 0.2f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f}}
    };
    primitive.skin.resize(3);
    asset.primitives.push_back(primitive);
    meshy::AnimationClip walk;
    walk.name = "MotorTest";
    walk.duration = 1.0f;
    meshy::AnimationTrack spineRotation;
    spineRotation.bone = 1;
    spineRotation.path = meshy::AnimationPath::Rotation;
    spineRotation.keys = {{0.0f, {0.0f, 0.0f, 0.0f}},
                          {1.0f, {0.0f, 25.0f, 0.0f}}};
    walk.tracks.push_back(spineRotation);
    asset.animations.push_back(walk);

    meshy::JoltRagdollDefinition definition;
    std::string error;
    assert(meshy::buildGltfRagdollDefinition(asset, 0, {3.0f, 0.0f, 2.0f},
                                              1.0f, definition, &error));
    assert(definition.segments.size() == 3);
    assert(definition.segments[0].parentIndex == -1);
    assert(definition.segments[1].parentIndex == 0);
    assert(definition.segments[2].parentIndex == 1);
    assert(std::abs(definition.segments[0].jointAnchor.x - 3.0f) < 0.001f);
    std::vector<meshy::Quat> sampledPose;
    assert(meshy::sampleGltfRagdollPose(asset, 0, 0, 0.5f, sampledPose, &error));
    assert(sampledPose.size() == 2);
    assert(std::abs(sampledPose[0].y) > 0.01f);

    meshy::JoltPhysicsWorld physics;
    assert(physics.initialize());
    const auto floor = physics.createBox({3.0f, -0.25f, 2.0f}, {5.0f, 0.25f, 5.0f}, 0.0f);
    assert(floor);
    const auto ragdoll = physics.createRagdoll(definition);
    assert(ragdoll);

    assert(physics.setRagdollMotorsEnabled(ragdoll, true));
    assert(physics.setRagdollMotorStrength(ragdoll, 4.0f, 0.9f, 140.0f));
    assert(physics.setRagdollPose(ragdoll, sampledPose));
    assert(physics.applyRagdollBalance(ragdoll, 2.0f, 0.2f));
    assert(physics.recoverRagdoll(ragdoll, 0.25f));
    assert(physics.applyRagdollImpulse(ragdoll, 1, {0.5f, 0.0f, 0.0f}));

    for (int i = 0; i < 30; ++i) physics.step(1.0f / 60.0f);
    meshy::Vec3 position;
    meshy::Quat rotation;
    assert(physics.getRagdollSegmentTransform(ragdoll, 0, position, rotation));
    assert(std::isfinite(position.x) && std::isfinite(position.y) && std::isfinite(position.z));
    std::vector<meshy::Mat4> physicsPalette;
    assert(meshy::buildGltfRagdollSkinPalette(asset, 0, definition, ragdoll,
                                              physics, physicsPalette, &error));
    assert(physicsPalette.size() == 3);
    assert(std::isfinite(physicsPalette[1].at(1, 3)));
    std::vector<meshy::MeshData> deformedMeshes;
    assert(meshy::deformGltfPrimitivesWithRagdoll(asset, 0, definition, ragdoll,
                                                  physics, deformedMeshes, &error));
    assert(deformedMeshes.size() == 1);
    assert(deformedMeshes[0].vertices.size() == 3);
    assert(std::isfinite(deformedMeshes[0].vertices[0].position.y));

    assert(physics.setRagdollMotorsEnabled(ragdoll, false));
    assert(physics.destroyRagdoll(ragdoll));
    assert(!physics.getRagdollSegmentTransform(ragdoll, 0, position, rotation));
    physics.shutdown();
    return 0;
}
