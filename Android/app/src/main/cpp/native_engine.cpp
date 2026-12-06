#include <jni.h>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cmath>
#include <limits>
#include <memory>
#include <string>
#include <vector>

#include "Engine/Assets/GltfImporter.h"
#include "Engine/Assets/AssetFactory.h"

#include "Engine/Core/Engine.h"
#include "Engine/Core/Logger.h"
#include "Editor/Editor.h"
#include "Editor/TransformGizmo.h"
#include "Engine/Runtime/RuntimeSystems.h"
#include "Engine/World/RoadNetwork.h"
#include "Engine/World/TerrainEditor.h"
#include <unordered_map>
#include "Engine/Platform/Android/AndroidAudioOutput.h"
#include "Engine/Renderer/Camera.h"
#include "Engine/Renderer/Mesh.h"
#include "Engine/Renderer/Renderer.h"
#include "Engine/Scene/GameObject.h"

namespace {
meshy::Engine engine;
meshy::AudioEngine audioEngine;
meshy::AndroidAudioOutput audioOutput(audioEngine);
meshy::AudioVoice currentAudioVoice{};
meshy::Renderer renderer;
std::unique_ptr<meshy::Editor> editor;
std::unique_ptr<meshy::EditorHistory> editorHistory;
meshy::Camera camera;
meshy::TransformGizmoDrag gizmoDrag;
meshy::GizmoOperation gizmoOperation = meshy::GizmoOperation::Translate;
meshy::GizmoConstraint gizmoConstraint = meshy::GizmoConstraint::X;
meshy::MeshHandle cubeMesh{};
meshy::MeshHandle terrainMesh{};
meshy::MeshHandle editorGridMesh{};
meshy::MeshHandle editorFloorMesh{};
meshy::MeshHandle editorXAxisMesh{};
meshy::MeshHandle editorZAxisMesh{};
meshy::MeshData terrainMeshData;
meshy::TerrainHeightfield terrainField;
std::unique_ptr<meshy::TerrainEditor> terrainEditor;
meshy::GameObject* terrainObject = nullptr;
meshy::GameObject* cubeObject = nullptr;
bool terrainCreated = false;
bool terrainStrokeActive = false;
float terrainStrokeLastX = 0.0f;
float terrainStrokeLastZ = 0.0f;
float terrainStrokeFlattenHeight = 0.0f;
constexpr float terrainCellSize = 0.5f;
float elapsedSeconds = 0.0f;
float nextObjectOffset = 2.0f;
std::chrono::steady_clock::time_point previousFrame{};
bool ready = false;
bool playing = false;
meshy::RoadNetwork roadNetwork;
std::vector<meshy::Vec3> roadControlPoints;
meshy::RoadKind roadKind = meshy::RoadKind::Local;
meshy::RoadStructure roadStructure = meshy::RoadStructure::Ground;
bool roadDrawing = false;
struct RoadGpuMeshes { std::vector<meshy::MeshHandle> surface, markings, sidewalks, barriers, tunnel; };
std::unordered_map<meshy::RoadId,RoadGpuMeshes> roadGpuMeshes;
std::unordered_map<meshy::RoadNodeId,std::vector<meshy::MeshHandle>> junctionGpuMeshes;

struct ImportedDraw {
    meshy::GameObject* object = nullptr;
    meshy::MeshHandle handle{};
    meshy::MeshData cpuMesh;
    meshy::Color baseColor{};
    float metallic = 0.0f;
    float roughness = 1.0f;
    meshy::Vec3 emissive{};
    std::vector<meshy::SkinInfluence> skin;
    std::vector<meshy::MorphTarget> morphTargets;
    std::vector<float> morphWeights;
    std::int32_t skinIndex = -1;
    meshy::MeshData baseMesh;
    meshy::TextureHandle baseColorTexture{};
    std::vector<std::uint8_t> encodedTexture;
    std::vector<std::uint8_t> texturePixels;
    std::uint32_t textureWidth = 0;
    std::uint32_t textureHeight = 0;
};
std::vector<ImportedDraw> importedDraws;
meshy::GltfAsset importedAsset;
meshy::Skeleton bindPoseSkeleton;
meshy::AnimationPlayer importedAnimation;
std::vector<meshy::GameObject*> importedNodes;
meshy::GameplayScriptSystem gameplayScripts;

meshy::MeshData makeEditorFloor(float extent) {
    meshy::MeshData mesh;
    const float y = -0.78f;
    mesh.vertices = {
        {{-extent,y,-extent},{0,1,0},{0,0}},
        {{ extent,y,-extent},{0,1,0},{1,0}},
        {{ extent,y, extent},{0,1,0},{1,1}},
        {{-extent,y, extent},{0,1,0},{0,1}}
    };
    mesh.indices = {0,2,1,0,3,2};
    return mesh;
}

meshy::MeshData makeEditorGrid(float extent, float spacing, float thickness) {
    meshy::MeshData mesh;
    const float y = -0.765f;
    auto addQuad = [&mesh, y](float x0, float z0, float x1, float z1, bool reverse) {
        const std::uint16_t base = static_cast<std::uint16_t>(mesh.vertices.size());
        mesh.vertices.push_back({{x0, y, z0}, {0, 1, 0}, {0, 0}});
        mesh.vertices.push_back({{x1, y, z0}, {0, 1, 0}, {1, 0}});
        mesh.vertices.push_back({{x1, y, z1}, {0, 1, 0}, {1, 1}});
        mesh.vertices.push_back({{x0, y, z1}, {0, 1, 0}, {0, 1}});
        if (reverse) {
            mesh.indices.insert(mesh.indices.end(), {
                static_cast<std::uint16_t>(base), static_cast<std::uint16_t>(base + 2),
                static_cast<std::uint16_t>(base + 1), static_cast<std::uint16_t>(base),
                static_cast<std::uint16_t>(base + 3), static_cast<std::uint16_t>(base + 2)});
        } else {
            mesh.indices.insert(mesh.indices.end(), {
                static_cast<std::uint16_t>(base), static_cast<std::uint16_t>(base + 1),
                static_cast<std::uint16_t>(base + 2), static_cast<std::uint16_t>(base),
                static_cast<std::uint16_t>(base + 2), static_cast<std::uint16_t>(base + 3)});
        }
    };
    const int count = static_cast<int>(std::floor(extent / spacing));
    for (int i = -count; i <= count; ++i) {
        const float p = static_cast<float>(i) * spacing;
        addQuad(-extent, p - thickness * 0.5f,
                extent, p + thickness * 0.5f, true);
        addQuad(p - thickness * 0.5f, -extent,
                p + thickness * 0.5f, extent, false);
    }
    return mesh;
}

meshy::MeshData makeEditorAxisX(float extent, float thickness) {
    meshy::MeshData mesh;
    const float y = -0.758f;
    mesh.vertices = {
        {{-extent,y,-thickness},{0,1,0},{0,0}},
        {{ extent,y,-thickness},{0,1,0},{1,0}},
        {{ extent,y, thickness},{0,1,0},{1,1}},
        {{-extent,y, thickness},{0,1,0},{0,1}}
    };
    mesh.indices = {0,2,1,0,3,2};
    return mesh;
}

meshy::MeshData makeEditorAxisZ(float extent, float thickness) {
    meshy::MeshData mesh;
    const float y = -0.757f;
    mesh.vertices = {
        {{-thickness,y,-extent},{0,1,0},{0,0}},
        {{-thickness,y, extent},{0,1,0},{1,0}},
        {{ thickness,y, extent},{0,1,0},{1,1}},
        {{ thickness,y,-extent},{0,1,0},{0,1}}
    };
    mesh.indices = {0,1,2,0,2,3};
    return mesh;
}


std::vector<meshy::MeshHandle> uploadRoadPart(const meshy::RoadMesh& source) {
    std::vector<meshy::MeshHandle> handles;
    if(!source.valid()) return handles;
    meshy::MeshData chunk;
    std::unordered_map<std::uint32_t,std::uint16_t> remap;
    auto flush=[&]() -> bool {
        if(chunk.vertices.empty()||chunk.indices.empty()) return true;
        const auto handle=renderer.createMesh(chunk);
        if(!handle) return false;
        handles.push_back(handle);
        chunk={}; remap.clear();
        return true;
    };
    for(std::size_t i=0;i+2<source.indices.size();i+=3) {
        const std::uint32_t tri[3]={source.indices[i],source.indices[i+1],source.indices[i+2]};
        std::size_t missing=0;
        for(std::uint32_t index:tri) {
            if(index>=source.vertices.size()) { for(auto h:handles) renderer.destroyMesh(h); return {}; }
            if(!remap.count(index)) ++missing;
        }
        if(chunk.vertices.size()+missing>65535U && !flush()) {
            for(auto h:handles) renderer.destroyMesh(h);
            return {};
        }
        for(std::uint32_t index:tri) {
            auto found=remap.find(index);
            if(found==remap.end()) {
                const auto& v=source.vertices[index];
                const auto local=static_cast<std::uint16_t>(chunk.vertices.size());
                chunk.vertices.push_back({v.position,v.normal,v.uv});
                found=remap.emplace(index,local).first;
            }
            chunk.indices.push_back(found->second);
        }
    }
    if(!flush()) { for(auto h:handles) renderer.destroyMesh(h); return {}; }
    return handles;
}
void clearRoadGpuMeshes() {
    for(auto& entry:roadGpuMeshes) {
        auto& m=entry.second;
        for(auto h:m.surface) if(h) renderer.destroyMesh(h);
        for(auto h:m.markings) if(h) renderer.destroyMesh(h);
        for(auto h:m.sidewalks) if(h) renderer.destroyMesh(h);
        for(auto h:m.barriers) if(h) renderer.destroyMesh(h);
        for(auto h:m.tunnel) if(h) renderer.destroyMesh(h);
    }
    for(auto& entry:junctionGpuMeshes) for(auto h:entry.second) if(h) renderer.destroyMesh(h);
    roadGpuMeshes.clear(); junctionGpuMeshes.clear();
}
bool uploadRoadNetworkMeshes() {
    clearRoadGpuMeshes();
    for(const auto& entry:roadNetwork.roads()) {
        const auto& road=entry.second;
        RoadGpuMeshes gpu;
        gpu.surface=uploadRoadPart(road.surface);
        gpu.markings=uploadRoadPart(road.markings);
        gpu.sidewalks=uploadRoadPart(road.sidewalks);
        gpu.barriers=uploadRoadPart(road.barriers);
        gpu.tunnel=uploadRoadPart(road.tunnelLining);
        if(road.surface.valid()&&gpu.surface.empty()) return false;
        roadGpuMeshes.emplace(entry.first,gpu);
    }
    for(const auto& entry:roadNetwork.nodes()) if(entry.second.intersectionSurface.valid()) {
        const auto handle=uploadRoadPart(entry.second.intersectionSurface);
        if(handle.empty()) return false;
        junctionGpuMeshes.emplace(entry.first,handle);
    }
    return true;
}
float terrainWorldHeight(float worldX,float worldZ) {
    if(!terrainCreated||!terrainObject||terrainField.width()<2||terrainField.height()<2) return 0.0f;
    const meshy::Vec3 origin=terrainObject->transform().worldPosition();
    const float gx=std::clamp((worldX-origin.x)/terrainCellSize,0.0f,static_cast<float>(terrainField.width()-1));
    const float gz=std::clamp((worldZ-origin.z)/terrainCellSize,0.0f,static_cast<float>(terrainField.height()-1));
    const auto x0=static_cast<std::uint32_t>(std::floor(gx)), z0=static_cast<std::uint32_t>(std::floor(gz));
    const auto x1=std::min(x0+1,terrainField.width()-1), z1=std::min(z0+1,terrainField.height()-1);
    const float tx=gx-static_cast<float>(x0), tz=gz-static_cast<float>(z0);
    const float a=terrainField.heightAt(x0,z0)*(1.0f-tx)+terrainField.heightAt(x1,z0)*tx;
    const float b=terrainField.heightAt(x0,z1)*(1.0f-tx)+terrainField.heightAt(x1,z1)*tx;
    return origin.y+a*(1.0f-tz)+b*tz;
}

meshy::Ray makeScreenRay(float sx,float sy,int vw,int vh) {
 const float w=static_cast<float>(std::max(1,vw)), h=static_cast<float>(std::max(1,vh));
 const float nx=sx/w*2.0f-1.0f, ny=1.0f-sy/h*2.0f;
 const float tangent=std::tan(meshy::radians(55.0f)*0.5f);
 const meshy::Vec3 f=camera.forward(), r=camera.right(), u=meshy::normalized(meshy::cross(r,f));
 return {camera.position(),meshy::normalized(f+r*(nx*tangent*w/h)+u*(ny*tangent))};
}

bool intersectTerrainTriangle(const meshy::Ray& ray, meshy::Vec3 a,
                              meshy::Vec3 b, meshy::Vec3 c, float& distance) {
    const meshy::Vec3 edge1 = b - a;
    const meshy::Vec3 edge2 = c - a;
    const meshy::Vec3 p = meshy::cross(ray.direction, edge2);
    const float determinant = meshy::dot(edge1, p);
    if (std::abs(determinant) < 1.0e-7f) return false;
    const float inverse = 1.0f / determinant;
    const meshy::Vec3 t = ray.origin - a;
    const float u = meshy::dot(t, p) * inverse;
    if (u < 0.0f || u > 1.0f) return false;
    const meshy::Vec3 q = meshy::cross(t, edge1);
    const float v = meshy::dot(ray.direction, q) * inverse;
    if (v < 0.0f || u + v > 1.0f) return false;
    const float hitDistance = meshy::dot(edge2, q) * inverse;
    if (hitDistance < 0.0f) return false;
    distance = hitDistance;
    return true;
}

bool terrainRaycast(const meshy::Ray& worldRay, float& gridX, float& gridZ) {
    if (!terrainCreated || !terrainObject || terrainMeshData.indices.empty()) return false;
    const meshy::Vec3 terrainPosition = terrainObject->transform().worldPosition();
    const meshy::Ray localRay{worldRay.origin - terrainPosition, worldRay.direction};
    float closest = std::numeric_limits<float>::max();
    meshy::Vec3 hitPoint{};
    const auto& indices = terrainMeshData.indices;
    const auto& vertices = terrainMeshData.vertices;
    for (std::size_t i = 0; i + 2 < indices.size(); i += 3) {
        const std::uint16_t ia = indices[i];
        const std::uint16_t ib = indices[i + 1];
        const std::uint16_t ic = indices[i + 2];
        if (ia >= vertices.size() || ib >= vertices.size() || ic >= vertices.size()) continue;
        float distance = 0.0f;
        if (intersectTerrainTriangle(localRay, vertices[ia].position,
                                     vertices[ib].position, vertices[ic].position,
                                     distance) && distance < closest) {
            closest = distance;
            hitPoint = localRay.origin + localRay.direction * distance;
        }
    }
    if (closest == std::numeric_limits<float>::max()) return false;
    gridX = hitPoint.x / terrainCellSize;
    gridZ = hitPoint.z / terrainCellSize;
    return gridX >= 0.0f && gridZ >= 0.0f &&
           gridX <= static_cast<float>(terrainField.width() - 1) &&
           gridZ <= static_cast<float>(terrainField.height() - 1);
}
bool gizmoHandleHit(const meshy::Ray& ray,meshy::Vec3 pivot) {
 const float tol=std::max(0.10f,meshy::length(camera.position()-pivot)*0.018f);
 if(gizmoOperation==meshy::GizmoOperation::Rotate) {
  const meshy::Vec3 axes[3]={{1,0,0},{0,1,0},{0,0,1}};
  for(auto axis:axes){meshy::Vec3 hit;if(meshy::intersectRayPlane(ray,pivot,axis,hit)&&std::abs(meshy::length(hit-pivot)-1.25f)<tol*2)return true;}
  return false;
 }
 if(gizmoConstraint==meshy::GizmoConstraint::X||gizmoConstraint==meshy::GizmoConstraint::Y||gizmoConstraint==meshy::GizmoConstraint::Z){
  const meshy::Vec3 axis=gizmoConstraint==meshy::GizmoConstraint::X?meshy::Vec3{1,0,0}:gizmoConstraint==meshy::GizmoConstraint::Y?meshy::Vec3{0,1,0}:meshy::Vec3{0,0,1};
  float a=0,t=0;if(!meshy::closestRayAxisPoint(ray,pivot,axis,a,t))return false;
  return a>0.35f&&a<2.2f&&meshy::length((pivot+axis*a)-(ray.origin+ray.direction*t))<tol;
 }
 const meshy::Vec3 n=gizmoConstraint==meshy::GizmoConstraint::XY?meshy::Vec3{0,0,1}:gizmoConstraint==meshy::GizmoConstraint::XZ?meshy::Vec3{0,1,0}:meshy::Vec3{1,0,0};
 meshy::Vec3 hit;if(!meshy::intersectRayPlane(ray,pivot,n,hit))return false;
 const auto d=hit-pivot;
 const float u=gizmoConstraint==meshy::GizmoConstraint::YZ?d.y:d.x;
 const float v=gizmoConstraint==meshy::GizmoConstraint::XY?d.y:d.z;
 return std::abs(u)>0.28f&&std::abs(u)<0.85f&&std::abs(v)>0.28f&&std::abs(v)<0.85f;
}

}

