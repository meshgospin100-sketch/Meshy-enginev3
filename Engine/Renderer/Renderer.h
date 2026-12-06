#pragma once

#include <cstdint>
#include <unordered_map>
#include <vector>

#include "Engine/Math/Math.h"
#include "Engine/Renderer/Mesh.h"
#include "Engine/Renderer/Frustum.h"

namespace meshy {

class Renderer {
public:
    Renderer() = default;
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    bool initialize();
    void shutdown();
    void resize(int width, int height);
    void beginFrame(float r = 0.12f, float g = 0.14f, float b = 0.18f, float a = 1.0f);
    void setDirectionalLight(Vec3 direction, Vec3 color, float intensity, Vec3 ambientColor, float ambientIntensity);

    MeshHandle createMesh(const MeshData& mesh);
    bool destroyMesh(MeshHandle handle);
    bool updateMesh(MeshHandle handle, const MeshData& mesh);
    void drawMesh(MeshHandle handle, const Mat4& viewProjection,
                  const Mat4& model, Color color = {});

    TextureHandle createTexture2D(std::uint32_t width, std::uint32_t height,
                                  const std::vector<std::uint8_t>& rgba8);
    bool destroyTexture(TextureHandle handle);
    void drawMeshPbr(MeshHandle mesh, const Mat4& viewProjection,
                     const Mat4& model, Vec3 cameraPosition,
                     Color baseColor, float metallic, float roughness,
                     TextureHandle baseColorTexture = {},
                     Vec3 emissive = {});

    int width() const { return width_; }
    int height() const { return height_; }
    bool isInitialized() const { return initialized_; }

private:
    struct GpuTexture {
        std::uint32_t texture = 0;
        std::uint32_t width = 0;
        std::uint32_t height = 0;
        std::vector<std::uint8_t> cpuData;
    };

    struct GpuMesh {
        std::uint32_t vertexBuffer = 0;
        std::uint32_t indexBuffer = 0;
        std::uint32_t indexCount = 0;
        MeshData cpuData;
        Bounds3 bounds;
    };

    bool createProgram();
    bool createPbrProgram();
    std::unordered_map<std::uint32_t, GpuMesh> meshes_;
    std::unordered_map<std::uint32_t, GpuTexture> textures_;
    std::uint32_t nextTextureId_ = 1;
    std::uint32_t nextMeshId_ = 1;
    std::uint32_t program_ = 0;
    std::uint32_t pbrProgram_ = 0;
    int pbrMvpLocation_ = -1;
    int pbrModelLocation_ = -1;
    int pbrCameraLocation_ = -1;
    int pbrBaseColorLocation_ = -1;
    int pbrMetallicLocation_ = -1;
    int pbrRoughnessLocation_ = -1;
    int pbrEmissiveLocation_ = -1;
    int pbrTextureLocation_ = -1;
    int pbrUseTextureLocation_ = -1;
    int pbrLightDirectionLocation_ = -1;
    int pbrLightColorLocation_ = -1;
    int pbrLightIntensityLocation_ = -1;
    int pbrAmbientColorLocation_ = -1;
    int pbrAmbientIntensityLocation_ = -1;
    Vec3 lightDirection_{-0.4f, 0.8f, 0.5f};
    Vec3 lightColor_{1.0f, 0.96f, 0.90f};
    Vec3 ambientColor_{0.48f, 0.58f, 0.72f};
    float lightIntensity_ = 3.0f;
    float ambientIntensity_ = 0.22f;
    int positionLocation_ = -1;
    int normalLocation_ = -1;
    int mvpLocation_ = -1;
    int modelLocation_ = -1;
    int colorLocation_ = -1;
    int width_ = 1;
    int height_ = 1;
    bool initialized_ = false;
};

} // namespace meshy
