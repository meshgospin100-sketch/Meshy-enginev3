#include "Engine/Runtime/RuntimeSystems.h"
#include "Engine/ECS/Component.h"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <memory>
#include <vector>

using namespace meshy;

namespace {
void appendU16(std::vector<std::uint8_t>& bytes, std::uint16_t value) {
    bytes.push_back(static_cast<std::uint8_t>(value));
    bytes.push_back(static_cast<std::uint8_t>(value >> 8U));
}
void appendText(std::vector<std::uint8_t>& bytes, const char* text) {
    while (*text) bytes.push_back(static_cast<std::uint8_t>(*text++));
}
void appendU32(std::vector<std::uint8_t>& bytes, std::uint32_t value) {
    bytes.push_back(static_cast<std::uint8_t>(value));
    bytes.push_back(static_cast<std::uint8_t>(value >> 8U));
    bytes.push_back(static_cast<std::uint8_t>(value >> 16U));
    bytes.push_back(static_cast<std::uint8_t>(value >> 24U));
}

int scriptCreated=0;
int scriptUpdated=0;
int scriptDestroyed=0;
struct MoveScript final : ScriptBehaviour {
    void onCreate(GameObject&) override { ++scriptCreated; }
    void onUpdate(GameObject& object, float dt) override {
        ++scriptUpdated;
        object.transform().setPosition(object.transform().position()+Vec3{dt,0,0});
    }
    void onDestroy(GameObject&) override { ++scriptDestroyed; }
};
}

