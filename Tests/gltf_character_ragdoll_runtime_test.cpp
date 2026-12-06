#include "Engine/Physics/GltfCharacterRagdoll.h"

#include <cassert>
#include <cmath>
#include <string>

int main() {
    meshy::GltfAsset asset;
    asset.nodes.resize(3);
    asset.nodes[0].name = "Hips";
    asset.nodes[0].translation = {0.0f, 1.0f, 0.0f};
    asset.nodes[1].name = "Spine";
    asset.nodes[1].parent = 0;
    asset.nodes[1].translation = {0.0f, 0.45f, 0.0f};
    asset.nodes[2].name = "Head";
    asset.nodes[2].parent = 1;
    asset.nodes[2].translation = {0.0f, 0.35f, 0.0f};

    meshy::GltfSkin skin;
    skin.jointNodeIndices = {0, 1, 2};
    skin.inverseBindMatrices.resize(3, meshy::Mat4::identity());
    asset.skins.push_back(skin);

    meshy::GltfPrimitive primitive;
    primitive.mesh.vertices = {
        {{0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f}},
        {{0.2f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {1.0f, 0.0f}},
        {{0.0f, 0.2f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f}}
    };
    asset.primitives.push_back(primitive);

    meshy::AnimationClip clip;
    clip.name = "Idle";
    clip.duration = 1.0f;
    meshy::AnimationTrack spine;
    spine.bone = 1;
    spine.path = meshy::AnimationPath::Rotation;
    spine.keys = {{0.0f, {0.0f, 0.0f, 0.0f}},
                  {1.0f, {0.0f, 20.0f, 0.0f}}};
    clip.tracks.push_back(spine);
    asset.animations.push_back(clip);

    meshy::JoltPhysicsWorld physics;
    assert(physics.initialize());
    assert(physics.createBox({0.0f, -0.25f, 0.0f}, {5.0f, 0.25f, 5.0f}, 0.0f));

    meshy::GltfCharacterRagdoll character;
    std::string error;
    assert(character.create(physics, asset, 0, {0.0f, 0.0f, 0.0f}, 1.0f, &error));
    assert(character.valid());
    assert(character.driveAnimation(asset, 0, 0, 0.5f, 0.65f, &error));
    assert(character.balance(2.0f, 0.2f));
    assert(character.applyImpulse(1, {0.4f, 0.0f, 0.0f}));
    assert(character.recover(0.5f));

    for (int i = 0; i < 30; ++i) physics.step(1.0f / 60.0f);

    std::vector<meshy::Mat4> palette;
    assert(character.skinPalette(asset, 0, palette, &error));
    assert(palette.size() == 3);
    std::vector<meshy::MeshData> deformed;
    assert(character.deformMeshes(asset, 0, deformed, &error));
    assert(deformed.size() == 1);
    assert(deformed[0].vertices.size() == 3);
    assert(std::isfinite(palette[0].at(1, 3)));

    assert(character.setMotorized(false));
    character.destroy();
    assert(!character.valid());
    physics.shutdown();
    return 0;
}
