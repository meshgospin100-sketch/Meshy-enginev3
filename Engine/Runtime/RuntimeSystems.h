#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include <unordered_map>
#include <unordered_set>

#include "Engine/Math/Math.h"
#include "Engine/Physics/PhysicsWorld.h"
#include "Engine/Renderer/Mesh.h"
#include "Engine/Scene/Scene.h"

namespace meshy {

// GLB 2.0 container reader. It validates the header and extracts JSON/BIN chunks;
// semantic glTF accessor decoding is layered on top of this boundary.
struct GlbDocument {
    std::string json;
    std::vector<std::uint8_t> binary;
    static bool parse(const std::vector<std::uint8_t>& bytes, GlbDocument& out,
                      std::string* error = nullptr);
    static bool loadFile(const std::string& path, GlbDocument& out,
                         std::string* error = nullptr);
};

struct Bone {
    std::string name;
    std::int32_t parent = -1;
    Vec3 translation{};
    Vec3 rotation{};
    Vec3 scale{1.0f, 1.0f, 1.0f};
    Mat4 inverseBind = Mat4::identity();
};

class Skeleton {
public:
    std::vector<Bone> bones;
    bool valid(std::string* error = nullptr) const;
    bool buildPalette(std::vector<Mat4>& palette, std::string* error = nullptr) const;
};

struct SkinInfluence {
    std::array<std::uint16_t, 4> joints{{0, 0, 0, 0}};
    std::array<float, 4> weights{{1.0f, 0.0f, 0.0f, 0.0f}};
};

struct MorphTarget {
    std::vector<Vec3> positionDeltas;
    std::vector<Vec3> normalDeltas;
};

struct WeightPaintSample {
    std::uint32_t vertex = 0;
    float falloff = 1.0f;
};

enum class WeightPaintMode { Replace, Add, Subtract };

bool paintSkinWeights(std::vector<SkinInfluence>& influences,
                      const std::vector<WeightPaintSample>& samples,
                      std::uint16_t joint, float strength,
                      WeightPaintMode mode = WeightPaintMode::Replace,
                      bool normalizeWeights = true,
                      std::string* error = nullptr);

bool applyMorphTargets(std::vector<MeshVertex>& vertices,
                       const std::vector<MorphTarget>& targets,
                       const std::vector<float>& weights,
                       std::string* error = nullptr);
bool applySkinning(std::vector<MeshVertex>& vertices,
                   const std::vector<SkinInfluence>& influences,
                   const std::vector<Mat4>& palette,
                   std::string* error = nullptr);

enum class AnimationPath { Translation, Rotation, Scale };

struct AnimationKey {
    float time = 0.0f;
    Vec3 value{};
};

struct AnimationTrack {
    std::size_t bone = 0;
    AnimationPath path = AnimationPath::Translation;
    bool step = false;
    std::vector<AnimationKey> keys;
};

struct AnimationClip {
    std::string name;
    float duration = 0.0f;
    std::vector<AnimationTrack> tracks;
};

class AnimationPlayer {
public:
    void play(const AnimationClip* clip, bool loop = true);
    void stop();
    void update(float deltaSeconds, Skeleton& skeleton);
    float time() const { return time_; }
    bool playing() const { return clip_ != nullptr; }
private:
    const AnimationClip* clip_ = nullptr;
    float time_ = 0.0f;
    bool loop_ = true;
};

// Two-clip animation mixer. Both clips are sampled against the same rest pose;
// cross-fades therefore do not accumulate transforms across frames.
class AnimationMixer {
public:
    void setBasePose(const Skeleton& skeleton);
    void play(const AnimationClip* clip, bool loop = true);
    void crossFade(const AnimationClip* clip, float durationSeconds, bool loop = true);
    void stop();
    void update(float deltaSeconds, Skeleton& output);
    bool playing() const { return current_.clip != nullptr; }
    bool blending() const { return next_.clip != nullptr; }
    float blendWeight() const { return fadeDuration_ > 0.0f
        ? std::clamp(fadeElapsed_ / fadeDuration_, 0.0f, 1.0f) : 1.0f; }
private:
    struct Playback { const AnimationClip* clip = nullptr; float time = 0.0f; bool loop = true; };
    Skeleton basePose_;
    Playback current_;
    Playback next_;
    float fadeElapsed_ = 0.0f;
    float fadeDuration_ = 0.0f;
    bool hasBasePose_ = false;
};


struct Texture2D {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> rgba8;
    bool valid() const;
    Color sample(float u, float v) const;
};

struct PbrMaterial {
    Vec3 baseColor{1.0f, 1.0f, 1.0f};
    float metallic = 0.0f;
    float roughness = 1.0f;
    Vec3 emissive{};
    float alpha = 1.0f;
    std::shared_ptr<Texture2D> baseColorTexture;
    std::shared_ptr<Texture2D> metallicRoughnessTexture;
};

Vec3 evaluateCookTorrance(const PbrMaterial& material, Vec3 normal,
                          Vec3 viewDirection, Vec3 lightDirection,
                          Vec3 lightRadiance);

enum class TerrainBrush { Raise, Lower, Smooth, Flatten };

class TerrainHeightfield {
public:
    bool create(std::uint32_t width, std::uint32_t height,
                float cellSize = 1.0f);
    bool applyBrush(TerrainBrush brush, float centerX, float centerZ,
                    float radius, float strength, float flattenHeight = 0.0f);
    MeshData buildMesh() const;
    float heightAt(std::uint32_t x, std::uint32_t z) const;
    bool setHeight(std::uint32_t x, std::uint32_t z, float value);
    float cellSize() const { return cellSize_; }
    std::uint32_t width() const { return width_; }
    std::uint32_t height() const { return height_; }
private:
    std::uint32_t width_ = 0;
    std::uint32_t height_ = 0;
    float cellSize_ = 1.0f;
    std::vector<float> heights_;
};

struct DistanceJoint {
    BodyHandle first{};
    BodyHandle second{};
    float restLength = 1.0f;
    float stiffness = 0.8f;
    float damping = 0.1f;
};

bool solveDistanceJoint(PhysicsWorld& world, const DistanceJoint& joint,
                        float deltaSeconds);

struct JointHandle {
    std::uint32_t id = 0;
    explicit operator bool() const { return id != 0; }
};

class ConstraintSolver {
public:
    JointHandle addDistanceJoint(const DistanceJoint& joint);
    bool remove(JointHandle handle);
    bool solve(PhysicsWorld& world, float deltaSeconds,
               std::uint32_t iterations = 8);
    std::size_t size() const { return joints_.size(); }
private:
    struct Entry { JointHandle handle{}; DistanceJoint joint{}; };
    std::uint32_t nextId_ = 1;
    std::vector<Entry> joints_;
};

struct SweepHit {
    bool hit = false;
    float fraction = 1.0f;
    Vec3 normal{};
};

SweepHit sweepAabb(const Aabb& moving, Vec3 displacement,
                   const Aabb& target);

struct TransformState {
    Vec3 position{};
    Vec3 rotation{};
    Vec3 scale{1.0f, 1.0f, 1.0f};
};

class EditorHistory {
public:
    explicit EditorHistory(Scene& scene) : scene_(scene) {}
    bool setTransform(Entity entity, const TransformState& state);
    bool undo();
    bool redo();
    void clear();
    std::size_t undoCount() const { return undo_.size(); }
    std::size_t redoCount() const { return redo_.size(); }
private:
    struct Command { Entity entity{}; TransformState before{}; TransformState after{}; };
    bool apply(const Command& command, const TransformState& state);
    Scene& scene_;
    std::vector<Command> undo_;
    std::vector<Command> redo_;
};

class ScriptBehaviour {
public:
    virtual ~ScriptBehaviour() = default;
    virtual void onCreate(GameObject&) {}
    virtual void onUpdate(GameObject&, float) {}
    virtual void onDestroy(GameObject&) {}
};

class ScriptRuntime {
public:
    bool attach(Scene& scene, Entity entity, std::unique_ptr<ScriptBehaviour> script);
    bool detach(Scene& scene, Entity entity);
    void update(Scene& scene, float deltaSeconds);
    void clear(Scene& scene);
    std::size_t size() const { return entries_.size(); }
private:
    struct Entry { Entity entity{}; std::unique_ptr<ScriptBehaviour> script; };
    std::vector<Entry> entries_;
};

enum class ScriptOpcode {
    Nop, Halt, LoadImmediate, MoveRegister, Add, Multiply, Sine,
    SetPosition, Translate, SetRotation, SetScale,
    Jump, JumpIfLess, Wait
};

struct ScriptInstruction {
    ScriptOpcode opcode = ScriptOpcode::Nop;
    std::uint8_t a = 0;
    std::uint8_t b = 0;
    std::uint8_t c = 0;
    float immediate = 0.0f;
    std::int32_t target = -1;
};

struct ScriptProgram {
    std::string name;
    std::string source;
    std::vector<ScriptInstruction> instructions;
    bool valid(std::string* error = nullptr) const;
};

class ScriptCompiler {
public:
    static bool compile(const std::string& source, ScriptProgram& destination,
                        std::string* error = nullptr);
};

struct ScriptInstance {
    std::array<float, 16> registers{};
    std::size_t programCounter = 0;
    float waitSeconds = 0.0f;
    bool finished = false;
};

class ScriptVm {
public:
    bool execute(const ScriptProgram& program, ScriptInstance& instance,
                 GameObject& object, float deltaSeconds,
                 std::uint32_t instructionBudget = 256,
                 std::string* error = nullptr) const;
};

class GameplayScriptSystem {
public:
    bool restoreFromScene(Scene& scene, std::string* error = nullptr);
    bool attach(Scene& scene, Entity entity, ScriptProgram updateProgram,
                std::string* error = nullptr);
    bool bindEvent(Scene& scene, Entity entity, const std::string& eventName,
                   ScriptProgram program, std::string* error = nullptr);
    bool detach(Scene& scene, Entity entity);
    void update(Scene& scene, float deltaSeconds);
    bool dispatchEvent(Scene& scene, const std::string& eventName,
                       float deltaSeconds = 0.0f,
                       std::string* error = nullptr);
    bool dispatchEventForEntity(Scene& scene, Entity entity,
                                const std::string& eventName,
                                float deltaSeconds = 0.0f,
                                std::string* error = nullptr);
    void dispatchPhysicsEvents(Scene& scene, const PhysicsWorld& physics,
                               float deltaSeconds = 0.0f);
    void clear();
    std::size_t size() const { return entries_.size(); }
private:
    struct ContactPairKey {
        std::uint64_t first = 0;
        std::uint64_t second = 0;
        bool operator==(const ContactPairKey& other) const {
            return first == other.first && second == other.second;
        }
    };
    struct ContactPairHash {
        std::size_t operator()(const ContactPairKey& key) const {
            const std::uint64_t mixed = key.first ^
                (key.second + 0x9e3779b97f4a7c15ULL +
                 (key.first << 6U) + (key.first >> 2U));
            return static_cast<std::size_t>(mixed);
        }
    };
    std::unordered_set<ContactPairKey, ContactPairHash> previousContacts_;
    struct EventEntry {
        ScriptProgram program;
        ScriptInstance instance;
        bool pending = false;
    };
    struct Entry {
        Entity entity{};
        ScriptProgram updateProgram;
        ScriptInstance updateInstance;
        bool started = false;
        std::unordered_map<std::string, EventEntry> events;
    };
    ScriptVm vm_;
    std::unordered_map<Entity, Entry, EntityHash> entries_;
};

struct AudioClip {
    std::uint32_t sampleRate = 0;
    std::uint32_t channels = 0;
    std::vector<float> samples;
    bool valid() const;
    static bool loadWavFile(const std::string& path, AudioClip& destination,
                            std::string* error = nullptr);
};

struct AudioVoice {
    std::uint32_t id = 0;
    explicit operator bool() const { return id != 0; }
};

class AudioEngine {
public:
    AudioVoice play(std::shared_ptr<const AudioClip> clip, float gain = 1.0f,
                    bool looping = false);
    bool stop(AudioVoice voice);
    void mix(float* interleavedStereo, std::size_t frames,
             std::uint32_t outputSampleRate);
    std::size_t activeVoices() const;
private:
    struct Voice {
        AudioVoice handle{};
        std::shared_ptr<const AudioClip> clip;
        double cursor = 0.0;
        float gain = 1.0f;
        bool looping = false;
    };
    std::uint32_t nextId_ = 1;
    mutable std::mutex mutex_;
    std::vector<Voice> voices_;
};

struct DirectionalLight {
    Vec3 direction{0.0f, -1.0f, 0.0f};
    Vec3 color{1.0f, 1.0f, 1.0f};
    float intensity = 1.0f;
};

class ShadowMap {
public:
    bool create(std::uint32_t width, std::uint32_t height);
    void clear(float depth = 1.0f);
    bool write(std::uint32_t x, std::uint32_t y, float depth);
    float visibility(float u, float v, float receiverDepth,
                     float bias = 0.001f) const;
    std::uint32_t width() const { return width_; }
    std::uint32_t height() const { return height_; }
private:
    std::uint32_t width_ = 0;
    std::uint32_t height_ = 0;
    std::vector<float> depth_;
};

} // namespace meshy