int main() {
    // GLB 2.0 header and JSON chunk validation.
    std::vector<std::uint8_t> glb;
    appendU32(glb,0x46546C67U); appendU32(glb,2); appendU32(glb,24);
    appendU32(glb,4); appendU32(glb,0x4E4F534AU);
    glb.insert(glb.end(),{'{','}',' ',' '});
    GlbDocument document;
    assert(GlbDocument::parse(glb,document));
    assert(document.json=="{}");
    glb[4]=1;
    assert(!GlbDocument::parse(glb,document));

    // Bone hierarchy, inverse-bind palette, weighted skinning and morph targets.
    Skeleton skeleton;
    skeleton.bones.push_back({"root",-1,{1,0,0},{},{1,1,1},Mat4::identity()});
    skeleton.bones.push_back({"child",0,{0,2,0},{},{1,1,1},Mat4::identity()});
    std::vector<Mat4> palette;
    assert(skeleton.buildPalette(palette));
    const Vec3 childOrigin=transformPoint(palette[1],{});
    assert(std::abs(childOrigin.x-1.0f)<0.001f);
    assert(std::abs(childOrigin.y-2.0f)<0.001f);

    std::vector<MeshVertex> vertices{{{0,0,0},{0,1,0},{0,0}}};
    MorphTarget morph;
    morph.positionDeltas.push_back({0,0,1});
    morph.normalDeltas.push_back({0,0,0});
    assert(applyMorphTargets(vertices,{morph},{0.5f}));
    assert(std::abs(vertices[0].position.z-0.5f)<0.001f);
    SkinInfluence influence;
    influence.joints={0,0,0,0};
    influence.weights={1,0,0,0};
    assert(applySkinning(vertices,{influence},palette));
    std::vector<SkinInfluence> painted{influence};
    assert(paintSkinWeights(painted,{{0,1.0f}},1,0.8f));
    assert(painted[0].joints[1]==1);
    assert(std::abs(painted[0].weights[0]+painted[0].weights[1]-1.0f)<0.001f);
    assert(painted[0].weights[1]>0.4f);
    assert(std::abs(vertices[0].position.x-1.0f)<0.001f);

    Skeleton animated;
    animated.bones.push_back({"root",-1,{},{},{1,1,1},Mat4::identity()});
    AnimationClip clip;
    clip.duration=1.0f;
    AnimationTrack track;
    track.bone=0;
    track.path=AnimationPath::Translation;
    track.keys={{0,{0,0,0}},{1,{10,0,0}}};
    clip.tracks.push_back(track);
    AnimationPlayer player;
    player.play(&clip,false);
    player.update(0.5f,animated);
    assert(std::abs(animated.bones[0].translation.x-5.0f)<0.001f);

    AnimationClip secondClip;
    secondClip.duration=1.0f;
    AnimationTrack secondTrack;
    secondTrack.bone=0;
    secondTrack.path=AnimationPath::Translation;
    secondTrack.keys={{0,{20,0,0}},{1,{20,0,0}}};
    secondClip.tracks.push_back(secondTrack);
    AnimationMixer animationMixer;
    animationMixer.setBasePose(animated);
    animationMixer.play(&clip,false);
    Skeleton mixedPose;
    animationMixer.update(0.5f,mixedPose);
    assert(std::abs(mixedPose.bones[0].translation.x-5.0f)<0.001f);
    animationMixer.crossFade(&secondClip,1.0f,true);
    animationMixer.update(0.5f,mixedPose);
    assert(animationMixer.blending());
    assert(std::abs(mixedPose.bones[0].translation.x-15.0f)<0.01f);
    animationMixer.update(0.5f,mixedPose);
    assert(!animationMixer.blending());
    assert(std::abs(mixedPose.bones[0].translation.x-20.0f)<0.001f);

    // Texture sampling and Cook-Torrance BRDF.
    Texture2D texture;
    texture.width=2; texture.height=1;
    texture.rgba8={255,0,0,255,0,255,0,255};
    assert(texture.valid());
    const Color texel=texture.sample(0.0f,0.5f);
    assert(texel.r>0.99f && texel.g<0.01f);
    PbrMaterial material;
    material.baseColor={0.8f,0.5f,0.2f};
    material.metallic=0.25f;
    material.roughness=0.4f;
    const Vec3 lighting=evaluateCookTorrance(material,{0,1,0},{0,1,0},{0,1,0},{2,2,2});
    assert(lighting.x>0.0f && std::isfinite(lighting.x));

    // Terrain sculpting and indexed mesh output.
    TerrainHeightfield terrain;
    assert(terrain.create(3,3,1.0f));
    assert(terrain.applyBrush(TerrainBrush::Raise,1,1,1,1));
    assert(std::abs(terrain.heightAt(1,1)-1.0f)<0.001f);
    assert(terrain.applyBrush(TerrainBrush::Raise,0,0,2.5f,0.5f));
    assert(terrain.heightAt(0,0)>0.0f && terrain.heightAt(2,0)>0.0f);
    const float raisedCorner=terrain.heightAt(0,0);
    assert(terrain.applyBrush(TerrainBrush::Lower,0,0,1,0.25f));
    assert(terrain.heightAt(0,0)<raisedCorner);
    assert(terrain.applyBrush(TerrainBrush::Flatten,1,1,2,1.0f,0.25f));
    assert(std::abs(terrain.heightAt(1,1)-0.25f)<0.001f);
    assert(terrain.applyBrush(TerrainBrush::Raise,1,1,1,1.0f));
    const float beforeSmooth=terrain.heightAt(1,1);
    assert(terrain.applyBrush(TerrainBrush::Smooth,1,1,2,1.0f));
    assert(terrain.heightAt(1,1)<beforeSmooth);
    const MeshData terrainMesh=terrain.buildMesh();
    assert(terrainMesh.vertices.size()==9 && terrainMesh.indices.size()==24);
    assert(!terrain.create(1,4));

    // Distance constraints and swept-AABB continuous collision query.
    PhysicsWorld physics;
    RigidBodyDesc bodyDesc;
    bodyDesc.useGravity=false;
    bodyDesc.position={0,0,0};
    const BodyHandle first=physics.createBody(bodyDesc);
    bodyDesc.position={4,0,0};
    const BodyHandle second=physics.createBody(bodyDesc);
    DistanceJoint joint{first,second,2.0f,0.8f,0.0f};
    ConstraintSolver constraints;
    const JointHandle jointHandle=constraints.addDistanceJoint(joint);
    assert(jointHandle && constraints.size()==1);
    assert(constraints.solve(physics,1.0f/60.0f,8));
    assert(length(physics.body(second)->position-physics.body(first)->position)<2.01f);
    assert(constraints.remove(jointHandle) && constraints.size()==0);
    const SweepHit hit=sweepAabb({{-0.5f,-0.5f,-0.5f},{0.5f,0.5f,0.5f}},
                                  {10,0,0},{{4.5f,-0.5f,-0.5f},{5.5f,0.5f,0.5f}});
    assert(hit.hit && std::abs(hit.fraction-0.4f)<0.001f && hit.normal.x<0.0f);

    // Editor command history restores transforms and supports redo.
    Scene scene;
    GameObject& object=scene.createObject("History object");
    EditorHistory history(scene);
    assert(history.setTransform(object.entity(),{{3,0,0},{0,45,0},{2,2,2}}));
    assert(object.transform().position().x==3.0f);
    assert(history.undo());
    assert(object.transform().position().x==0.0f);
    assert(history.redo());
    assert(object.transform().position().x==3.0f);

    // Native behaviour lifecycle and scene ownership checks.
    ScriptRuntime scripts;
    auto script=std::make_unique<MoveScript>();
    assert(scripts.attach(scene,object.entity(),std::move(script)));
    scripts.update(scene,0.25f);
    assert(scriptCreated==1 && scriptUpdated==1);
    assert(std::abs(object.transform().position().x-3.25f)<0.001f);
    assert(scripts.detach(scene,object.entity()));
    assert(scriptDestroyed==1);

    // Bounded bytecode VM can run a gameplay transform script.
    GameObject& vmObject=scene.createObject("VM object");
    ScriptProgram program;
    program.name="Translate object";
    program.instructions={
        {ScriptOpcode::LoadImmediate,0,0,0,1.5f,-1},
        {ScriptOpcode::LoadImmediate,1,0,0,0.0f,-1},
        {ScriptOpcode::LoadImmediate,2,0,0,0.0f,-1},
        {ScriptOpcode::Translate,0,1,2,0.0f,-1},
        {ScriptOpcode::Halt,0,0,0,0.0f,-1}
    };
    ScriptInstance instance;
    ScriptVm vm;
    assert(vm.execute(program,instance,vmObject,1.0f/60.0f));
    assert(instance.finished);
    assert(std::abs(vmObject.transform().position().x-1.5f)<0.001f);

    // Multiple entity-attached scripts and event-triggered gameplay scripts.
    GameObject& scriptedA = scene.createObject("Scripted A");
    GameObject& scriptedB = scene.createObject("Scripted B");
    ScriptProgram moveA;
    moveA.name = "Move A";
    moveA.instructions = {
        {ScriptOpcode::LoadImmediate,0,0,0,2.0f,-1},
        {ScriptOpcode::LoadImmediate,1,0,0,0.0f,-1},
        {ScriptOpcode::LoadImmediate,2,0,0,0.0f,-1},
        {ScriptOpcode::Translate,0,1,2,0.0f,-1},
        {ScriptOpcode::Halt,0,0,0,0.0f,-1}
    };
    ScriptProgram moveB;
    moveB.name = "Move B";
    moveB.instructions = {
        {ScriptOpcode::LoadImmediate,0,0,0,0.0f,-1},
        {ScriptOpcode::LoadImmediate,1,0,0,3.0f,-1},
        {ScriptOpcode::LoadImmediate,2,0,0,0.0f,-1},
        {ScriptOpcode::Translate,0,1,2,0.0f,-1},
        {ScriptOpcode::Halt,0,0,0,0.0f,-1}
    };
    GameplayScriptSystem gameplayScripts;
    assert(gameplayScripts.attach(scene, scriptedA.entity(), moveA));
    assert(gameplayScripts.attach(scene, scriptedB.entity(), moveB));
    ScriptProgram onStart;
    onStart.name = "On Start";
    onStart.instructions = {
        {ScriptOpcode::LoadImmediate,0,0,0,0.0f,-1},
        {ScriptOpcode::LoadImmediate,1,0,0,0.0f,-1},
        {ScriptOpcode::LoadImmediate,2,0,0,1.0f,-1},
        {ScriptOpcode::Translate,0,1,2,0.0f,-1},
        {ScriptOpcode::Halt,0,0,0,0.0f,-1}
    };
    assert(gameplayScripts.bindEvent(scene, scriptedA.entity(), "start", onStart));
    ScriptProgram onInteract;
    onInteract.name = "On Interact";
    onInteract.instructions = {
        {ScriptOpcode::LoadImmediate,0,0,0,0.0f,-1},
        {ScriptOpcode::LoadImmediate,1,0,0,0.0f,-1},
        {ScriptOpcode::LoadImmediate,2,0,0,4.0f,-1},
        {ScriptOpcode::Translate,0,1,2,0.0f,-1},
        {ScriptOpcode::Halt,0,0,0,0.0f,-1}
    };
    assert(gameplayScripts.bindEvent(scene, scriptedB.entity(), "interact", onInteract));
    ScriptProgram onUpdate;
    onUpdate.name = "On Update";
    onUpdate.instructions = {
        {ScriptOpcode::LoadImmediate,0,0,0,0.5f,-1},
        {ScriptOpcode::LoadImmediate,1,0,0,0.0f,-1},
        {ScriptOpcode::LoadImmediate,2,0,0,0.0f,-1},
        {ScriptOpcode::Translate,0,1,2,0.0f,-1},
        {ScriptOpcode::Halt,0,0,0,0.0f,-1}
    };
    assert(gameplayScripts.bindEvent(scene, scriptedB.entity(), "update", onUpdate));
    assert(gameplayScripts.size() == 2);
    gameplayScripts.update(scene, 1.0f / 60.0f);
    assert(std::abs(scriptedA.transform().position().z - 1.0f) < 0.001f);
    assert(std::abs(scriptedA.transform().position().x - 2.0f) < 0.001f);
    assert(std::abs(scriptedB.transform().position().y - 3.0f) < 0.001f);
    assert(std::abs(scriptedB.transform().position().x - 0.5f) < 0.001f);
    gameplayScripts.update(scene, 1.0f / 60.0f);
    assert(std::abs(scriptedB.transform().position().x - 1.0f) < 0.001f);
    assert(gameplayScripts.dispatchEvent(scene, "interact"));
    assert(std::abs(scriptedB.transform().position().z - 4.0f) < 0.001f);
    assert(!gameplayScripts.dispatchEvent(scene, "missing_event"));
    assert(gameplayScripts.detach(scene, scriptedA.entity()));
    assert(gameplayScripts.size() == 1);
    gameplayScripts.clear();
    assert(gameplayScripts.size() == 0);

    // Physics contacts dispatch entity-local collision enter and exit events.
    GameObject& colliderA = scene.createObject("Collision A");
    GameObject& colliderB = scene.createObject("Collision B");
    PhysicsWorld eventPhysics;
    RigidBodyDesc eventBody;
    eventBody.useGravity = false;
    eventBody.mass = 0.0f;
    eventBody.position = {0.0f, 0.0f, 0.0f};
    const BodyHandle eventBodyA = eventPhysics.createBody(eventBody);
    eventBody.mass = 1.0f;
    eventBody.position = {0.5f, 0.0f, 0.0f};
    const BodyHandle eventBodyB = eventPhysics.createBody(eventBody);
    scene.registry().emplace<PhysicsBodyComponent>(
        colliderA.entity(), PhysicsBodyComponent{eventBodyA, false});
    scene.registry().emplace<PhysicsBodyComponent>(
        colliderB.entity(), PhysicsBodyComponent{eventBodyB, false});
    GameplayScriptSystem collisionScripts;
    ScriptProgram collisionEnter;
    collisionEnter.name = "Collision enter";
    collisionEnter.instructions = {
        {ScriptOpcode::LoadImmediate,0,0,0,0.0f,-1},
        {ScriptOpcode::LoadImmediate,1,0,0,0.0f,-1},
        {ScriptOpcode::LoadImmediate,2,0,0,1.0f,-1},
        {ScriptOpcode::Translate,0,1,2,0.0f,-1},
        {ScriptOpcode::Halt,0,0,0,0.0f,-1}
    };
    ScriptProgram collisionExit = collisionEnter;
    collisionExit.name = "Collision exit";
    collisionExit.instructions[2].immediate = 2.0f;
    assert(collisionScripts.bindEvent(scene, colliderA.entity(),
                                      "collision_enter", collisionEnter));
    assert(collisionScripts.bindEvent(scene, colliderB.entity(),
                                      "collision_enter", collisionEnter));
    assert(collisionScripts.bindEvent(scene, colliderA.entity(),
                                      "collision_exit", collisionExit));
    assert(collisionScripts.bindEvent(scene, colliderB.entity(),
                                      "collision_exit", collisionExit));
    eventPhysics.step(1.0f / 60.0f);
    assert(!eventPhysics.contacts().empty());
    collisionScripts.dispatchPhysicsEvents(scene, eventPhysics, 1.0f / 60.0f);
    assert(std::abs(colliderA.transform().position().z - 1.0f) < 0.001f);
    assert(std::abs(colliderB.transform().position().z - 1.0f) < 0.001f);
    eventPhysics.body(eventBodyB)->position = {5.0f, 0.0f, 0.0f};
    eventPhysics.step(1.0f / 60.0f);
    assert(eventPhysics.contacts().empty());
    collisionScripts.dispatchPhysicsEvents(scene, eventPhysics, 1.0f / 60.0f);
    assert(std::abs(colliderA.transform().position().z - 3.0f) < 0.001f);
    assert(std::abs(colliderB.transform().position().z - 3.0f) < 0.001f);
    collisionScripts.clear();

    // WAV PCM16 decoding into the runtime audio clip format.
    std::vector<std::uint8_t> wav;
    appendText(wav,"RIFF"); appendU32(wav,40); appendText(wav,"WAVE");
    appendText(wav,"fmt "); appendU32(wav,16);
    appendU16(wav,1); appendU16(wav,1); appendU32(wav,8000);
    appendU32(wav,16000); appendU16(wav,2); appendU16(wav,16);
    appendText(wav,"data"); appendU32(wav,4);
    appendU16(wav,16384); appendU16(wav,static_cast<std::uint16_t>(-16384));
    const std::string wavPath="/tmp/meshy_engine_test.wav";
    { std::ofstream file(wavPath,std::ios::binary);
      file.write(reinterpret_cast<const char*>(wav.data()),
                 static_cast<std::streamsize>(wav.size())); }
    AudioClip decodedWav;
    std::string wavError;
    assert(AudioClip::loadWavFile(wavPath,decodedWav,&wavError));
    assert(decodedWav.valid() && decodedWav.channels==1 &&
           decodedWav.sampleRate==8000 && decodedWav.samples.size()==2);
    assert(std::abs(decodedWav.samples[0]-0.5f)<0.001f);
    assert(std::abs(decodedWav.samples[1]+0.5f)<0.001f);
    std::remove(wavPath.c_str());

    ScriptProgram sourceProgram;
    std::string compileError;
    assert(ScriptCompiler::compile(
        "# Translate the selected object\ntranslate 0.5 1.0 -0.25\nwait 0.1\nhalt\n",
        sourceProgram, &compileError));
    assert(sourceProgram.valid());
    ScriptProgram invalidSource;
    assert(!ScriptCompiler::compile("teleport 1 2 3\n", invalidSource, &compileError));
    assert(!compileError.empty());

    ScriptProgram advancedProgram;
    assert(ScriptCompiler::compile(
        "set r0 1\nset r1 2\nadd r2 r0 r1\n"
        "if_less r0 r1 move_object\n"
        "set_position 90 90 90\njump finished\n"
        "move_object:\ntranslate_regs r2 r1 r0\n"
        "finished:\nhalt\n",
        advancedProgram, &compileError));
    GameObject& advancedObject = scene.createObject("Advanced script object");
    ScriptInstance advancedInstance;
    assert(vm.execute(advancedProgram, advancedInstance, advancedObject, 1.0f/60.0f));
    assert(advancedInstance.finished);
    assert(std::abs(advancedObject.transform().position().x - 3.0f) < 0.001f);
    assert(std::abs(advancedObject.transform().position().y - 2.0f) < 0.001f);
    assert(std::abs(advancedObject.transform().position().z - 1.0f) < 0.001f);
    ScriptProgram unknownLabel;
    assert(!ScriptCompiler::compile("jump nowhere\n", unknownLabel, &compileError));


    // Deterministic PCM mixing (mono to stereo).
    auto audio=std::make_shared<AudioClip>();
    audio->sampleRate=48000; audio->channels=1; audio->samples={0.5f,0.25f};
    AudioEngine mixer;
    const AudioVoice voice=mixer.play(audio,2.0f,false);
    assert(voice && mixer.activeVoices()==1);
    float output[4]{};
    mixer.mix(output,2,48000);
    assert(std::abs(output[0]-1.0f)<0.001f);
    assert(std::abs(output[1]-1.0f)<0.001f);
    assert(std::abs(output[2]-0.5f)<0.001f);
    assert(mixer.activeVoices()==0);

    // CPU shadow-depth storage with 3x3 percentage-closer filtering.
    ShadowMap shadow;
    assert(shadow.create(4,4));
    shadow.clear();
    assert(shadow.write(1,1,0.2f));
    const float visibility=shadow.visibility(1.0f/3.0f,1.0f/3.0f,0.8f);
    assert(visibility>0.0f && visibility<1.0f);
    assert(shadow.visibility(-1.0f,0.5f,0.8f)==1.0f);
    return 0;
}