bool conformRoadsToTerrain() {
    if(roadNetwork.roads().empty()) return true;
    std::string error;
    if(!roadNetwork.rebuildAll(1.5f,terrainCreated?meshy::RoadNetwork::TerrainSampler(terrainWorldHeight):meshy::RoadNetwork::TerrainSampler{},&error)) return false;
    return uploadRoadNetworkMeshes();
}

extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeInit(JNIEnv*, jclass) {
    // GLSurfaceView may recreate its EGL context after a pause or surface loss.
    // Recreate GPU objects against the newly current context.
    if (renderer.isInitialized()) renderer.shutdown();
    cubeMesh = {};
    for (ImportedDraw& draw : importedDraws) {
        draw.handle = {};
        draw.baseColorTexture = {};
    }
    ready = false;

    if (!engine.initialize() || !renderer.initialize()) return;
    renderer.setDirectionalLight({-0.42f, 0.82f, 0.38f}, {1.0f, 0.93f, 0.82f},
                                 3.2f, {0.42f, 0.52f, 0.68f}, 0.24f);
    // The mixer is silent until gameplay queues a PCM clip.
    audioOutput.initialize();

    cubeMesh = renderer.createMesh(meshy::makeCubeMesh(1.5f));
    editorFloorMesh = renderer.createMesh(makeEditorFloor(500.0f));
    editorGridMesh = renderer.createMesh(makeEditorGrid(100.0f, 1.0f, 0.012f));
    editorXAxisMesh = renderer.createMesh(makeEditorAxisX(24.0f, 0.018f));
    editorZAxisMesh = renderer.createMesh(makeEditorAxisZ(24.0f, 0.018f));
    for (ImportedDraw& draw : importedDraws) {
        draw.handle = renderer.createMesh(draw.cpuMesh);
        if (draw.textureWidth && draw.textureHeight && !draw.texturePixels.empty())
            draw.baseColorTexture = renderer.createTexture2D(
                draw.textureWidth, draw.textureHeight, draw.texturePixels);
    }
    if (terrainCreated) terrainMesh = renderer.createMesh(terrainMeshData);
    if (!cubeMesh) {
        renderer.shutdown();
        return;
    }

    camera.setPosition({12.0f, 9.0f, 14.0f});
    camera.lookAt({0.0f, 0.0f, 0.0f});
    camera.setPerspective(55.0f, 1.0f, 0.1f, 2000.0f);

    if (!editor) editor = std::make_unique<meshy::Editor>(engine.application().scene());
    if (!editorHistory) editorHistory = std::make_unique<meshy::EditorHistory>(engine.application().scene());
    editor->select(nullptr);
    elapsedSeconds = 0.0f;
    previousFrame = std::chrono::steady_clock::now();
    ready = true;
    if(!roadNetwork.roads().empty()) uploadRoadNetworkMeshes();
}

extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeResize(JNIEnv*, jclass, jint width, jint height) {
    renderer.resize(width, height);
    const float aspect = static_cast<float>(width > 0 ? width : 1) /
                         static_cast<float>(height > 0 ? height : 1);
    camera.setPerspective(55.0f, aspect, 0.1f, 2000.0f);
}

extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeRender(JNIEnv*, jclass) {
    if (!ready) return;

    const auto now = std::chrono::steady_clock::now();
    float frameDelta = std::chrono::duration<float>(now - previousFrame).count();
    previousFrame = now;
    if (frameDelta <= 0.0f || frameDelta > 0.25f) frameDelta = 1.0f / 60.0f;
    if (playing) {
        engine.update(frameDelta);
        gameplayScripts.dispatchPhysicsEvents(engine.application().scene(),
            engine.application().physics(), frameDelta);
        gameplayScripts.update(engine.application().scene(), frameDelta);
        elapsedSeconds += frameDelta;
        if (!importedAsset.animations.empty() && importedAnimation.playing()) {
            importedAnimation.update(frameDelta, importedAsset.skeleton);
            for (std::size_t i = 0; i < importedNodes.size() &&
                                    i < importedAsset.skeleton.bones.size(); ++i) {
                const meshy::Bone& bone = importedAsset.skeleton.bones[i];
                importedNodes[i]->transform().setPosition(bone.translation);
                importedNodes[i]->transform().setRotation(bone.rotation);
                importedNodes[i]->transform().setScale(bone.scale);
            }
        }
        for (ImportedDraw& draw : importedDraws) {
            draw.cpuMesh = draw.baseMesh;
            if (!draw.morphTargets.empty()) {
                std::string deformationError;
                if (!meshy::applyMorphTargets(draw.cpuMesh.vertices,
                        draw.morphTargets, draw.morphWeights, &deformationError)) continue;
            }
            if (draw.skinIndex >= 0 && !draw.skin.empty()) {
                std::vector<meshy::Mat4> palette;
                std::string deformationError;
                if (importedAsset.buildSkinPalette(
                        static_cast<std::size_t>(draw.skinIndex), palette, &deformationError) &&
                    meshy::applySkinning(draw.cpuMesh.vertices, draw.skin, palette,
                                         &deformationError)) {
                    renderer.updateMesh(draw.handle, draw.cpuMesh);
                }
            } else if (!draw.morphTargets.empty()) {
                renderer.updateMesh(draw.handle, draw.cpuMesh);
            }
        }
    }

    renderer.beginFrame(0.30f, 0.40f, 0.53f, 1.0f);
    if (editorFloorMesh) renderer.drawMeshPbr(editorFloorMesh, camera.viewProjection(),
        meshy::Mat4::identity(), camera.position(), {0.22f, 0.25f, 0.29f, 1.0f}, 0.0f, 0.96f);
    if (editorGridMesh) renderer.drawMeshPbr(editorGridMesh, camera.viewProjection(),
        meshy::Mat4::identity(), camera.position(), {0.31f, 0.36f, 0.43f, 1.0f}, 0.0f, 0.95f);
    if (editorXAxisMesh) renderer.drawMeshPbr(editorXAxisMesh, camera.viewProjection(),
        meshy::Mat4::identity(), camera.position(), {0.82f, 0.19f, 0.16f, 1.0f}, 0.0f, 0.8f);
    if (editorZAxisMesh) renderer.drawMeshPbr(editorZAxisMesh, camera.viewProjection(),
        meshy::Mat4::identity(), camera.position(), {0.16f, 0.42f, 0.88f, 1.0f}, 0.0f, 0.8f);
    for (const auto& object : engine.application().scene().objects()) {
        if (!object || !object->active() || object.get() == terrainObject) continue;
        const bool selected = editor && editor->selected() == object.get();
        const auto imported = std::find_if(importedDraws.begin(), importedDraws.end(),
            [&object](const ImportedDraw& draw) { return draw.object == object.get(); });
        if (imported != importedDraws.end()) continue;
        const meshy::Color tint = selected
            ? meshy::Color{1.0f, 0.72f, 0.22f, 1.0f}
            : meshy::Color{0.78f, 0.84f, 0.94f, 1.0f};
        renderer.drawMeshPbr(cubeMesh, camera.viewProjection(),
                             object->transform().worldMatrix(), camera.position(),
                             tint, 0.12f, 0.48f);
    }
    if (terrainCreated && terrainMesh && terrainObject && terrainObject->active()) {
        renderer.drawMeshPbr(terrainMesh, camera.viewProjection(),
            terrainObject->transform().worldMatrix(), camera.position(),
            {0.28f, 0.48f, 0.24f, 1.0f}, 0.0f, 0.92f);
    }
    for(const auto& entry:roadGpuMeshes) {
        const auto& gpu=entry.second;
        for(auto h:gpu.surface) renderer.drawMeshPbr(h,camera.viewProjection(),meshy::Mat4::identity(),camera.position(),{0.105f,0.11f,0.12f,1},0.0f,0.94f);
        for(auto h:gpu.sidewalks) renderer.drawMeshPbr(h,camera.viewProjection(),meshy::Mat4::identity(),camera.position(),{0.42f,0.42f,0.40f,1},0.0f,0.9f);
        for(auto h:gpu.markings) renderer.drawMeshPbr(h,camera.viewProjection(),meshy::Mat4::identity(),camera.position(),{0.95f,0.82f,0.28f,1},0.0f,0.7f);
        for(auto h:gpu.barriers) renderer.drawMeshPbr(h,camera.viewProjection(),meshy::Mat4::identity(),camera.position(),{0.65f,0.66f,0.68f,1},0.25f,0.6f);
        for(auto h:gpu.tunnel) renderer.drawMeshPbr(h,camera.viewProjection(),meshy::Mat4::identity(),camera.position(),{0.38f,0.39f,0.40f,1},0.0f,0.85f);
    }
    for(const auto& entry:junctionGpuMeshes) for(auto h:entry.second)
        renderer.drawMeshPbr(h,camera.viewProjection(),meshy::Mat4::identity(),camera.position(),{0.13f,0.14f,0.15f,1},0.0f,0.92f);
    for (const ImportedDraw& draw : importedDraws) {
        if (!draw.object || !draw.object->active() || !draw.handle) continue;
        const bool selected = editor && editor->selected() == draw.object;
        meshy::Color tint = draw.baseColor;
        if (selected) {
            tint.r = std::min(1.0f, tint.r * 1.18f);
            tint.g = std::min(1.0f, tint.g * 1.12f);
        }
        renderer.drawMeshPbr(draw.handle, camera.viewProjection(),
                             draw.object->transform().worldMatrix(), camera.position(),
                             tint, draw.metallic, draw.roughness,
                             draw.baseColorTexture, draw.emissive);
    }

    if (editor && editor->selected() && !playing) {
        const meshy::Vec3 pivot=editor->selected()->transform().worldPosition();
        const meshy::Color colors[3]={{0.96f,0.18f,0.16f,1},{0.22f,0.92f,0.28f,1},{0.20f,0.48f,1.0f,1}};
        const meshy::Vec3 axes[3]={{1,0,0},{0,1,0},{0,0,1}};
        if (gizmoOperation==meshy::GizmoOperation::Rotate) {
            for(int axis=0;axis<3;++axis) for(int i=0;i<24;++i) {
                const float a=static_cast<float>(i)*2.0f*meshy::kPi/24.0f;
                const float b=static_cast<float>(i+1)*2.0f*meshy::kPi/24.0f;
                auto point=[&](float angle) {
                    if(axis==0)return pivot+meshy::Vec3{0,std::cos(angle)*1.25f,std::sin(angle)*1.25f};
                    if(axis==1)return pivot+meshy::Vec3{std::cos(angle)*1.25f,0,std::sin(angle)*1.25f};
                    return pivot+meshy::Vec3{std::cos(angle)*1.25f,std::sin(angle)*1.25f,0};
                };
                const meshy::Vec3 center=(point(a)+point(b))*0.5f;
                const meshy::Mat4 segment=meshy::compose(center,{0,0,0},{0.035f,0.035f,0.035f});
                renderer.drawMeshPbr(cubeMesh,camera.viewProjection(),segment,camera.position(),colors[axis],0.0f,0.55f);
            }
        } else {
            for(int axis=0;axis<3;++axis) {
                const meshy::Vec3 rotation=axis==0?meshy::Vec3{0,90,0}:axis==1?meshy::Vec3{90,0,0}:meshy::Vec3{};
                const meshy::Mat4 bar=meshy::compose(pivot+axes[axis]*0.72f,rotation,{0.045f,0.045f,0.96f});
                renderer.drawMeshPbr(cubeMesh,camera.viewProjection(),bar,camera.position(),colors[axis],0.0f,0.55f);
                const meshy::Mat4 tip=meshy::compose(pivot+axes[axis]*1.48f,{}, {0.13f,0.13f,0.13f});
                renderer.drawMeshPbr(cubeMesh,camera.viewProjection(),tip,camera.position(),colors[axis],0.0f,0.45f);
            }
            for(int plane=0;plane<3;++plane) {
                meshy::Vec3 offset=plane==0?meshy::Vec3{0.48f,0.48f,0}:plane==1?meshy::Vec3{0.48f,0,0.48f}:meshy::Vec3{0,0.48f,0.48f};
                const meshy::Mat4 handle=meshy::compose(pivot+offset,{}, {0.17f,0.17f,0.17f});
                renderer.drawMeshPbr(cubeMesh,camera.viewProjection(),handle,camera.position(),{0.95f,0.78f,0.18f,1},0.0f,0.55f);
            }
        }
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeShutdown(JNIEnv*, jclass) {
    ready = false;
    audioOutput.shutdown();
    clearRoadGpuMeshes();
    roadNetwork = meshy::RoadNetwork{};
    roadControlPoints.clear(); roadDrawing=false;
    if (currentAudioVoice) audioEngine.stop(currentAudioVoice);
    currentAudioVoice = {};
    editorHistory.reset();
    editor.reset();
    playing = false;
    cubeObject = nullptr;
    if (cubeMesh) renderer.destroyMesh(cubeMesh);
    if (terrainMesh) renderer.destroyMesh(terrainMesh);
    if (editorGridMesh) renderer.destroyMesh(editorGridMesh);
    if (editorFloorMesh) renderer.destroyMesh(editorFloorMesh);
    if (editorXAxisMesh) renderer.destroyMesh(editorXAxisMesh);
    if (editorZAxisMesh) renderer.destroyMesh(editorZAxisMesh);
    cubeMesh = {};
    terrainMesh = {};
    editorGridMesh = {};
    editorFloorMesh = {};
    editorXAxisMesh = {};
    editorZAxisMesh = {};
    terrainObject = nullptr;
    terrainCreated = false;
    terrainMeshData = {};
    terrainField = {};
    terrainEditor.reset();
    for (ImportedDraw& draw : importedDraws) {
        if (draw.handle) renderer.destroyMesh(draw.handle);
    }
    importedDraws.clear();
    importedNodes.clear();
    importedAsset = {};
    bindPoseSkeleton = {};
    importedAnimation.stop();
    gameplayScripts.clear();
    renderer.shutdown();
    engine.shutdown();
}


extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeAddCube(JNIEnv*, jclass) {
    if (!ready || !editor) return;
    meshy::GameObject& object = editor->createObject(
        "Cube " + std::to_string(engine.application().scene().objects().size()));
    object.transform().setPosition({nextObjectOffset, 0.0f, 0.0f});
    nextObjectOffset += 1.8f;
    editor->select(&object);
    engine.application().scene().synchronizeEcs();
}

extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeAddCharacter(JNIEnv*, jclass) {
    if (!ready || !editor) return;
    meshy::CharacterAssetSettings settings;
    auto& object = meshy::AssetFactory::createCharacter(
        engine.application().scene(), "Character " + std::to_string(engine.application().scene().objects().size()), settings);
    object.transform().setPosition({nextObjectOffset, 0.9f, 0.0f});
    nextObjectOffset += 2.0f;
    editor->select(&object);
}

extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeAddVehicle(JNIEnv*, jclass) {
    if (!ready || !editor) return;
    meshy::VehicleAssetSettings settings;
    settings.playerControlled = true;
    auto& object = meshy::AssetFactory::createVehicle(
        engine.application().scene(), "Vehicle " + std::to_string(engine.application().scene().objects().size()), settings);
    object.transform().setPosition({nextObjectOffset, 0.85f, 0.0f});
    engine.application().scene().registry().get<meshy::VehicleComponent>(object.entity()).state.position =
        object.transform().position();
    nextObjectOffset += 3.5f;
    editor->select(&object);
}

extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeAddProp(JNIEnv*, jclass) {
    if (!ready || !editor) return;
    meshy::PropAssetSettings settings;
    settings.physics.mass = 12.0f;
    settings.physics.interactive = true;
    settings.physics.staticCollider = false;
    auto& object = meshy::AssetFactory::createProp(
        engine.application().scene(), "Physics Prop " + std::to_string(engine.application().scene().objects().size()), settings);
    object.transform().setPosition({nextObjectOffset, 1.0f, 0.0f});
    nextObjectOffset += 1.8f;
    editor->select(&object);
}

extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeSetCharacterInput(JNIEnv*, jclass, jfloat x, jfloat z,
                                                            jboolean jump, jboolean sprint) {
    if (!ready || !editor || !editor->selected()) return;
    engine.application().setCharacterInput(editor->selected()->entity(),
        {x, 0.0f, z}, jump == JNI_TRUE, sprint == JNI_TRUE);
}

extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeSetVehicleInput(JNIEnv*, jclass, jfloat throttle,
                                                          jfloat brake, jfloat steering,
                                                          jfloat handbrake) {
    if (!ready || !editor || !editor->selected()) return;
    engine.application().setVehicleInput(editor->selected()->entity(),
        {throttle, brake, steering, handbrake});
}

extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeSelectNext(JNIEnv*, jclass) {
    if (!ready || !editor) return;
    const auto& objects = engine.application().scene().objects();
    if (objects.empty()) { editor->select(nullptr); return; }
    meshy::GameObject* current = editor->selected();
    std::size_t index = 0;
    for (std::size_t i = 0; i < objects.size(); ++i) {
        if (objects[i].get() == current) { index = (i + 1) % objects.size(); break; }
    }
    editor->select(objects[index].get());
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_meshy_engine_NativeBridge_nativeSelectedName(JNIEnv* env, jclass) {
    if (!editor || !editor->selected()) return env->NewStringUTF("No object selected");
    return env->NewStringUTF(editor->selected()->name().c_str());
}

extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeMoveSelected(
    JNIEnv*, jclass, jfloat x, jfloat y, jfloat z) {
    if (!ready || !editor || !editorHistory || !editor->selected()) return;
    meshy::GameObject* object = editor->selected();
    const meshy::Transform& t = object->transform();
    editorHistory->setTransform(object->entity(), {
        t.position() + meshy::Vec3{x, y, z}, t.rotation(), t.scale()
    });
}

extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeRotateSelected(
    JNIEnv*, jclass, jfloat x, jfloat y, jfloat z) {
    if (!ready || !editor || !editorHistory || !editor->selected()) return;
    meshy::GameObject* object = editor->selected();
    const meshy::Transform& t = object->transform();
    editorHistory->setTransform(object->entity(), {
        t.position(), t.rotation() + meshy::Vec3{x, y, z}, t.scale()
    });
}

extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeScaleSelected(
    JNIEnv*, jclass, jfloat x, jfloat y, jfloat z) {
    if (!ready || !editor || !editorHistory || !editor->selected()) return;
    meshy::GameObject* object = editor->selected();
    const meshy::Transform& t = object->transform();
    editorHistory->setTransform(object->entity(), {
        t.position(), t.rotation(),
        {t.scale().x * x, t.scale().y * y, t.scale().z * z}
    });
}

extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeUndo(JNIEnv*, jclass) {
    if (editorHistory) editorHistory->undo();
}

extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeRedo(JNIEnv*, jclass) {
    if (editorHistory) editorHistory->redo();
}

extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeSetPlaying(JNIEnv*, jclass, jboolean value) {
    playing = value == JNI_TRUE;
    if (playing && !importedAsset.animations.empty()) {
        importedAnimation.play(&importedAsset.animations.front(), true);
    } else {
        importedAnimation.stop();
        importedAsset.skeleton = bindPoseSkeleton;
        for (std::size_t i = 0; i < importedNodes.size() &&
                                i < bindPoseSkeleton.bones.size(); ++i) {
            const meshy::Bone& bone = bindPoseSkeleton.bones[i];
            importedNodes[i]->transform().setPosition(bone.translation);
            importedNodes[i]->transform().setRotation(bone.rotation);
            importedNodes[i]->transform().setScale(bone.scale);
        }
    }
}


extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeCameraGesture(
    JNIEnv*, jclass, jfloat orbitX, jfloat orbitY,
    jfloat panX, jfloat panY, jfloat zoomDelta) {
    if (!ready || gizmoDrag.active()) return;

    meshy::Vec3 offset = camera.position() - camera.target();
    float radius = meshy::length(offset);
    if (!std::isfinite(radius) || radius < 0.05f) radius = 0.05f;

    float yaw = std::atan2(offset.x, offset.z);
    float pitch = std::asin(std::clamp(offset.y / radius, -1.0f, 1.0f));
    yaw -= orbitX * 6.28318530718f;
    pitch = std::clamp(pitch - orbitY * 4.0f, -1.48f, 1.48f);
    radius = std::clamp(radius * std::exp(-zoomDelta), 0.35f, 250.0f);

    const float cp = std::cos(pitch);
    offset = {
        std::sin(yaw) * cp * radius,
        std::sin(pitch) * radius,
        std::cos(yaw) * cp * radius
    };

    meshy::Vec3 right = meshy::normalized(meshy::cross(
        meshy::normalized(-offset), meshy::Vec3{0.0f, 1.0f, 0.0f}));
    meshy::Vec3 up = meshy::normalized(meshy::cross(right,
        meshy::normalized(-offset)));
    const float panScale = radius * 2.0f;
    const meshy::Vec3 pan = right * (-panX * panScale) +
                            up * (panY * panScale);
    const meshy::Vec3 target = camera.target() + pan;
    camera.setTarget(target);
    camera.setPosition(target + offset);
}

extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeTouch(
    JNIEnv*, jclass, jfloat screenX, jfloat screenY, jint viewportWidth, jint viewportHeight) {
    if (!ready || !editor || viewportWidth <= 0 || viewportHeight <= 0) return;

    const meshy::Ray ray=makeScreenRay(screenX,screenY,viewportWidth,viewportHeight);
    const meshy::Vec3 direction=ray.direction;
    const meshy::Vec3 origin=ray.origin;

    float closest = std::numeric_limits<float>::max();
    meshy::GameObject* picked = nullptr;
    for (const auto& object : engine.application().scene().objects()) {
        if (!object) continue;

        meshy::Bounds3 localBounds;
        const auto imported = std::find_if(importedDraws.begin(), importedDraws.end(),
            [&object](const ImportedDraw& draw) { return draw.object == object.get(); });
        if (imported != importedDraws.end()) {
            localBounds = meshy::calculateBounds(imported->baseMesh.vertices);
        } else if (object.get() == terrainObject) {
            localBounds = meshy::calculateBounds(terrainMeshData.vertices);
        } else {
            localBounds = {{-0.75f,-0.75f,-0.75f},{0.75f,0.75f,0.75f},true};
        }
        if (!localBounds.valid) continue;

        const meshy::Mat4 world = object->transform().worldMatrix();
        meshy::Vec3 minimum{
            std::numeric_limits<float>::max(),
            std::numeric_limits<float>::max(),
            std::numeric_limits<float>::max()};
        meshy::Vec3 maximum{
            -std::numeric_limits<float>::max(),
            -std::numeric_limits<float>::max(),
            -std::numeric_limits<float>::max()};
        for (unsigned mask = 0; mask < 8; ++mask) {
            const meshy::Vec3 corner{
                (mask & 1U) ? localBounds.maximum.x : localBounds.minimum.x,
                (mask & 2U) ? localBounds.maximum.y : localBounds.minimum.y,
                (mask & 4U) ? localBounds.maximum.z : localBounds.minimum.z};
            const meshy::Vec3 point = meshy::transformPoint(world, corner);
            minimum = meshy::componentMin(minimum, point);
            maximum = meshy::componentMax(maximum, point);
        }

        const float o[3] = {origin.x, origin.y, origin.z};
        const float d[3] = {direction.x, direction.y, direction.z};
        const float lo[3] = {minimum.x, minimum.y, minimum.z};
        const float hi[3] = {maximum.x, maximum.y, maximum.z};
        float entry = 0.0f;
        float exit = std::numeric_limits<float>::max();
        bool hit = true;
        for (int axis = 0; axis < 3; ++axis) {
            if (std::abs(d[axis]) < 1.0e-7f) {
                if (o[axis] < lo[axis] || o[axis] > hi[axis]) {
                    hit = false;
                    break;
                }
                continue;
            }
            float a = (lo[axis] - o[axis]) / d[axis];
            float b = (hi[axis] - o[axis]) / d[axis];
            if (a > b) std::swap(a, b);
            entry = std::max(entry, a);
            exit = std::min(exit, b);
            if (entry > exit) { hit = false; break; }
        }
        if (hit && exit >= 0.0f && entry < closest) {
            closest = entry;
            picked = object.get();
        }
    }
    editor->select(picked);
}



bool decodeAndroidImage(JNIEnv* env, const std::vector<std::uint8_t>& encoded,
                        std::uint32_t& width, std::uint32_t& height,
                        std::vector<std::uint8_t>& rgba) {
    if (encoded.empty()) return false;
    jclass activityClass = env->FindClass("com/meshy/engine/MainActivity");
    if (!activityClass) { env->ExceptionClear(); return false; }
    jmethodID decoder = env->GetStaticMethodID(activityClass,
        "decodeImageToArgb", "([B)[I");
    if (!decoder) { env->ExceptionClear(); env->DeleteLocalRef(activityClass); return false; }
    jbyteArray input = env->NewByteArray(static_cast<jsize>(encoded.size()));
    if (!input) { env->DeleteLocalRef(activityClass); return false; }
    env->SetByteArrayRegion(input, 0, static_cast<jsize>(encoded.size()),
        reinterpret_cast<const jbyte*>(encoded.data()));
    jintArray decoded = static_cast<jintArray>(
        env->CallStaticObjectMethod(activityClass, decoder, input));
    env->DeleteLocalRef(input);
    env->DeleteLocalRef(activityClass);
    if (env->ExceptionCheck()) { env->ExceptionClear(); return false; }
    if (!decoded) return false;
    const jsize count = env->GetArrayLength(decoded);
    if (count < 3) { env->DeleteLocalRef(decoded); return false; }
    std::vector<jint> pixels(static_cast<std::size_t>(count));
    env->GetIntArrayRegion(decoded, 0, count, pixels.data());
    env->DeleteLocalRef(decoded);
    if (env->ExceptionCheck()) { env->ExceptionClear(); return false; }
    const std::uint32_t w = static_cast<std::uint32_t>(pixels[0]);
    const std::uint32_t h = static_cast<std::uint32_t>(pixels[1]);
    if (w == 0 || h == 0 || static_cast<std::uint64_t>(w) * h !=
            static_cast<std::uint64_t>(count - 2)) return false;
    std::vector<std::uint8_t> result(static_cast<std::size_t>(w) * h * 4U);
    for (std::size_t i = 0; i < static_cast<std::size_t>(w) * h; ++i) {
        const std::uint32_t argb = static_cast<std::uint32_t>(pixels[i + 2]);
        result[i * 4] = static_cast<std::uint8_t>((argb >> 16U) & 0xffU);
        result[i * 4 + 1] = static_cast<std::uint8_t>((argb >> 8U) & 0xffU);
        result[i * 4 + 2] = static_cast<std::uint8_t>(argb & 0xffU);
        result[i * 4 + 3] = static_cast<std::uint8_t>((argb >> 24U) & 0xffU);
    }
    width = w;
    height = h;
    rgba = std::move(result);
    return true;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_meshy_engine_NativeBridge_nativeImportGlb(
    JNIEnv* env, jclass, jstring javaPath) {
    if (!ready || !javaPath) return env->NewStringUTF("Engine is not ready");
    const char* rawPath = env->GetStringUTFChars(javaPath, nullptr);
    if (!rawPath) return env->NewStringUTF("Could not read file path");
    const std::string path(rawPath);
    env->ReleaseStringUTFChars(javaPath, rawPath);

    meshy::GltfAsset asset;
    std::string error;
    if (!meshy::GltfImporter::loadFile(path, asset, &error)) {
        return env->NewStringUTF(error.c_str());
    }

    auto& scene = engine.application().scene();

    // The first Android import workflow keeps one active imported model.
    for (ImportedDraw& draw : importedDraws) {
        if (draw.handle) renderer.destroyMesh(draw.handle);
        if (draw.baseColorTexture) renderer.destroyTexture(draw.baseColorTexture);
    }
    importedDraws.clear();
    for (auto it = importedNodes.rbegin(); it != importedNodes.rend(); ++it)
        scene.removeObject(*it);
    importedNodes.clear();
    importedAnimation.stop();

    importedAsset = std::move(asset);
    bindPoseSkeleton = importedAsset.skeleton;
    std::vector<meshy::GameObject*> objects;
    objects.reserve(importedAsset.nodes.size());
    for (std::size_t i = 0; i < importedAsset.nodes.size(); ++i) {
        const meshy::GltfNode& node = importedAsset.nodes[i];
        meshy::GameObject& object = scene.createObject(node.name);
        object.transform().setPosition(node.translation);
        object.transform().setRotation(node.rotation);
        object.transform().setScale(node.scale);
        objects.push_back(&object);
        importedNodes.push_back(&object);
    }
    for (std::size_t i = 0; i < importedAsset.nodes.size(); ++i) {
        const std::int32_t parent = importedAsset.nodes[i].parent;
        if (parent >= 0 && static_cast<std::size_t>(parent) < objects.size()) {
            if (!objects[i]->setParent(objects[static_cast<std::size_t>(parent)]))
                return env->NewStringUTF("Imported node hierarchy contains an invalid parent cycle");
        }
    }

    std::size_t createdMeshes = 0;
    for (std::size_t nodeIndex = 0; nodeIndex < importedAsset.nodes.size(); ++nodeIndex) {
        const meshy::GltfNode& node = importedAsset.nodes[nodeIndex];
        if (node.mesh < 0) continue;
        for (const meshy::GltfPrimitive& primitive : importedAsset.primitives) {
            if (primitive.sourceMeshIndex != static_cast<std::uint32_t>(node.mesh)) continue;
            ImportedDraw draw;
            draw.object = objects[nodeIndex];
            draw.cpuMesh = primitive.mesh;
            draw.baseMesh = primitive.mesh;
            draw.skin = primitive.skin;
            draw.morphTargets = primitive.morphTargets;
            draw.morphWeights.assign(draw.morphTargets.size(), 0.0f);
            draw.skinIndex = node.skin;
            if (primitive.materialIndex >= 0 &&
                static_cast<std::size_t>(primitive.materialIndex) < importedAsset.materials.size()) {
                const meshy::GltfMaterial& sourceMaterial =
                    importedAsset.materials[static_cast<std::size_t>(primitive.materialIndex)];
                const meshy::PbrMaterial& material = sourceMaterial.pbr;
                draw.baseColor = {material.baseColor.x, material.baseColor.y,
                                  material.baseColor.z, material.alpha};
                draw.metallic = material.metallic;
                draw.roughness = material.roughness;
                draw.emissive = material.emissive;
                const std::int32_t imageIndex = sourceMaterial.baseColorImage;
                if (imageIndex >= 0 &&
                    static_cast<std::size_t>(imageIndex) < importedAsset.images.size()) {
                    const auto& image = importedAsset.images[static_cast<std::size_t>(imageIndex)];
                    draw.encodedTexture = image.encodedBytes;
                    if (!decodeAndroidImage(env, draw.encodedTexture,
                            draw.textureWidth, draw.textureHeight, draw.texturePixels))
                        draw.encodedTexture.clear();
                }
            } else {
                draw.baseColor = {0.72f, 0.76f, 0.82f, 1.0f};
            }
            draw.handle = renderer.createMesh(draw.cpuMesh);
            if (!draw.handle)
                return env->NewStringUTF("Could not upload an imported mesh to the renderer");
            if (draw.textureWidth && draw.textureHeight && !draw.texturePixels.empty()) {
                draw.baseColorTexture = renderer.createTexture2D(
                    draw.textureWidth, draw.textureHeight, draw.texturePixels);
            }
            importedDraws.push_back(std::move(draw));
            ++createdMeshes;
        }
    }

    if (createdMeshes == 0) {
        for (const meshy::GltfPrimitive& primitive : importedAsset.primitives) {
            meshy::GameObject& object = scene.createObject("Imported mesh");
            importedNodes.push_back(&object);
            ImportedDraw draw;
            draw.object = &object;
            draw.cpuMesh = primitive.mesh;
            draw.baseMesh = primitive.mesh;
            draw.skin = primitive.skin;
            draw.morphTargets = primitive.morphTargets;
            draw.morphWeights.assign(draw.morphTargets.size(), 0.0f);
            draw.baseColor = {0.72f, 0.76f, 0.82f, 1.0f};
            draw.handle = renderer.createMesh(draw.cpuMesh);
            if (!draw.handle)
                return env->NewStringUTF("Could not upload an imported mesh to the renderer");
            importedDraws.push_back(std::move(draw));
            ++createdMeshes;
        }
    }

    if (!objects.empty() && editor) editor->select(objects.front());
    scene.synchronizeEcs();
    const std::string result = "Imported " + std::to_string(importedAsset.nodes.size()) +
        " nodes and " + std::to_string(createdMeshes) +
        " mesh primitives. Play starts the first supported animation.";
    return env->NewStringUTF(result.c_str());
}


extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeCreateTerrain(JNIEnv*, jclass) {
    if (!ready || !editor) return;
    if (terrainObject) {
        engine.application().scene().removeObject(terrainObject);
        terrainObject = nullptr;
    }
    if (terrainMesh) renderer.destroyMesh(terrainMesh);
    terrainStrokeActive = false;
    if (!terrainField.create(129, 129, terrainCellSize)) return;
    terrainEditor = std::make_unique<meshy::TerrainEditor>(terrainField);
    terrainMeshData = terrainField.buildMesh();
    terrainMesh = renderer.createMesh(terrainMeshData);
    if (!terrainMesh) return;
    terrainObject = &engine.application().scene().createObject("Terrain");
    terrainObject->transform().setPosition({-32.0f, 0.0f, -32.0f});
    terrainCreated = true;
    conformRoadsToTerrain();
    editor->select(terrainObject);
    engine.application().scene().synchronizeEcs();
}

extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeRoadBegin(JNIEnv*, jclass) {
    if(!ready) return;
    roadControlPoints.clear(); roadDrawing=true;
}
extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeRoadCancel(JNIEnv*, jclass) {
    roadControlPoints.clear(); roadDrawing=false;
}
extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeRoadSetStyle(JNIEnv*, jclass, jint kind, jint structure) {
    if(kind>=0&&kind<=4) roadKind=static_cast<meshy::RoadKind>(kind);
    if(structure>=0&&structure<=2) roadStructure=static_cast<meshy::RoadStructure>(structure);
}
extern "C" JNIEXPORT jboolean JNICALL
Java_com_meshy_engine_NativeBridge_nativeRoadAddPoint(JNIEnv*, jclass,jfloat sx,jfloat sy,jint width,jint height) {
    if(!ready||!roadDrawing||width<=0||height<=0) return JNI_FALSE;
    const meshy::Ray ray=makeScreenRay(sx,sy,width,height);
    meshy::Vec3 point{};
    if(terrainCreated) {
        float gx=0,gz=0;
        if(!terrainRaycast(ray,gx,gz)) return JNI_FALSE;
        const auto ix=static_cast<std::uint32_t>(std::clamp(std::lround(gx),0L,static_cast<long>(terrainField.width()-1)));
        const auto iz=static_cast<std::uint32_t>(std::clamp(std::lround(gz),0L,static_cast<long>(terrainField.height()-1)));
        const meshy::Vec3 origin=terrainObject->transform().worldPosition();
        point={origin.x+gx*terrainCellSize,origin.y+terrainField.heightAt(ix,iz)+0.06f,origin.z+gz*terrainCellSize};
    } else if(!meshy::intersectRayPlane(ray,{0,0,0},{0,1,0},point)) return JNI_FALSE;
    if(!roadControlPoints.empty()&&meshy::length(point-roadControlPoints.back())<2.0f) return JNI_FALSE;
    roadControlPoints.push_back(point);
    return JNI_TRUE;
}
extern "C" JNIEXPORT jstring JNICALL
Java_com_meshy_engine_NativeBridge_nativeRoadFinish(JNIEnv* env,jclass) {
    if(!ready||!roadDrawing) return env->NewStringUTF("Road editor is not active");
    roadDrawing=false;
    if(roadControlPoints.size()<2) { roadControlPoints.clear(); return env->NewStringUTF("Add at least two road points"); }
    meshy::RoadSpline spline; spline.controlPoints=roadControlPoints;
    meshy::RoadSettings settings; settings.kind=roadKind; settings.structure=roadStructure;
    switch(roadKind) {
        case meshy::RoadKind::Local: settings.lanesForward=1; settings.lanesBackward=1; settings.laneWidth=3.5f; settings.width=7.0f; settings.speedLimit=13.9f; break;
        case meshy::RoadKind::Arterial: settings.lanesForward=2; settings.lanesBackward=2; settings.laneWidth=3.5f; settings.width=14.0f; settings.speedLimit=19.4f; break;
        case meshy::RoadKind::Highway: settings.lanesForward=3; settings.lanesBackward=3; settings.laneWidth=3.6f; settings.width=21.6f; settings.speedLimit=33.3f; settings.shoulderWidth=1.5f; break;
        case meshy::RoadKind::Alley: settings.lanesForward=1; settings.lanesBackward=1; settings.laneWidth=2.8f; settings.width=5.6f; settings.speedLimit=8.3f; settings.sidewalks=false; break;
        case meshy::RoadKind::Pedestrian: settings.lanesForward=1; settings.lanesBackward=0; settings.laneWidth=3.0f; settings.width=3.0f; settings.speedLimit=2.0f; settings.sidewalks=false; settings.centerLine=false; settings.laneMarkings=false; settings.barriers=false; settings.surface=meshy::RoadSurface::Concrete; break;
    }
    settings.sidewalks=settings.sidewalks&&roadStructure==meshy::RoadStructure::Ground;
    std::string error;
    const meshy::RoadId id=roadNetwork.addRoad(spline,settings,&error);
    roadControlPoints.clear();
    if(!id) return env->NewStringUTF(error.c_str());
    if(!roadNetwork.rebuildAll(1.5f,terrainCreated?meshy::RoadNetwork::TerrainSampler(terrainWorldHeight):meshy::RoadNetwork::TerrainSampler{},&error)) {
        roadNetwork.removeRoad(id); uploadRoadNetworkMeshes(); return env->NewStringUTF(error.c_str());
    }
    if(!uploadRoadNetworkMeshes()) return env->NewStringUTF("Road built, but renderer could not upload its geometry");
    const std::string result="Built road #"+std::to_string(id)+" with connected lanes and generated geometry";
    return env->NewStringUTF(result.c_str());
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_meshy_engine_NativeBridge_nativeTerrainStroke(
    JNIEnv*, jclass, jint brush, jfloat screenX, jfloat screenY,
    jint viewportWidth, jint viewportHeight, jint phase,
    jfloat radiusWorld, jfloat strength) {
    if (!ready || !terrainCreated || !terrainMesh || viewportWidth <= 0 ||
        viewportHeight <= 0 || !std::isfinite(radiusWorld) ||
        radiusWorld <= 0.0f || !std::isfinite(strength)) return JNI_FALSE;
    if (phase == 2) {
        terrainStrokeActive = false;
        return conformRoadsToTerrain() ? JNI_TRUE : JNI_FALSE;
    }
    if (brush < 0 || brush > 12 || (phase != 0 && phase != 1) || !terrainEditor) return JNI_FALSE;
    const meshy::Ray ray = makeScreenRay(screenX, screenY, viewportWidth, viewportHeight);
    float gridX = 0.0f;
    float gridZ = 0.0f;
    if (!terrainRaycast(ray, gridX, gridZ)) {
        if (phase == 0) terrainStrokeActive = false;
        return JNI_FALSE;
    }
    if (phase == 0) {
        terrainStrokeActive = true;
        terrainStrokeLastX = gridX;
        terrainStrokeLastZ = gridZ;
        const auto sampleX = static_cast<std::uint32_t>(std::clamp(
            std::lround(gridX), 0L, static_cast<long>(terrainField.width() - 1)));
        const auto sampleZ = static_cast<std::uint32_t>(std::clamp(
            std::lround(gridZ), 0L, static_cast<long>(terrainField.height() - 1)));
        terrainStrokeFlattenHeight = terrainField.heightAt(sampleX, sampleZ);
        bool applied = false;
        if (brush <= 3) {
            const auto selectedBrush = static_cast<meshy::TerrainBrush>(brush);
            applied = terrainField.applyBrush(selectedBrush, gridX, gridZ,
                radiusWorld / terrainCellSize, strength, terrainStrokeFlattenHeight);
        } else {
            applied = terrainEditor->apply(static_cast<meshy::TerrainTool>(brush), gridX, gridZ,
                radiusWorld / terrainCellSize, strength, terrainStrokeFlattenHeight,
                static_cast<std::uint32_t>(elapsedSeconds * 1000.0f) + 1U);
        }
        if (!applied) {
            terrainStrokeActive = false;
            return JNI_FALSE;
        }
        terrainMeshData = terrainField.buildMesh();
        return renderer.updateMesh(terrainMesh, terrainMeshData) ? JNI_TRUE : JNI_FALSE;
    }
    if (!terrainStrokeActive) return JNI_FALSE;

    const float radiusGrid = radiusWorld / terrainCellSize;
    const float dx = gridX - terrainStrokeLastX;
    const float dz = gridZ - terrainStrokeLastZ;
    const float distance = std::sqrt(dx * dx + dz * dz);
    const float spacing = std::max(0.35f, radiusGrid * 0.22f);
    const int steps = std::max(1, static_cast<int>(std::ceil(distance / spacing)));
    for (int step = 1; step <= steps; ++step) {
        const float t = static_cast<float>(step) / static_cast<float>(steps);
        const float x = terrainStrokeLastX + dx * t;
        const float z = terrainStrokeLastZ + dz * t;
        const bool applied = brush <= 3
            ? terrainField.applyBrush(static_cast<meshy::TerrainBrush>(brush), x, z,
                                      radiusGrid, strength, terrainStrokeFlattenHeight)
            : terrainEditor->apply(static_cast<meshy::TerrainTool>(brush), x, z,
                                   radiusGrid, strength, terrainStrokeFlattenHeight,
                                   static_cast<std::uint32_t>(elapsedSeconds * 1000.0f) + static_cast<std::uint32_t>(step));
        if (!applied) return JNI_FALSE;
    }
    terrainStrokeLastX = gridX;
    terrainStrokeLastZ = gridZ;
    terrainMeshData = terrainField.buildMesh();
    return renderer.updateMesh(terrainMesh, terrainMeshData) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_meshy_engine_NativeBridge_nativeTerrainBrush(
    JNIEnv*, jclass, jint brush, jfloat centerX, jfloat centerZ,
    jfloat radius, jfloat strength, jfloat flattenHeight) {
    if (!ready || !terrainCreated || !terrainMesh) return JNI_FALSE;
    meshy::TerrainBrush selectedBrush;
    switch (brush) {
        case 0: selectedBrush = meshy::TerrainBrush::Raise; break;
        case 1: selectedBrush = meshy::TerrainBrush::Lower; break;
        case 2: selectedBrush = meshy::TerrainBrush::Smooth; break;
        case 3: selectedBrush = meshy::TerrainBrush::Flatten; break;
        default: return JNI_FALSE;
    }
    if (!terrainField.applyBrush(selectedBrush, centerX, centerZ,
                                  radius, strength, flattenHeight)) return JNI_FALSE;
    terrainMeshData = terrainField.buildMesh();
    return renderer.updateMesh(terrainMesh, terrainMeshData) ? JNI_TRUE : JNI_FALSE;
}


extern "C" JNIEXPORT jstring JNICALL
Java_com_meshy_engine_NativeBridge_nativePlayWav(
    JNIEnv* env, jclass, jstring javaPath) {
    if (!ready || !javaPath) return env->NewStringUTF("Engine is not ready");
    const char* rawPath = env->GetStringUTFChars(javaPath, nullptr);
    if (!rawPath) return env->NewStringUTF("Could not read WAV path");
    const std::string path(rawPath);
    env->ReleaseStringUTFChars(javaPath, rawPath);

    meshy::AudioClip clip;
    std::string error;
    if (!meshy::AudioClip::loadWavFile(path, clip, &error))
        return env->NewStringUTF(error.c_str());
    if (currentAudioVoice) audioEngine.stop(currentAudioVoice);
    auto sharedClip = std::make_shared<const meshy::AudioClip>(std::move(clip));
    currentAudioVoice = audioEngine.play(std::move(sharedClip), 1.0f, false);
    if (!currentAudioVoice) return env->NewStringUTF("Audio playback could not start");
    return env->NewStringUTF("WAV audio is playing");
}

extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeStopAudio(JNIEnv*, jclass) {
    if (currentAudioVoice) audioEngine.stop(currentAudioVoice);
    currentAudioVoice = {};
}


extern "C" JNIEXPORT jstring JNICALL
Java_com_meshy_engine_NativeBridge_nativeRunScript(
    JNIEnv* env, jclass, jstring javaSource) {
    if (!ready || !editor || !editor->selected() || !javaSource)
        return env->NewStringUTF("Select an object before running a script");
    const char* rawSource = env->GetStringUTFChars(javaSource, nullptr);
    if (!rawSource) return env->NewStringUTF("Could not read script source");
    const std::string source(rawSource);
    env->ReleaseStringUTFChars(javaSource, rawSource);

    meshy::ScriptProgram compiled;
    std::string error;
    if (!meshy::ScriptCompiler::compile(source, compiled, &error))
        return env->NewStringUTF(error.c_str());
    if (!gameplayScripts.attach(engine.application().scene(),
                                editor->selected()->entity(),
                                std::move(compiled), &error))
        return env->NewStringUTF(error.c_str());
    playing = true;
    return env->NewStringUTF("Script compiled and attached to the selected object. Press Stop to pause gameplay.");
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_meshy_engine_NativeBridge_nativeBindScriptEvent(
    JNIEnv* env, jclass, jstring javaEventName, jstring javaSource) {
    if (!ready || !editor || !editor->selected() || !javaEventName || !javaSource)
        return env->NewStringUTF("Select an object before binding an event");
    const char* rawName = env->GetStringUTFChars(javaEventName, nullptr);
    const char* rawSource = env->GetStringUTFChars(javaSource, nullptr);
    if (!rawName || !rawSource) {
        if (rawName) env->ReleaseStringUTFChars(javaEventName, rawName);
        if (rawSource) env->ReleaseStringUTFChars(javaSource, rawSource);
        return env->NewStringUTF("Could not read event script");
    }
    const std::string eventName(rawName);
    const std::string source(rawSource);
    env->ReleaseStringUTFChars(javaEventName, rawName);
    env->ReleaseStringUTFChars(javaSource, rawSource);

    meshy::ScriptProgram compiled;
    std::string error;
    if (!meshy::ScriptCompiler::compile(source, compiled, &error))
        return env->NewStringUTF(error.c_str());
    if (!gameplayScripts.bindEvent(engine.application().scene(),
            editor->selected()->entity(), eventName, std::move(compiled), &error))
        return env->NewStringUTF(error.c_str());
    playing = true;
    return env->NewStringUTF(("Event '" + eventName + "' compiled and bound").c_str());
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_meshy_engine_NativeBridge_nativeDispatchScriptEvent(
    JNIEnv* env, jclass, jstring javaEventName) {
    if (!ready || !javaEventName)
        return env->NewStringUTF("Engine is not ready");
    const char* rawName = env->GetStringUTFChars(javaEventName, nullptr);
    if (!rawName) return env->NewStringUTF("Could not read event name");
    const std::string eventName(rawName);
    env->ReleaseStringUTFChars(javaEventName, rawName);
    std::string error;
    if (!gameplayScripts.dispatchEvent(engine.application().scene(), eventName, 0.0f, &error))
        return env->NewStringUTF(error.empty() ? "No scripts are bound to that event" : error.c_str());
    playing = true;
    return env->NewStringUTF(("Dispatched event '" + eventName + "'").c_str());
}

extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeSetGizmo(JNIEnv*,jclass,jint op,jint c){
 gizmoDrag.end();gizmoOperation=op==1?meshy::GizmoOperation::Rotate:op==2?meshy::GizmoOperation::Scale:meshy::GizmoOperation::Translate;
 const meshy::GizmoConstraint cs[]={meshy::GizmoConstraint::X,meshy::GizmoConstraint::Y,meshy::GizmoConstraint::Z,meshy::GizmoConstraint::XY,meshy::GizmoConstraint::XZ,meshy::GizmoConstraint::YZ};
 if(c>=0&&c<6)gizmoConstraint=cs[c];
}
extern "C" JNIEXPORT jboolean JNICALL
Java_com_meshy_engine_NativeBridge_nativeBeginGizmoDrag(JNIEnv*,jclass,jfloat x,jfloat y,jint w,jint h){
 if(!ready||playing||!editor||!editor->selected()||w<=0||h<=0)return JNI_FALSE;
 auto* o=editor->selected();const auto pivot=o->transform().worldPosition();const auto ray=makeScreenRay(x,y,w,h);
 if(!gizmoHandleHit(ray,pivot))return JNI_FALSE;
 const auto& t=o->transform();meshy::TransformSnapshot initial{t.position(),t.rotation(),t.scale()};
 gizmoDrag.begin(gizmoOperation,gizmoConstraint,ray,pivot,camera.forward(),initial);
 return gizmoDrag.active()?JNI_TRUE:JNI_FALSE;
}
extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeUpdateGizmoDrag(JNIEnv*,jclass,jfloat x,jfloat y,jint w,jint h){
 if(!ready||!editor||!editor->selected()||!gizmoDrag.active())return;
 meshy::TransformSnapshot result;if(!gizmoDrag.update(makeScreenRay(x,y,w,h),result))return;
 auto& t=editor->selected()->transform();t.setPosition(result.position);t.setRotation(result.rotation);t.setScale(result.scale);
 engine.application().scene().synchronizeEcs();
}
extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeEndGizmoDrag(JNIEnv*,jclass){gizmoDrag.end();}

extern "C" JNIEXPORT jint JNICALL
Java_com_meshy_engine_NativeBridge_nativeSceneObjectCount(JNIEnv*,jclass){
 return ready?static_cast<jint>(engine.application().scene().objects().size()):0;
}
extern "C" JNIEXPORT jstring JNICALL
Java_com_meshy_engine_NativeBridge_nativeSceneObjectName(JNIEnv* env,jclass,jint index){
 if(!ready||index<0)return env->NewStringUTF("");
 const auto& objects=engine.application().scene().objects();
 if(static_cast<std::size_t>(index)>=objects.size())return env->NewStringUTF("");
 return env->NewStringUTF(objects[static_cast<std::size_t>(index)]->name().c_str());
}
extern "C" JNIEXPORT jint JNICALL
Java_com_meshy_engine_NativeBridge_nativeSceneObjectParentIndex(JNIEnv*,jclass,jint index){
 if(!ready||index<0)return -1;
 const auto& objects=engine.application().scene().objects();
 if(static_cast<std::size_t>(index)>=objects.size())return -1;
 const auto* parent=objects[static_cast<std::size_t>(index)]->parent();
 for(std::size_t i=0;i<objects.size();++i)if(objects[i].get()==parent)return static_cast<jint>(i);
 return -1;
}
extern "C" JNIEXPORT void JNICALL
Java_com_meshy_engine_NativeBridge_nativeSelectObject(JNIEnv*,jclass,jint index){
 if(!ready||!editor||index<0)return;
 const auto& objects=engine.application().scene().objects();
 if(static_cast<std::size_t>(index)<objects.size())editor->select(objects[static_cast<std::size_t>(index)].get());
}
extern "C" JNIEXPORT jstring JNICALL
Java_com_meshy_engine_NativeBridge_nativeSelectedDetails(JNIEnv* env,jclass){
 if(!editor||!editor->selected())return env->NewStringUTF("No object selected");
 const auto* o=editor->selected();const auto& t=o->transform();
 char text[512];
 std::snprintf(text,sizeof(text),"%s\nPosition  %.3f  %.3f  %.3f\nRotation  %.2f  %.2f  %.2f\nScale       %.3f  %.3f  %.3f",
  o->name().c_str(),t.position().x,t.position().y,t.position().z,
  t.rotation().x,t.rotation().y,t.rotation().z,t.scale().x,t.scale().y,t.scale().z);
 return env->NewStringUTF(text);
}
