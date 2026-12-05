#include "Engine/Runtime/RuntimeSystems.h"
#include "Engine/ECS/Component.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <sstream>
#include <limits>
#include <utility>

namespace meshy {
namespace {

bool setError(std::string* error, const std::string& message) {
    if (error) *error = message;
    return false;
}

std::uint32_t readU32(const std::uint8_t* p) {
    return static_cast<std::uint32_t>(p[0]) |
           (static_cast<std::uint32_t>(p[1]) << 8U) |
           (static_cast<std::uint32_t>(p[2]) << 16U) |
           (static_cast<std::uint32_t>(p[3]) << 24U);
}

bool finite(Vec3 v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

Vec3 mix(Vec3 a, Vec3 b, float t) { return a * (1.0f - t) + b * t; }
float saturate(float v) { return std::clamp(v, 0.0f, 1.0f); }

Vec3 transformDirection(const Mat4& m, Vec3 v) {
    return {
        m.at(0,0)*v.x + m.at(0,1)*v.y + m.at(0,2)*v.z,
        m.at(1,0)*v.x + m.at(1,1)*v.y + m.at(1,2)*v.z,
        m.at(2,0)*v.x + m.at(2,1)*v.y + m.at(2,2)*v.z
    };
}


namespace {
Vec3 sampleAnimationTrack(const AnimationTrack& track, float time) {
    const auto& keys = track.keys;
    if (keys.empty()) return {};
    if (time <= keys.front().time) return keys.front().value;
    if (time >= keys.back().time) return keys.back().value;
    for (std::size_t i = 0; i + 1 < keys.size(); ++i) {
        if (time < keys[i].time || time > keys[i + 1].time) continue;
        if (track.step || keys[i + 1].time <= keys[i].time) return keys[i].value;
        const float t = saturate((time - keys[i].time) /
                                 (keys[i + 1].time - keys[i].time));
        if (track.path != AnimationPath::Rotation)
            return mix(keys[i].value, keys[i + 1].value, t);
        Vec3 delta = keys[i + 1].value - keys[i].value;
        const auto shortest = [](float angle) {
            while (angle > 180.0f) angle -= 360.0f;
            while (angle < -180.0f) angle += 360.0f;
            return angle;
        };
        delta = {shortest(delta.x), shortest(delta.y), shortest(delta.z)};
        return keys[i].value + delta * t;
    }
    return keys.back().value;
}

template <typename PlaybackType>
void advancePlayback(PlaybackType& playback, float deltaSeconds) {
    if (!playback.clip || playback.clip->duration <= 0.0f) {
        playback.clip = nullptr;
        playback.time = 0.0f;
        return;
    }
    playback.time += deltaSeconds;
    if (playback.loop) playback.time = std::fmod(playback.time, playback.clip->duration);
    else playback.time = std::min(playback.time, playback.clip->duration);
}

template <typename PlaybackType>
void evaluatePlayback(const PlaybackType& playback,
                      const Skeleton& base, Skeleton& pose) {
    pose = base;
    if (!playback.clip) return;
    for (const AnimationTrack& track : playback.clip->tracks) {
        if (track.bone >= pose.bones.size() || track.keys.empty()) continue;
        const Vec3 value = sampleAnimationTrack(track, playback.time);
        Bone& bone = pose.bones[track.bone];
        if (track.path == AnimationPath::Translation) bone.translation = value;
        else if (track.path == AnimationPath::Rotation) bone.rotation = value;
        else bone.scale = value;
    }
}

void blendPoses(const Skeleton& from, const Skeleton& to, float weight,
                Skeleton& output) {
    output = from;
    const float t = saturate(weight);
    for (std::size_t i = 0; i < output.bones.size() && i < to.bones.size(); ++i) {
        Bone& result = output.bones[i];
        const Bone& target = to.bones[i];
        result.translation = mix(result.translation, target.translation, t);
        result.scale = mix(result.scale, target.scale, t);
        Vec3 delta = target.rotation - result.rotation;
        const auto shortest = [](float angle) {
            while (angle > 180.0f) angle -= 360.0f;
            while (angle < -180.0f) angle += 360.0f;
            return angle;
        };
        delta = {shortest(delta.x), shortest(delta.y), shortest(delta.z)};
        result.rotation += delta * t;
    }
}
} // namespace

} // namespace

bool GlbDocument::parse(const std::vector<std::uint8_t>& bytes, GlbDocument& out,
                       std::string* error) {
    constexpr std::uint32_t kMagic = 0x46546C67U;
    constexpr std::uint32_t kJson = 0x4E4F534AU;
    constexpr std::uint32_t kBin = 0x004E4942U;
    if (bytes.size() < 20 || readU32(bytes.data()) != kMagic)
        return setError(error, "Invalid GLB magic or truncated header");
    if (readU32(bytes.data() + 4) != 2)
        return setError(error, "Only GLB version 2 is supported");
    if (readU32(bytes.data() + 8) != bytes.size())
        return setError(error, "GLB declared length does not match file size");

    GlbDocument parsed;
    std::size_t offset = 12;
    bool sawJson = false;
    bool sawBinary = false;
    while (offset < bytes.size()) {
        if (bytes.size() - offset < 8)
            return setError(error, "Truncated GLB chunk header");
        const std::uint32_t length = readU32(bytes.data() + offset);
        const std::uint32_t type = readU32(bytes.data() + offset + 4);
        offset += 8;
        if (length > bytes.size() - offset)
            return setError(error, "GLB chunk extends beyond the file");
        if (type == kJson) {
            if (sawJson || offset != 20)
                return setError(error, "GLB must contain exactly one first JSON chunk");
            parsed.json.assign(reinterpret_cast<const char*>(bytes.data() + offset), length);
            while (!parsed.json.empty() &&
                   (parsed.json.back() == '\0' || parsed.json.back() == ' ' ||
                    parsed.json.back() == '\n' || parsed.json.back() == '\r' ||
                    parsed.json.back() == '\t')) parsed.json.pop_back();
            sawJson = true;
        } else if (type == kBin) {
            if (sawBinary || !sawJson)
                return setError(error, "Invalid or duplicate GLB binary chunk");
            parsed.binary.assign(bytes.begin() + static_cast<std::ptrdiff_t>(offset),
                                 bytes.begin() + static_cast<std::ptrdiff_t>(offset + length));
            sawBinary = true;
        } else if (!sawJson) {
            return setError(error, "The first GLB chunk must be JSON");
        }
        offset += length;
    }
    if (!sawJson || parsed.json.empty())
        return setError(error, "GLB JSON chunk is missing or empty");
    out = std::move(parsed);
    if (error) error->clear();
    return true;
}

bool GlbDocument::loadFile(const std::string& path, GlbDocument& out,
                           std::string* error) {
    std::ifstream input(path, std::ios::binary);
    if (!input) return setError(error, "Could not open GLB file: " + path);
    std::vector<std::uint8_t> bytes(
        (std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    if (input.bad()) return setError(error, "I/O error while reading GLB file");
    return parse(bytes, out, error);
}

bool Skeleton::valid(std::string* error) const {
    const std::size_t count = bones.size();
    std::vector<unsigned char> state(count, 0);
    const auto visit = [&](const auto& self, std::size_t index) -> bool {
        if (state[index] == 1) return false;
        if (state[index] == 2) return true;
        state[index] = 1;
        const Bone& bone = bones[index];
        if (bone.parent < -1 || bone.parent >= static_cast<std::int32_t>(count) ||
            bone.parent == static_cast<std::int32_t>(index) ||
            !finite(bone.translation) || !finite(bone.rotation) ||
            !finite(bone.scale)) return false;
        if (bone.parent >= 0 &&
            !self(self, static_cast<std::size_t>(bone.parent))) return false;
        state[index] = 2;
        return true;
    };
    for (std::size_t i = 0; i < count; ++i) {
        if (!visit(visit, i)) return setError(error, "Skeleton contains an invalid parent or cycle");
    }
    if (error) error->clear();
    return true;
}

bool Skeleton::buildPalette(std::vector<Mat4>& palette, std::string* error) const {
    if (!valid(error)) return false;
    std::vector<Mat4> globals(bones.size(), Mat4::identity());
    std::vector<unsigned char> built(bones.size(), 0);
    const auto build = [&](const auto& self, std::size_t index) -> void {
        if (built[index]) return;
        const Bone& bone = bones[index];
        const Mat4 local = compose(bone.translation, bone.rotation, bone.scale);
        if (bone.parent >= 0) {
            const std::size_t parent = static_cast<std::size_t>(bone.parent);
            self(self, parent);
            globals[index] = globals[parent] * local;
        } else {
            globals[index] = local;
        }
        built[index] = 1;
    };
    std::vector<Mat4> result(bones.size(), Mat4::identity());
    for (std::size_t i = 0; i < bones.size(); ++i) {
        build(build, i);
        result[i] = globals[i] * bones[i].inverseBind;
    }
    palette = std::move(result);
    if (error) error->clear();
    return true;
}

bool paintSkinWeights(std::vector<SkinInfluence>& influences,
                      const std::vector<WeightPaintSample>& samples,
                      std::uint16_t joint, float strength,
                      WeightPaintMode mode, bool normalizeWeights,
                      std::string* error) {
    if (!std::isfinite(strength) || strength < 0.0f || strength > 1.0f)
        return setError(error, "Weight-paint strength must be within [0, 1]");
    std::vector<SkinInfluence> result = influences;
    for (const WeightPaintSample& sample : samples) {
        if (sample.vertex >= result.size() || !std::isfinite(sample.falloff) ||
            sample.falloff < 0.0f || sample.falloff > 1.0f)
            return setError(error, "Weight-paint sample has an invalid vertex or falloff");
        SkinInfluence& influence = result[sample.vertex];
        std::size_t slot = 4;
        for (std::size_t i = 0; i < 4; ++i) {
            if (influence.joints[i] == joint) { slot = i; break; }
        }
        if (slot == 4) {
            for (std::size_t i = 0; i < 4; ++i) {
                if (influence.weights[i] <= 1.0e-8f) { slot = i; break; }
            }
        }
        if (slot == 4) {
            slot = static_cast<std::size_t>(
                std::min_element(influence.weights.begin(), influence.weights.end()) -
                influence.weights.begin());
        }
        influence.joints[slot] = joint;
        const float oldWeight = influence.weights[slot];
        const float amount = strength * sample.falloff;
        if (mode == WeightPaintMode::Replace)
            influence.weights[slot] = oldWeight + (strength - oldWeight) * sample.falloff;
        else if (mode == WeightPaintMode::Add)
            influence.weights[slot] = std::min(1.0f, oldWeight + amount);
        else
            influence.weights[slot] = std::max(0.0f, oldWeight - amount);

        if (normalizeWeights) {
            float total = 0.0f;
            for (float weight : influence.weights) {
                if (!std::isfinite(weight) || weight < 0.0f)
                    return setError(error, "Existing skin weights are invalid");
                total += weight;
            }
            if (total <= 1.0e-8f) {
                influence.weights = {{1.0f, 0.0f, 0.0f, 0.0f}};
                influence.joints[0] = joint;
            } else {
                for (float& weight : influence.weights) weight /= total;
            }
        }
    }
    influences = std::move(result);
    if (error) error->clear();
    return true;
}

bool applyMorphTargets(std::vector<MeshVertex>& vertices,
                       const std::vector<MorphTarget>& targets,
                       const std::vector<float>& weights, std::string* error) {
    if (targets.size() != weights.size())
        return setError(error, "Morph target and weight counts do not match");
    std::vector<MeshVertex> result = vertices;
    for (std::size_t t = 0; t < targets.size(); ++t) {
        const MorphTarget& target = targets[t];
        const float weight = weights[t];
        if (!std::isfinite(weight)) return setError(error, "Morph weight is not finite");
        if ((!target.positionDeltas.empty() && target.positionDeltas.size() != vertices.size()) ||
            (!target.normalDeltas.empty() && target.normalDeltas.size() != vertices.size()))
            return setError(error, "Morph delta count does not match vertex count");
        for (std::size_t i = 0; i < vertices.size(); ++i) {
            if (!target.positionDeltas.empty()) result[i].position += target.positionDeltas[i] * weight;
            if (!target.normalDeltas.empty()) result[i].normal += target.normalDeltas[i] * weight;
        }
    }
    for (MeshVertex& vertex : result) vertex.normal = normalized(vertex.normal);
    vertices = std::move(result);
    if (error) error->clear();
    return true;
}

bool applySkinning(std::vector<MeshVertex>& vertices,
                   const std::vector<SkinInfluence>& influences,
                   const std::vector<Mat4>& palette, std::string* error) {
    if (vertices.size() != influences.size())
        return setError(error, "Skin influence count does not match vertex count");
    std::vector<MeshVertex> result = vertices;
    for (std::size_t i = 0; i < vertices.size(); ++i) {
        Vec3 position{};
        Vec3 normal{};
        float totalWeight = 0.0f;
        for (std::size_t j = 0; j < 4; ++j) {
            const float weight = influences[i].weights[j];
            if (!std::isfinite(weight) || weight < 0.0f)
                return setError(error, "Skin contains an invalid vertex weight");
            if (weight <= 0.0f) continue;
            const std::size_t joint = influences[i].joints[j];
            if (joint >= palette.size())
                return setError(error, "Skin joint index exceeds the skeleton palette");
            position += transformPoint(palette[joint], vertices[i].position) * weight;
            normal += transformDirection(palette[joint], vertices[i].normal) * weight;
            totalWeight += weight;
        }
        if (totalWeight <= 1.0e-8f) {
            result[i] = vertices[i];
        } else {
            result[i].position = position / totalWeight;
            result[i].normal = normalized(normal / totalWeight);
        }
    }
    vertices = std::move(result);
    if (error) error->clear();
    return true;
}


void AnimationMixer::setBasePose(const Skeleton& skeleton) {
    basePose_ = skeleton;
    hasBasePose_ = true;
}

void AnimationMixer::play(const AnimationClip* clip, bool loop) {
    current_ = {clip, 0.0f, loop};
    next_ = {};
    fadeElapsed_ = fadeDuration_ = 0.0f;
}

void AnimationMixer::crossFade(const AnimationClip* clip, float durationSeconds, bool loop) {
    if (!clip || !std::isfinite(durationSeconds) || durationSeconds <= 0.0f ||
        !current_.clip) {
        play(clip, loop);
        return;
    }
    next_ = {clip, 0.0f, loop};
    fadeElapsed_ = 0.0f;
    fadeDuration_ = durationSeconds;
}

void AnimationMixer::stop() {
    current_ = {};
    next_ = {};
    fadeElapsed_ = fadeDuration_ = 0.0f;
}

void AnimationMixer::update(float deltaSeconds, Skeleton& output) {
    if (!hasBasePose_ || !std::isfinite(deltaSeconds) || deltaSeconds < 0.0f)
        return;
    advancePlayback(current_, deltaSeconds);
    advancePlayback(next_, deltaSeconds);
    Skeleton currentPose;
    evaluatePlayback(current_, basePose_, currentPose);
    if (next_.clip) {
        Skeleton nextPose;
        evaluatePlayback(next_, basePose_, nextPose);
        fadeElapsed_ = std::min(fadeDuration_, fadeElapsed_ + deltaSeconds);
        blendPoses(currentPose, nextPose, blendWeight(), output);
        if (fadeElapsed_ >= fadeDuration_) {
            current_ = next_;
            next_ = {};
            fadeElapsed_ = fadeDuration_ = 0.0f;
        }
    } else {
        output = std::move(currentPose);
    }
}

void AnimationPlayer::play(const AnimationClip* clip, bool loop) {
    clip_ = clip;
    loop_ = loop;
    time_ = 0.0f;
}

void AnimationPlayer::stop() {
    clip_ = nullptr;
    time_ = 0.0f;
}

void AnimationPlayer::update(float deltaSeconds, Skeleton& skeleton) {
    if (!clip_ || !std::isfinite(deltaSeconds) || deltaSeconds < 0.0f) return;
    if (clip_->duration <= 0.0f) { stop(); return; }
    time_ += deltaSeconds;
    if (loop_) time_ = std::fmod(time_, clip_->duration);
    else if (time_ >= clip_->duration) { time_ = clip_->duration; }

    for (const AnimationTrack& track : clip_->tracks) {
        if (track.bone >= skeleton.bones.size() || track.keys.empty()) continue;
        const auto& keys = track.keys;
        Vec3 value = keys.front().value;
        if (time_ >= keys.back().time) value = keys.back().value;
        else if (time_ > keys.front().time) {
            for (std::size_t k = 0; k + 1 < keys.size(); ++k) {
                if (time_ < keys[k].time || time_ > keys[k+1].time) continue;
                if (track.step || keys[k+1].time <= keys[k].time) {
                    value = keys[k].value;
                } else {
                    const float t = saturate((time_ - keys[k].time) /
                                             (keys[k+1].time - keys[k].time));
                    value = mix(keys[k].value, keys[k+1].value, t);
                }
                break;
            }
        }
        Bone& bone = skeleton.bones[track.bone];
        if (track.path == AnimationPath::Translation) bone.translation = value;
        else if (track.path == AnimationPath::Rotation) bone.rotation = value;
        else bone.scale = value;
    }
    if (!loop_ && time_ >= clip_->duration) clip_ = nullptr;
}

bool Texture2D::valid() const {
    return width > 0 && height > 0 &&
           static_cast<std::uint64_t>(width) * height * 4U == rgba8.size();
}

Color Texture2D::sample(float u, float v) const {
    if (!valid() || !std::isfinite(u) || !std::isfinite(v)) return {};
    u -= std::floor(u);
    v -= std::floor(v);
    const float x = u * static_cast<float>(width - 1);
    const float y = (1.0f - v) * static_cast<float>(height - 1);
    const std::uint32_t x0 = static_cast<std::uint32_t>(x);
    const std::uint32_t y0 = static_cast<std::uint32_t>(y);
    const std::uint32_t x1 = std::min(x0 + 1, width - 1);
    const std::uint32_t y1 = std::min(y0 + 1, height - 1);
    const float tx = x - static_cast<float>(x0);
    const float ty = y - static_cast<float>(y0);
    const auto channel = [&](std::uint32_t px, std::uint32_t py, std::size_t c) {
        return static_cast<float>(rgba8[(static_cast<std::size_t>(py) * width + px) * 4 + c]) / 255.0f;
    };
    const auto bilinear = [&](std::size_t c) {
        const float a = channel(x0,y0,c) * (1.0f-tx) + channel(x1,y0,c) * tx;
        const float b = channel(x0,y1,c) * (1.0f-tx) + channel(x1,y1,c) * tx;
        return a * (1.0f-ty) + b * ty;
    };
    return {bilinear(0), bilinear(1), bilinear(2), bilinear(3)};
}

Vec3 evaluateCookTorrance(const PbrMaterial& material, Vec3 normal,
                          Vec3 viewDirection, Vec3 lightDirection,
                          Vec3 lightRadiance) {
    constexpr float kPi = 3.14159265358979323846f;
    const Vec3 n = normalized(normal);
    const Vec3 v = normalized(viewDirection);
    const Vec3 l = normalized(lightDirection);
    const Vec3 h = normalized(v + l);
    const float nDotL = std::max(dot(n,l), 0.0f);
    const float nDotV = std::max(dot(n,v), 0.0f);
    const float nDotH = std::max(dot(n,h), 0.0f);
    const float vDotH = std::max(dot(v,h), 0.0f);
    if (nDotL <= 0.0f || nDotV <= 0.0f) return material.emissive;

    const float metallic = saturate(material.metallic);
    const float roughness = std::clamp(material.roughness, 0.045f, 1.0f);
    const float alpha = roughness * roughness;
    const float alpha2 = alpha * alpha;
    const float denom = nDotH*nDotH*(alpha2-1.0f)+1.0f;
    const float distribution = alpha2 / std::max(kPi*denom*denom, 1.0e-6f);
    const float k = (roughness+1.0f)*(roughness+1.0f)/8.0f;
    const float geometryV = nDotV / (nDotV*(1.0f-k)+k);
    const float geometryL = nDotL / (nDotL*(1.0f-k)+k);
    const float geometry = geometryV * geometryL;
    const Vec3 f0 = mix({0.04f,0.04f,0.04f}, material.baseColor, metallic);
    const float fresnelFactor = std::pow(1.0f-vDotH, 5.0f);
    const Vec3 fresnel = f0 + (Vec3{1,1,1}-f0)*fresnelFactor;
    const Vec3 specular = fresnel * (distribution*geometry /
                                    std::max(4.0f*nDotV*nDotL, 1.0e-6f));
    const Vec3 diffuseWeight = (Vec3{1,1,1}-fresnel) * (1.0f-metallic);
    const Vec3 diffuse = {
        diffuseWeight.x * material.baseColor.x / kPi,
        diffuseWeight.y * material.baseColor.y / kPi,
        diffuseWeight.z * material.baseColor.z / kPi
    };
    return Vec3{
        (diffuse.x+specular.x)*lightRadiance.x*nDotL,
        (diffuse.y+specular.y)*lightRadiance.y*nDotL,
        (diffuse.z+specular.z)*lightRadiance.z*nDotL
    } + material.emissive;
}

bool TerrainHeightfield::create(std::uint32_t width, std::uint32_t height,
                                float cellSize) {
    if (width < 2 || height < 2 || width > 255 || height > 255 ||
        !std::isfinite(cellSize) || cellSize <= 0.0f) return false;
    width_ = width;
    height_ = height;
    cellSize_ = cellSize;
    heights_.assign(static_cast<std::size_t>(width) * height, 0.0f);
    return true;
}

float TerrainHeightfield::heightAt(std::uint32_t x, std::uint32_t z) const {
    if (x >= width_ || z >= height_) return 0.0f;
    return heights_[static_cast<std::size_t>(z) * width_ + x];
}

bool TerrainHeightfield::applyBrush(TerrainBrush brush, float centerX, float centerZ,
                                    float radius, float strength, float flattenHeight) {
    if (heights_.empty() || !std::isfinite(centerX) || !std::isfinite(centerZ) ||
        !std::isfinite(radius) || radius <= 0.0f || !std::isfinite(strength) ||
        !std::isfinite(flattenHeight)) return false;
    const std::vector<float> original = heights_;
    for (std::uint32_t z = 0; z < height_; ++z) {
        for (std::uint32_t x = 0; x < width_; ++x) {
            const float dx = static_cast<float>(x)-centerX;
            const float dz = static_cast<float>(z)-centerZ;
            const float distance = std::sqrt(dx*dx+dz*dz);
            if (distance > radius) continue;
            const float linear = 1.0f-distance/radius;
            const float falloff = linear*linear*(3.0f-2.0f*linear);
            const std::size_t index = static_cast<std::size_t>(z)*width_+x;
            if (brush == TerrainBrush::Raise) heights_[index] += strength*falloff;
            else if (brush == TerrainBrush::Lower) heights_[index] -= strength*falloff;
            else if (brush == TerrainBrush::Flatten) {
                heights_[index] += (flattenHeight-heights_[index])*
                                   saturate(std::abs(strength)*falloff);
            } else {
                // A wider Gaussian-weighted neighbourhood removes spikes while
                // preserving broad terrain forms better than a 3x3 box average.
                float weightedSum = 0.0f;
                float totalWeight = 0.0f;
                for (int oz=-2; oz<=2; ++oz) {
                    for (int ox=-2; ox<=2; ++ox) {
                        const int sx=static_cast<int>(x)+ox;
                        const int sz=static_cast<int>(z)+oz;
                        if (sx<0 || sz<0 || sx>=static_cast<int>(width_) ||
                            sz>=static_cast<int>(height_)) continue;
                        const float weight = (ox == 0 ? 2.0f : 1.0f) *
                                             (oz == 0 ? 2.0f : 1.0f);
                        weightedSum += original[static_cast<std::size_t>(sz)*width_+
                                                static_cast<std::size_t>(sx)] * weight;
                        totalWeight += weight;
                    }
                }
                const float average = totalWeight > 0.0f
                    ? weightedSum / totalWeight : original[index];
                const float blend = saturate(std::abs(strength) * falloff);
                heights_[index] = original[index] + (average-original[index])*blend;
            }
        }
    }
    return true;
}

MeshData TerrainHeightfield::buildMesh() const {
    MeshData mesh;
    if (heights_.empty()) return mesh;
    mesh.vertices.reserve(heights_.size());
    const auto at = [&](int x, int z) {
        x=std::clamp(x,0,static_cast<int>(width_)-1);
        z=std::clamp(z,0,static_cast<int>(height_)-1);
        return heights_[static_cast<std::size_t>(z)*width_+static_cast<std::size_t>(x)];
    };
    for (std::uint32_t z=0; z<height_; ++z) {
        for (std::uint32_t x=0; x<width_; ++x) {
            const float dx=(at(static_cast<int>(x)+1,static_cast<int>(z))-
                            at(static_cast<int>(x)-1,static_cast<int>(z)))/(2.0f*cellSize_);
            const float dz=(at(static_cast<int>(x),static_cast<int>(z)+1)-
                            at(static_cast<int>(x),static_cast<int>(z)-1))/(2.0f*cellSize_);
            const Vec3 normal=normalized(Vec3{-dx,1.0f,-dz});
            mesh.vertices.push_back({
                {static_cast<float>(x)*cellSize_,heightAt(x,z),
                 static_cast<float>(z)*cellSize_},
                normal,
                {static_cast<float>(x)/static_cast<float>(width_-1),
                 static_cast<float>(z)/static_cast<float>(height_-1)}
            });
        }
    }
    mesh.indices.reserve(static_cast<std::size_t>(width_-1)*(height_-1)*6);
    for (std::uint32_t z=0; z+1<height_; ++z) {
        for (std::uint32_t x=0; x+1<width_; ++x) {
            const std::uint16_t a=static_cast<std::uint16_t>(z*width_+x);
            const std::uint16_t b=static_cast<std::uint16_t>(a+1);
            const std::uint16_t c=static_cast<std::uint16_t>(a+width_);
            const std::uint16_t d=static_cast<std::uint16_t>(c+1);
            mesh.indices.insert(mesh.indices.end(),{a,c,b,b,c,d});
        }
    }
    return mesh;
}

bool solveDistanceJoint(PhysicsWorld& world, const DistanceJoint& joint,
                        float deltaSeconds) {
    if (!std::isfinite(deltaSeconds) || deltaSeconds <= 0.0f ||
        !std::isfinite(joint.restLength) || joint.restLength < 0.0f) return false;
    PhysicsBody* a=world.body(joint.first);
    PhysicsBody* b=world.body(joint.second);
    if (!a || !b) return false;
    const Vec3 delta=b->position-a->position;
    const float distance=length(delta);
    if (distance<=1.0e-7f) return true;
    const float invSum=a->inverseMass+b->inverseMass;
    if (invSum<=0.0f) return true;
    const Vec3 axis=delta/distance;
    const float stiffness=saturate(joint.stiffness);
    const float error=distance-joint.restLength;
    const Vec3 correction=axis*(error*stiffness/invSum);
    a->position += correction*a->inverseMass;
    b->position -= correction*b->inverseMass;
    const float relativeSpeed=dot(b->velocity-a->velocity,axis);
    const float impulse=relativeSpeed*saturate(joint.damping)/invSum;
    a->velocity += axis*(impulse*a->inverseMass);
    b->velocity -= axis*(impulse*b->inverseMass);
    return true;
}

JointHandle ConstraintSolver::addDistanceJoint(const DistanceJoint& joint) {
    if (!std::isfinite(joint.restLength) || joint.restLength < 0.0f ||
        !std::isfinite(joint.stiffness) || !std::isfinite(joint.damping) ||
        joint.stiffness < 0.0f || joint.damping < 0.0f ||
        !joint.first || !joint.second || joint.first == joint.second) return {};
    JointHandle handle{nextId_++};
    if (!handle) handle.id = nextId_++;
    joints_.push_back({handle, joint});
    return handle;
}

bool ConstraintSolver::remove(JointHandle handle) {
    const auto it = std::find_if(joints_.begin(), joints_.end(),
        [handle](const Entry& entry) { return entry.handle.id == handle.id; });
    if (it == joints_.end()) return false;
    joints_.erase(it);
    return true;
}

bool ConstraintSolver::solve(PhysicsWorld& world, float deltaSeconds,
                             std::uint32_t iterations) {
    if (!std::isfinite(deltaSeconds) || deltaSeconds <= 0.0f ||
        iterations == 0 || iterations > 128) return false;
    for (std::uint32_t iteration = 0; iteration < iterations; ++iteration) {
        for (const Entry& entry : joints_) {
            if (!solveDistanceJoint(world, entry.joint, deltaSeconds))
                return false;
        }
    }
    return true;
}

SweepHit sweepAabb(const Aabb& moving, Vec3 displacement, const Aabb& target) {
    if (PhysicsWorld::overlaps(moving,target)) return {true,0.0f,{}};
    float entry=-std::numeric_limits<float>::infinity();
    float exit=std::numeric_limits<float>::infinity();
    Vec3 normal{};
    const float amin[3]={moving.minimum.x,moving.minimum.y,moving.minimum.z};
    const float amax[3]={moving.maximum.x,moving.maximum.y,moving.maximum.z};
    const float bmin[3]={target.minimum.x,target.minimum.y,target.minimum.z};
    const float bmax[3]={target.maximum.x,target.maximum.y,target.maximum.z};
    const float delta[3]={displacement.x,displacement.y,displacement.z};
    for (int axis=0;axis<3;++axis) {
        if (std::abs(delta[axis])<1.0e-8f) {
            if (amax[axis]<bmin[axis] || amin[axis]>bmax[axis]) return {};
            continue;
        }
        float t1=(bmin[axis]-amax[axis])/delta[axis];
        float t2=(bmax[axis]-amin[axis])/delta[axis];
        float axisEntry=std::min(t1,t2);
        float axisExit=std::max(t1,t2);
        if (axisEntry>entry) {
            entry=axisEntry;
            normal={};
            const float sign=delta[axis]>0.0f ? -1.0f : 1.0f;
            if (axis==0) normal.x=sign;
            else if (axis==1) normal.y=sign;
            else normal.z=sign;
        }
        exit=std::min(exit,axisExit);
        if (entry>exit) return {};
    }
    if (entry<0.0f || entry>1.0f || exit<0.0f) return {};
    return {true,entry,normal};
}

bool EditorHistory::apply(const Command& command, const TransformState& state) {
    GameObject* object=scene_.find(command.entity);
    if (!object) return false;
    object->transform().setPosition(state.position);
    object->transform().setRotation(state.rotation);
    object->transform().setScale(state.scale);
    scene_.synchronizeEcs();
    return true;
}

bool EditorHistory::setTransform(Entity entity, const TransformState& state) {
    GameObject* object=scene_.find(entity);
    if (!object || !finite(state.position) || !finite(state.rotation) ||
        !finite(state.scale)) return false;
    const Transform& transform=object->transform();
    Command command{entity,
        {transform.position(),transform.rotation(),transform.scale()},state};
    if (!apply(command,state)) return false;
    undo_.push_back(command);
    redo_.clear();
    return true;
}

bool EditorHistory::undo() {
    if (undo_.empty()) return false;
    Command command=undo_.back();
    undo_.pop_back();
    if (!apply(command,command.before)) return false;
    redo_.push_back(command);
    return true;
}

bool EditorHistory::redo() {
    if (redo_.empty()) return false;
    Command command=redo_.back();
    redo_.pop_back();
    if (!apply(command,command.after)) return false;
    undo_.push_back(command);
    return true;
}

void EditorHistory::clear() { undo_.clear(); redo_.clear(); }

bool ScriptRuntime::attach(Scene& scene, Entity entity,
                           std::unique_ptr<ScriptBehaviour> script) {
    GameObject* object=scene.find(entity);
    if (!object || !script) return false;
    for (const Entry& entry:entries_) if (entry.entity==entity) return false;
    script->onCreate(*object);
    entries_.push_back({entity,std::move(script)});
    return true;
}

bool ScriptRuntime::detach(Scene& scene, Entity entity) {
    for (auto it=entries_.begin();it!=entries_.end();++it) {
        if (!(it->entity==entity)) continue;
        if (GameObject* object=scene.find(entity)) it->script->onDestroy(*object);
        entries_.erase(it);
        return true;
    }
    return false;
}

void ScriptRuntime::update(Scene& scene, float deltaSeconds) {
    if (!std::isfinite(deltaSeconds) || deltaSeconds<0.0f) return;
    for (auto it=entries_.begin();it!=entries_.end();) {
        GameObject* object=scene.find(it->entity);
        if (!object) { it=entries_.erase(it); continue; }
        it->script->onUpdate(*object,deltaSeconds);
        ++it;
    }
}

void ScriptRuntime::clear(Scene& scene) {
    for (Entry& entry:entries_) {
        if (GameObject* object=scene.find(entry.entity)) entry.script->onDestroy(*object);
    }
    entries_.clear();
}

bool ScriptProgram::valid(std::string* error) const {
    if (instructions.empty()) return setError(error, "Script program is empty");
    for (std::size_t pc = 0; pc < instructions.size(); ++pc) {
        const ScriptInstruction& instruction = instructions[pc];
        const auto registerValid = [](std::uint8_t index) { return index < 16; };
        switch (instruction.opcode) {
            case ScriptOpcode::LoadImmediate:
                if (!registerValid(instruction.a) || !std::isfinite(instruction.immediate))
                    return setError(error, "Script load instruction has an invalid register or value");
                break;
            case ScriptOpcode::MoveRegister:
            case ScriptOpcode::Sine:
                if (!registerValid(instruction.a) || !registerValid(instruction.b))
                    return setError(error, "Script instruction references an invalid register");
                break;
            case ScriptOpcode::Add:
            case ScriptOpcode::Multiply:
                if (!registerValid(instruction.a) || !registerValid(instruction.b) ||
                    !registerValid(instruction.c))
                    return setError(error, "Script arithmetic references an invalid register");
                break;
            case ScriptOpcode::SetPosition:
            case ScriptOpcode::Translate:
            case ScriptOpcode::SetRotation:
            case ScriptOpcode::SetScale:
                if (!registerValid(instruction.a) || !registerValid(instruction.b) ||
                    !registerValid(instruction.c))
                    return setError(error, "Script transform instruction references an invalid register");
                break;
            case ScriptOpcode::Jump:
                if (instruction.target < 0 ||
                    static_cast<std::size_t>(instruction.target) >= instructions.size())
                    return setError(error, "Script jump target is out of range");
                break;
            case ScriptOpcode::JumpIfLess:
                if (!registerValid(instruction.a) || !registerValid(instruction.b) ||
                    instruction.target < 0 ||
                    static_cast<std::size_t>(instruction.target) >= instructions.size())
                    return setError(error, "Script conditional jump is invalid");
                break;
            case ScriptOpcode::Wait:
                if (!std::isfinite(instruction.immediate) || instruction.immediate < 0.0f)
                    return setError(error, "Script wait duration is invalid");
                break;
            case ScriptOpcode::Nop:
            case ScriptOpcode::Halt:
                break;
            default:
                return setError(error, "Script contains an unknown opcode");
        }
    }
    if (error) error->clear();
    return true;
}

bool ScriptCompiler::compile(const std::string& source,
                              ScriptProgram& destination,
                              std::string* error) {
    ScriptProgram result;
    result.name = "User Script";
    result.source = source;
    std::unordered_map<std::string, std::int32_t> labels;
    struct Fixup { std::size_t instruction; std::string label; std::size_t line; };
    std::vector<Fixup> fixups;
    std::istringstream input(source);
    std::string line;
    std::size_t lineNumber = 0;
    const auto lineError = [&](const std::string& message) {
        return setError(error, "Script line " + std::to_string(lineNumber) + ": " + message);
    };
    const auto parseRegister = [](const std::string& token, std::uint8_t& value) {
        if (token.size() < 2 || token[0] != 'r') return false;
        unsigned int parsed = 0;
        for (std::size_t i = 1; i < token.size(); ++i) {
            if (token[i] < '0' || token[i] > '9') return false;
            parsed = parsed * 10U + static_cast<unsigned int>(token[i] - '0');
            if (parsed >= 16U) return false;
        }
        value = static_cast<std::uint8_t>(parsed);
        return true;
    };
    const auto readWords = [](std::istringstream& stream, std::vector<std::string>& words) {
        std::string word;
        while (stream >> word) words.push_back(word);
    };
    while (std::getline(input, line)) {
        ++lineNumber;
        std::istringstream tokens(line);
        std::string command;
        if (!(tokens >> command) || command[0] == '#' || command.rfind("//", 0) == 0)
            continue;
        if (command.back() == ':') {
            std::string extra;
            const std::string label = command.substr(0, command.size() - 1);
            if (label.empty() || (tokens >> extra))
                return lineError("label must be a single name ending in ':'");
            if (labels.count(label))
                return lineError("duplicate label '" + label + "'");
            labels[label] = static_cast<std::int32_t>(result.instructions.size());
            continue;
        }

        std::vector<std::string> args;
        readWords(tokens, args);
        const auto requireCount = [&](std::size_t count) {
            return args.size() == count;
        };
        if (command == "halt") {
            if (!requireCount(0)) return lineError("halt takes no arguments");
            result.instructions.push_back({ScriptOpcode::Halt});
        } else if (command == "wait") {
            float seconds = 0.0f;
            if (!requireCount(1)) return lineError("use: wait seconds");
            std::istringstream value(args[0]);
            std::string extra;
            if (!(value >> seconds) || (value >> extra) ||
                !std::isfinite(seconds) || seconds < 0.0f)
                return lineError("wait duration must be a non-negative finite number");
            ScriptInstruction instruction;
            instruction.opcode = ScriptOpcode::Wait;
            instruction.immediate = seconds;
            result.instructions.push_back(instruction);
        } else if (command == "set" || command == "let") {
            std::uint8_t destinationRegister = 0;
            float value = 0.0f;
            if (!requireCount(2) || !parseRegister(args[0], destinationRegister))
                return lineError("use: set r0..r15 value");
            std::istringstream number(args[1]);
            std::string extra;
            if (!(number >> value) || (number >> extra) || !std::isfinite(value))
                return lineError("register value must be finite");
            ScriptInstruction instruction;
            instruction.opcode = ScriptOpcode::LoadImmediate;
            instruction.a = destinationRegister;
            instruction.immediate = value;
            result.instructions.push_back(instruction);
        } else if (command == "move" || command == "sin") {
            std::uint8_t a = 0, b = 0;
            if (!requireCount(2) || !parseRegister(args[0], a) ||
                !parseRegister(args[1], b))
                return lineError("use: move|sin rDestination rSource");
            ScriptInstruction instruction;
            instruction.opcode = command == "move" ? ScriptOpcode::MoveRegister
                                                    : ScriptOpcode::Sine;
            instruction.a = a; instruction.b = b;
            result.instructions.push_back(instruction);
        } else if (command == "add" || command == "mul") {
            std::uint8_t a = 0, b = 0, c = 0;
            if (!requireCount(3) || !parseRegister(args[0], a) ||
                !parseRegister(args[1], b) || !parseRegister(args[2], c))
                return lineError("use: add|mul rDestination rLeft rRight");
            ScriptInstruction instruction;
            instruction.opcode = command == "add" ? ScriptOpcode::Add
                                                   : ScriptOpcode::Multiply;
            instruction.a = a; instruction.b = b; instruction.c = c;
            result.instructions.push_back(instruction);
        } else if (command == "jump" || command == "if_less") {
            const bool conditional = command == "if_less";
            std::uint8_t a = 0, b = 0;
            if ((conditional && (!requireCount(3) ||
                    !parseRegister(args[0], a) || !parseRegister(args[1], b))) ||
                (!conditional && !requireCount(1)))
                return lineError(conditional
                    ? "use: if_less rLeft rRight label" : "use: jump label");
            const std::string label = args[conditional ? 2 : 0];
            if (label.empty()) return lineError("jump label cannot be empty");
            ScriptInstruction instruction;
            instruction.opcode = conditional ? ScriptOpcode::JumpIfLess : ScriptOpcode::Jump;
            instruction.a = a; instruction.b = b;
            const std::size_t index = result.instructions.size();
            result.instructions.push_back(instruction);
            fixups.push_back({index, label, lineNumber});
        } else {
            ScriptOpcode opcode;
            if (command == "translate") opcode = ScriptOpcode::Translate;
            else if (command == "set_position") opcode = ScriptOpcode::SetPosition;
            else if (command == "set_rotation") opcode = ScriptOpcode::SetRotation;
            else if (command == "set_scale") opcode = ScriptOpcode::SetScale;
            else if (command == "translate_regs") opcode = ScriptOpcode::Translate;
            else if (command == "set_position_regs") opcode = ScriptOpcode::SetPosition;
            else if (command == "set_rotation_regs") opcode = ScriptOpcode::SetRotation;
            else if (command == "set_scale_regs") opcode = ScriptOpcode::SetScale;
            else return lineError("unknown command '" + command + "'");

            ScriptInstruction instruction;
            instruction.opcode = opcode;
            if (command.size() > 5 && command.substr(command.size() - 5) == "_regs") {
                if (!requireCount(3) || !parseRegister(args[0], instruction.a) ||
                    !parseRegister(args[1], instruction.b) ||
                    !parseRegister(args[2], instruction.c))
                    return lineError("register transform requires three registers, e.g. translate_regs r0 r1 r2");
            } else {
                float x = 0.0f, y = 0.0f, z = 0.0f;
                if (!requireCount(3))
                    return lineError("transform command requires exactly three numbers");
                std::istringstream xValue(args[0]), yValue(args[1]), zValue(args[2]);
                std::string extra;
                if (!(xValue >> x) || (xValue >> extra) ||
                    !(yValue >> y) || (yValue >> extra) ||
                    !(zValue >> z) || (zValue >> extra) ||
                    !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z))
                    return lineError("transform values must be finite numbers");
                for (std::uint8_t reg = 0; reg < 3; ++reg) {
                    ScriptInstruction load;
                    load.opcode = ScriptOpcode::LoadImmediate;
                    load.a = reg;
                    load.immediate = reg == 0 ? x : (reg == 1 ? y : z);
                    result.instructions.push_back(load);
                }
                instruction.a = 0; instruction.b = 1; instruction.c = 2;
            }
            result.instructions.push_back(instruction);
        }
        if (result.instructions.size() > 4096)
            return lineError("script exceeds the 4096-instruction limit");
    }
    for (const Fixup& fixup : fixups) {
        const auto found = labels.find(fixup.label);
        if (found == labels.end())
            return setError(error, "Script line " + std::to_string(fixup.line) +
                                   ": unknown label '" + fixup.label + "'");
        result.instructions[fixup.instruction].target = found->second;
    }
    if (result.instructions.empty() || result.instructions.back().opcode != ScriptOpcode::Halt)
        result.instructions.push_back({ScriptOpcode::Halt});
    if (result.instructions.size() > 4096)
        return setError(error, "Script exceeds the 4096-instruction limit");
    if (!result.valid(error)) return false;
    destination = std::move(result);
    if (error) error->clear();
    return true;
}

bool ScriptVm::execute(const ScriptProgram& program, ScriptInstance& instance,
                       GameObject& object, float deltaSeconds,
                       std::uint32_t instructionBudget, std::string* error) const {
    if (!std::isfinite(deltaSeconds) || deltaSeconds < 0.0f || instructionBudget == 0)
        return setError(error, "Script execution timestep or instruction budget is invalid");
    if (!program.valid(error)) return false;
    if (instance.finished) { if (error) error->clear(); return true; }
    if (instance.waitSeconds > 0.0f) {
        instance.waitSeconds = std::max(0.0f, instance.waitSeconds - deltaSeconds);
        if (instance.waitSeconds > 0.0f) { if (error) error->clear(); return true; }
    }

    std::uint32_t executed = 0;
    while (executed < instructionBudget && !instance.finished) {
        if (instance.programCounter >= program.instructions.size()) {
            instance.finished = true;
            break;
        }
        const ScriptInstruction& instruction =
            program.instructions[instance.programCounter++];
        ++executed;
        auto& r = instance.registers;
        switch (instruction.opcode) {
            case ScriptOpcode::Nop:
                break;
            case ScriptOpcode::Halt:
                instance.finished = true;
                break;
            case ScriptOpcode::LoadImmediate:
                r[instruction.a] = instruction.immediate;
                break;
            case ScriptOpcode::MoveRegister:
                r[instruction.a] = r[instruction.b];
                break;
            case ScriptOpcode::Add:
                r[instruction.a] = r[instruction.b] + r[instruction.c];
                break;
            case ScriptOpcode::Multiply:
                r[instruction.a] = r[instruction.b] * r[instruction.c];
                break;
            case ScriptOpcode::Sine:
                r[instruction.a] = std::sin(r[instruction.b]);
                break;
            case ScriptOpcode::SetPosition:
                object.transform().setPosition({r[instruction.a], r[instruction.b], r[instruction.c]});
                break;
            case ScriptOpcode::Translate:
                object.transform().setPosition(object.transform().position() +
                    Vec3{r[instruction.a], r[instruction.b], r[instruction.c]});
                break;
            case ScriptOpcode::SetRotation:
                object.transform().setRotation({r[instruction.a], r[instruction.b], r[instruction.c]});
                break;
            case ScriptOpcode::SetScale:
                object.transform().setScale({r[instruction.a], r[instruction.b], r[instruction.c]});
                break;
            case ScriptOpcode::Jump:
                instance.programCounter = static_cast<std::size_t>(instruction.target);
                break;
            case ScriptOpcode::JumpIfLess:
                if (r[instruction.a] < r[instruction.b])
                    instance.programCounter = static_cast<std::size_t>(instruction.target);
                break;
            case ScriptOpcode::Wait:
                if (instruction.immediate > 0.0f) {
                    instance.waitSeconds = instruction.immediate;
                    if (error) error->clear();
                    return true;
                }
                break;
        }
        if (!std::isfinite(r[instruction.a]) && instruction.opcode != ScriptOpcode::Nop &&
            instruction.opcode != ScriptOpcode::Halt && instruction.opcode != ScriptOpcode::Wait &&
            instruction.opcode != ScriptOpcode::Jump)
            return setError(error, "Script produced a non-finite register value");
    }
    if (executed == instructionBudget && !instance.finished &&
        instance.waitSeconds <= 0.0f)
        return setError(error, "Script instruction budget exhausted; possible infinite loop");
    if (error) error->clear();
    return true;
}


bool GameplayScriptSystem::attach(Scene& scene, Entity entity,
                                  ScriptProgram updateProgram,
                                  std::string* error) {
    if (!scene.find(entity)) return setError(error, "Cannot attach a script to a missing entity");
    if (!updateProgram.valid(error)) return false;
    ScriptComponent* persisted = scene.registry().tryGet<ScriptComponent>(entity);
    if (!persisted) persisted = &scene.registry().emplace<ScriptComponent>(entity);
    persisted->enabled = true;
    persisted->updateSource = updateProgram.source;
    auto existing = entries_.find(entity);
    if (existing != entries_.end()) {
        existing->second.updateProgram = std::move(updateProgram);
        existing->second.updateInstance = {};
        existing->second.started = false;
    } else {
        Entry entry;
        entry.entity = entity;
        entry.updateProgram = std::move(updateProgram);
        entries_.emplace(entity, std::move(entry));
    }
    if (error) error->clear();
    return true;
}

bool GameplayScriptSystem::bindEvent(Scene& scene, Entity entity,
                                     const std::string& eventName,
                                     ScriptProgram program,
                                     std::string* error) {
    if (!scene.find(entity)) return setError(error, "Cannot bind an event to a missing entity");
    if (eventName.empty() || eventName.size() > 96)
        return setError(error, "Event name must contain 1 to 96 characters");
    if (!program.valid(error)) return false;
    ScriptComponent* persisted = scene.registry().tryGet<ScriptComponent>(entity);
    if (!persisted) persisted = &scene.registry().emplace<ScriptComponent>(entity);
    persisted->enabled = true;
    persisted->eventSources[eventName] = program.source;
    Entry& entry = entries_[entity];
    entry.entity = entity;
    entry.events[eventName] = EventEntry{
        std::move(program), {}, eventName == "update"};
    if (error) error->clear();
    return true;
}

bool GameplayScriptSystem::detach(Scene& scene, Entity entity) {
    if (!scene.find(entity)) return false;
    const bool removed = entries_.erase(entity) != 0;
    scene.registry().remove<ScriptComponent>(entity);
    return removed;
}

bool GameplayScriptSystem::restoreFromScene(Scene& scene, std::string* error) {
    clear();
    for (const auto& object : scene.objects()) {
        const Entity entity = object->entity();
        const ScriptComponent* component = scene.registry().tryGet<ScriptComponent>(entity);
        if (!component || !component->enabled) continue;
        const std::string updateSource = component->updateSource;
        const auto eventSources = component->eventSources;
        if (!updateSource.empty()) {
            ScriptProgram update;
            std::string compileError;
            if (!ScriptCompiler::compile(updateSource, update, &compileError))
                return setError(error, "Could not restore update script on '" + object->name() + "': " + compileError);
            if (!attach(scene, entity, std::move(update), error)) return false;
        }
        for (const auto& event : eventSources) {
            ScriptProgram program;
            std::string compileError;
            if (!ScriptCompiler::compile(event.second, program, &compileError))
                return setError(error, "Could not restore event '" + event.first + "' on '" + object->name() + "': " + compileError);
            if (!bindEvent(scene, entity, event.first, std::move(program), error)) return false;
        }
    }
    if (error) error->clear();
    return true;
}

void GameplayScriptSystem::update(Scene& scene, float deltaSeconds) {
    if (!std::isfinite(deltaSeconds) || deltaSeconds < 0.0f) return;
    bool changed = false;
    for (auto it = entries_.begin(); it != entries_.end();) {
        GameObject* object = scene.find(it->first);
        if (!object) {
            it = entries_.erase(it);
            continue;
        }
        Entry& entry = it->second;
        if (!entry.started) {
            entry.started = true;
            auto startEvent = entry.events.find("start");
            if (startEvent != entry.events.end()) {
                EventEntry& start = startEvent->second;
                start.instance = {};
                start.pending = true;
                std::string error;
                if (!vm_.execute(start.program, start.instance, *object,
                                 deltaSeconds, 256, &error))
                    start.pending = false;
                else
                    start.pending = !start.instance.finished;
                changed = true;
            }
        }
        if (!entry.updateInstance.finished && !entry.updateProgram.instructions.empty()) {
            std::string error;
            if (!vm_.execute(entry.updateProgram, entry.updateInstance, *object,
                             deltaSeconds, 256, &error)) {
                entry.updateInstance.finished = true;
            }
            changed = true;
        }
        for (auto& event : entry.events) {
            EventEntry& eventEntry = event.second;
            if (event.first == "update" && eventEntry.instance.finished) {
                eventEntry.instance = {};
                eventEntry.pending = true;
            }
            if (!eventEntry.pending) continue;
            std::string error;
            if (!vm_.execute(eventEntry.program, eventEntry.instance, *object,
                             deltaSeconds, 256, &error))
                eventEntry.instance.finished = true;
            eventEntry.pending = !eventEntry.instance.finished;
            changed = true;
        }
        ++it;
    }
    if (changed) scene.synchronizeEcs();
}

bool GameplayScriptSystem::dispatchEvent(Scene& scene,
                                         const std::string& eventName,
                                         float deltaSeconds,
                                         std::string* error) {
    if (eventName.empty() || !std::isfinite(deltaSeconds) || deltaSeconds < 0.0f)
        return setError(error, "Event name or timestep is invalid");
    bool matched = false;
    for (auto& pair : entries_) {
        GameObject* object = scene.find(pair.first);
        if (!object) continue;
        auto event = pair.second.events.find(eventName);
        if (event == pair.second.events.end()) continue;
        matched = true;
        event->second.instance = {};
        event->second.pending = true;
        if (!vm_.execute(event->second.program, event->second.instance,
                         *object, deltaSeconds, 256, error)) {
            event->second.pending = false;
            return false;
        }
        event->second.pending = !event->second.instance.finished;
    }
    if (matched) scene.synchronizeEcs();
    if (error) error->clear();
    return matched;
}

bool GameplayScriptSystem::dispatchEventForEntity(
    Scene& scene, Entity entity, const std::string& eventName,
    float deltaSeconds, std::string* error) {
    if (eventName.empty() || !std::isfinite(deltaSeconds) || deltaSeconds < 0.0f)
        return setError(error, "Event name or timestep is invalid");
    GameObject* object = scene.find(entity);
    auto entry = entries_.find(entity);
    if (!object || entry == entries_.end())
        return setError(error, "No script is attached to the target entity");
    auto event = entry->second.events.find(eventName);
    if (event == entry->second.events.end())
        return setError(error, "The target entity has no handler for this event");
    EventEntry& eventEntry = event->second;
    eventEntry.instance = {};
    eventEntry.pending = true;
    if (!vm_.execute(eventEntry.program, eventEntry.instance, *object,
                     deltaSeconds, 256, error)) {
        eventEntry.pending = false;
        return false;
    }
    eventEntry.pending = !eventEntry.instance.finished;
    scene.synchronizeEcs();
    if (error) error->clear();
    return true;
}

void GameplayScriptSystem::dispatchPhysicsEvents(
    Scene& scene, const PhysicsWorld& physics, float deltaSeconds) {
    if (!std::isfinite(deltaSeconds) || deltaSeconds < 0.0f) return;
    std::vector<std::pair<BodyHandle, Entity>> entities;
    scene.registry().each<PhysicsBodyComponent>(
        [&entities](Entity entity, PhysicsBodyComponent& component) {
            if (component.handle) entities.emplace_back(component.handle, entity);
        });
    const auto entityFor = [&entities](BodyHandle handle, Entity& entity) {
        for (const auto& item : entities) {
            if (item.first == handle) { entity = item.second; return true; }
        }
        return false;
    };
    const auto identity = [](BodyHandle handle) {
        return (static_cast<std::uint64_t>(handle.generation) << 32U) |
               static_cast<std::uint64_t>(handle.index);
    };
    std::unordered_set<ContactPairKey, ContactPairHash> current;
    for (const Contact& contact : physics.contacts()) {
        Entity firstEntity{}, secondEntity{};
        if (!entityFor(contact.first, firstEntity) ||
            !entityFor(contact.second, secondEntity)) continue;
        std::uint64_t firstId = identity(contact.first);
        std::uint64_t secondId = identity(contact.second);
        if (secondId < firstId) std::swap(firstId, secondId);
        const ContactPairKey key{firstId, secondId};
        current.insert(key);
        const char* eventName = previousContacts_.find(key) == previousContacts_.end()
            ? "collision_enter" : "collision_stay";
        std::string ignored;
        dispatchEventForEntity(scene, firstEntity, eventName, deltaSeconds, &ignored);
        dispatchEventForEntity(scene, secondEntity, eventName, deltaSeconds, &ignored);
    }
    for (const ContactPairKey& old : previousContacts_) {
        if (current.find(old) != current.end()) continue;
        const auto decode = [](std::uint64_t value) {
            return BodyHandle{static_cast<std::uint32_t>(value),
                              static_cast<std::uint32_t>(value >> 32U)};
        };
        Entity firstEntity{}, secondEntity{};
        if (entityFor(decode(old.first), firstEntity)) {
            std::string ignored;
            dispatchEventForEntity(scene, firstEntity, "collision_exit", deltaSeconds, &ignored);
        }
        if (entityFor(decode(old.second), secondEntity)) {
            std::string ignored;
            dispatchEventForEntity(scene, secondEntity, "collision_exit", deltaSeconds, &ignored);
        }
    }
    previousContacts_ = std::move(current);
}

void GameplayScriptSystem::clear() {
    entries_.clear();
    previousContacts_.clear();
}

bool AudioClip::loadWavFile(const std::string& path, AudioClip& destination,
                             std::string* error) {
    std::ifstream input(path, std::ios::binary);
    if (!input) return setError(error, "Could not open WAV file");
    std::vector<std::uint8_t> bytes(
        (std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    if (input.bad() || bytes.size() < 44 ||
        std::memcmp(bytes.data(), "RIFF", 4) != 0 ||
        std::memcmp(bytes.data() + 8, "WAVE", 4) != 0)
        return setError(error, "Invalid or truncated RIFF/WAVE file");

    const auto u16 = [](const std::uint8_t* p) {
        return static_cast<std::uint16_t>(p[0] |
            (static_cast<std::uint16_t>(p[1]) << 8U));
    };
    const auto u32 = [](const std::uint8_t* p) {
        return static_cast<std::uint32_t>(p[0]) |
            (static_cast<std::uint32_t>(p[1]) << 8U) |
            (static_cast<std::uint32_t>(p[2]) << 16U) |
            (static_cast<std::uint32_t>(p[3]) << 24U);
    };

    bool haveFormat = false;
    bool haveData = false;
    std::uint16_t format = 0, channels = 0, bits = 0, blockAlign = 0;
    std::uint32_t sampleRate = 0;
    std::size_t dataOffset = 0, dataLength = 0;
    std::size_t cursor = 12;
    while (cursor + 8 <= bytes.size()) {
        const std::uint8_t* chunk = bytes.data() + cursor;
        const std::uint32_t length = u32(chunk + 4);
        cursor += 8;
        if (length > bytes.size() - cursor)
            return setError(error, "WAV chunk exceeds file bounds");
        if (std::memcmp(chunk, "fmt ", 4) == 0) {
            if (length < 16) return setError(error, "WAV format chunk is too short");
            format = u16(bytes.data() + cursor);
            channels = u16(bytes.data() + cursor + 2);
            sampleRate = u32(bytes.data() + cursor + 4);
            blockAlign = u16(bytes.data() + cursor + 12);
            bits = u16(bytes.data() + cursor + 14);
            haveFormat = true;
        } else if (std::memcmp(chunk, "data", 4) == 0 && !haveData) {
            dataOffset = cursor;
            dataLength = length;
            haveData = true;
        }
        const std::size_t padded = static_cast<std::size_t>(length) + (length & 1U);
        if (padded > bytes.size() - cursor) {
            if (cursor + length == bytes.size()) cursor += length;
            else return setError(error, "WAV chunk padding exceeds file bounds");
        } else {
            cursor += padded;
        }
    }

    if (!haveFormat || !haveData || (format != 1 && format != 3) ||
        (channels != 1 && channels != 2) ||
        sampleRate < 8000 || sampleRate > 192000 ||
        (format == 1 && bits != 8 && bits != 16 && bits != 24 && bits != 32) ||
        (format == 3 && bits != 32) ||
        blockAlign != channels * (bits / 8) ||
        blockAlign == 0 || dataLength == 0 || dataLength % blockAlign != 0)
        return setError(error, "Unsupported WAV encoding or inconsistent PCM format");

    const std::size_t sampleCount = dataLength / (bits / 8);
    if (sampleCount == 0 || sampleCount > 25000000U)
        return setError(error, "WAV sample count exceeds the supported limit");
    std::vector<float> decoded;
    decoded.reserve(sampleCount);
    const std::uint8_t* source = bytes.data() + dataOffset;
    const std::size_t bytesPerSample = bits / 8;
    for (std::size_t i = 0; i < sampleCount; ++i) {
        const std::uint8_t* sample = source + i * bytesPerSample;
        float value = 0.0f;
        if (format == 3) {
            std::memcpy(&value, sample, sizeof(float));
        } else if (bits == 8) {
            value = (static_cast<float>(sample[0]) - 128.0f) / 128.0f;
        } else if (bits == 16) {
            const std::int16_t raw = static_cast<std::int16_t>(u16(sample));
            value = static_cast<float>(raw) / 32768.0f;
        } else if (bits == 24) {
            std::int32_t raw = static_cast<std::int32_t>(sample[0]) |
                (static_cast<std::int32_t>(sample[1]) << 8U) |
                (static_cast<std::int32_t>(sample[2]) << 16U);
            if (raw & 0x00800000) raw |= static_cast<std::int32_t>(0xff000000U);
            value = static_cast<float>(raw) / 8388608.0f;
        } else {
            const std::int32_t raw = static_cast<std::int32_t>(u32(sample));
            value = static_cast<float>(static_cast<double>(raw) / 2147483648.0);
        }
        if (!std::isfinite(value))
            return setError(error, "WAV contains a non-finite audio sample");
        decoded.push_back(std::clamp(value, -1.0f, 1.0f));
    }

    AudioClip result;
    result.sampleRate = sampleRate;
    result.channels = channels;
    result.samples = std::move(decoded);
    if (!result.valid()) return setError(error, "Decoded WAV clip is invalid");
    destination = std::move(result);
    if (error) error->clear();
    return true;
}

bool AudioClip::valid() const {
    return sampleRate>0 && (channels==1 || channels==2) &&
           !samples.empty() && samples.size()%channels==0;
}

AudioVoice AudioEngine::play(std::shared_ptr<const AudioClip> clip, float gain,
                             bool looping) {
    if (!clip || !clip->valid() || !std::isfinite(gain)) return {};
    std::lock_guard<std::mutex> lock(mutex_);
    AudioVoice handle{nextId_++};
    if (!handle) handle.id=nextId_++;
    voices_.push_back({handle,std::move(clip),0.0,std::max(0.0f,gain),looping});
    return handle;
}

bool AudioEngine::stop(AudioVoice voice) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it=std::find_if(voices_.begin(),voices_.end(),
        [voice](const Voice& v){return v.handle.id==voice.id;});
    if (it==voices_.end()) return false;
    voices_.erase(it);
    return true;
}

void AudioEngine::mix(float* output, std::size_t frames, std::uint32_t outputRate) {
    if (!output || outputRate==0) return;
    std::lock_guard<std::mutex> lock(mutex_);
    std::fill(output,output+frames*2,0.0f);
    for (Voice& voice:voices_) {
        const std::size_t sampleFrames=voice.clip->samples.size()/voice.clip->channels;
        const double step=static_cast<double>(voice.clip->sampleRate)/outputRate;
        for (std::size_t frame=0;frame<frames;++frame) {
            std::size_t index=static_cast<std::size_t>(voice.cursor);
            if (index>=sampleFrames) {
                if (voice.looping) { voice.cursor=std::fmod(voice.cursor,static_cast<double>(sampleFrames)); index=static_cast<std::size_t>(voice.cursor); }
                else break;
            }
            const std::size_t next=std::min(index+1,sampleFrames-1);
            const float t=static_cast<float>(voice.cursor-static_cast<double>(index));
            const auto sample=[&](std::size_t f,std::size_t ch) {
                const std::size_t channel=voice.clip->channels==1 ? 0 : ch;
                return voice.clip->samples[f*voice.clip->channels+channel];
            };
            for (std::size_t ch=0;ch<2;++ch) {
                const float value=sample(index,ch)*(1.0f-t)+sample(next,ch)*t;
                output[frame*2+ch]+=value*voice.gain;
            }
            voice.cursor+=step;
        }
    }
    for (auto it=voices_.begin();it!=voices_.end();) {
        const std::size_t count=it->clip->samples.size()/it->clip->channels;
        if (!it->looping && it->cursor>=static_cast<double>(count)) it=voices_.erase(it);
        else ++it;
    }
}

std::size_t AudioEngine::activeVoices() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return voices_.size();
}

bool ShadowMap::create(std::uint32_t width, std::uint32_t height) {
    if (!width || !height || width>8192 || height>8192 ||
        static_cast<std::uint64_t>(width)*height>16U*1024U*1024U) return false;
    width_=width;
    height_=height;
    depth_.assign(static_cast<std::size_t>(width)*height,1.0f);
    return true;
}

void ShadowMap::clear(float depth) {
    std::fill(depth_.begin(),depth_.end(),saturate(depth));
}

bool ShadowMap::write(std::uint32_t x, std::uint32_t y, float depth) {
    if (x>=width_ || y>=height_ || !std::isfinite(depth)) return false;
    float& stored=depth_[static_cast<std::size_t>(y)*width_+x];
    stored=std::min(stored,saturate(depth));
    return true;
}

float ShadowMap::visibility(float u, float v, float receiverDepth, float bias) const {
    if (depth_.empty() || !std::isfinite(u) || !std::isfinite(v) ||
        !std::isfinite(receiverDepth) || !std::isfinite(bias)) return 1.0f;
    if (u<0.0f || u>1.0f || v<0.0f || v>1.0f) return 1.0f;
    const int cx=static_cast<int>(u*static_cast<float>(width_-1));
    const int cy=static_cast<int>(v*static_cast<float>(height_-1));
    float visible=0.0f;
    unsigned samples=0;
    for (int oy=-1;oy<=1;++oy) for (int ox=-1;ox<=1;++ox) {
        const int x=cx+ox,y=cy+oy;
        if (x<0 || y<0 || x>=static_cast<int>(width_) || y>=static_cast<int>(height_)) {
            visible+=1.0f;
        } else {
            const float stored=depth_[static_cast<std::size_t>(y)*width_+static_cast<std::size_t>(x)];
            visible+=(receiverDepth-bias<=stored) ? 1.0f : 0.0f;
        }
        ++samples;
    }
    return visible/static_cast<float>(samples);
}

} // namespace meshy
