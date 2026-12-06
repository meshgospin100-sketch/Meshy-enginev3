#include "Engine/Renderer/Renderer.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>

#ifdef __ANDROID__
#include <GLES2/gl2.h>
#endif

namespace meshy {
namespace {

#ifdef __ANDROID__
GLuint compileShader(GLenum type, const char* source) {
    const GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint success = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (success != GL_TRUE) {
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

GLuint linkProgram(const char* vertexSource, const char* fragmentSource,
                   bool withUv = false) {
    const GLuint vertex = compileShader(GL_VERTEX_SHADER, vertexSource);
    const GLuint fragment = compileShader(GL_FRAGMENT_SHADER, fragmentSource);
    if (!vertex || !fragment) {
        if (vertex) glDeleteShader(vertex);
        if (fragment) glDeleteShader(fragment);
        return 0;
    }
    const GLuint program = glCreateProgram();
    glAttachShader(program, vertex);
    glAttachShader(program, fragment);
    glBindAttribLocation(program, 0, "aPosition");
    glBindAttribLocation(program, 1, "aNormal");
    if (withUv) glBindAttribLocation(program, 2, "aUv");
    glLinkProgram(program);
    glDeleteShader(vertex);
    glDeleteShader(fragment);
    GLint success = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &success);
    if (success != GL_TRUE) {
        glDeleteProgram(program);
        return 0;
    }
    return program;
}
#endif

} // namespace

Renderer::~Renderer() {
    shutdown();
}

bool Renderer::initialize() {
    if (initialized_) return true;
#ifdef __ANDROID__
    if (!createProgram() || !createPbrProgram()) {
        shutdown();
        return false;
    }
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
#endif
    initialized_ = true;
    resize(width_, height_);
    return true;
}

bool Renderer::createProgram() {
#ifdef __ANDROID__
    static const char* vertexSource =
        "attribute vec3 aPosition;\n"
        "attribute vec3 aNormal;\n"
        "uniform mat4 uMvp;\n"
        "uniform mat4 uModel;\n"
        "varying vec3 vNormal;\n"
        "void main(){ vNormal=normalize((uModel*vec4(aNormal,0.0)).xyz); "
        "gl_Position=uMvp*vec4(aPosition,1.0); }\n";
    static const char* fragmentSource =
        "precision mediump float;\n"
        "uniform vec4 uColor;\n"
        "varying vec3 vNormal;\n"
        "void main(){ vec3 n=normalize(vNormal); "
        "float diffuse=max(dot(n,normalize(vec3(-0.4,0.8,0.5))),0.0); "
        "float light=0.28+0.72*diffuse; "
        "gl_FragColor=vec4(uColor.rgb*light,uColor.a); }\n";

    program_ = linkProgram(vertexSource, fragmentSource);
    if (!program_) return false;
    positionLocation_ = 0;
    normalLocation_ = 1;
    mvpLocation_ = glGetUniformLocation(program_, "uMvp");
    modelLocation_ = glGetUniformLocation(program_, "uModel");
    colorLocation_ = glGetUniformLocation(program_, "uColor");
    return mvpLocation_ >= 0 && modelLocation_ >= 0 && colorLocation_ >= 0;
#else
    return true;
#endif
}

bool Renderer::createPbrProgram() {
#ifdef __ANDROID__
    static const char* vertexSource =
        "attribute vec3 aPosition;\n"
        "attribute vec3 aNormal;\n"
        "attribute vec2 aUv;\n"
        "uniform mat4 uMvp;\n"
        "uniform mat4 uModel;\n"
        "varying vec3 vNormal;\n"
        "varying vec3 vWorldPosition;\n"
        "varying vec2 vUv;\n"
        "void main(){ vec4 world=uModel*vec4(aPosition,1.0); "
        "vWorldPosition=world.xyz; "
        "vNormal=normalize(mat3(uModel)*aNormal); vUv=aUv; "
        "gl_Position=uMvp*vec4(aPosition,1.0); }\n";
    static const char* fragmentSource =
        "precision mediump float;\n"
        "uniform vec4 uBaseColor;\n"
        "uniform float uMetallic;\n"
        "uniform float uRoughness;\n"
        "uniform vec3 uEmissive;\n"
        "uniform vec3 uCameraPosition;\n"
        "uniform sampler2D uBaseColorMap;\n"
        "uniform float uUseTexture;\n"
        "uniform vec3 uLightDirection;\n"
        "uniform vec3 uLightColor;\n"
        "uniform float uLightIntensity;\n"
        "uniform vec3 uAmbientColor;\n"
        "uniform float uAmbientIntensity;\n"
        "varying vec3 vNormal;\n"
        "varying vec3 vWorldPosition;\n"
        "varying vec2 vUv;\n"
        "const float PI=3.14159265358979323846;\n"
        "vec3 fresnelSchlick(float c,vec3 f0){ "
        "return f0+(1.0-f0)*pow(1.0-c,5.0); }\n"
        "void main(){\n"
        " vec4 texel=mix(vec4(1.0),texture2D(uBaseColorMap,vUv),uUseTexture);\n"
        " vec4 base=uBaseColor*texel; vec3 albedo=max(base.rgb,vec3(0.0));\n"
        " float metallic=clamp(uMetallic,0.0,1.0);\n"
        " float roughness=clamp(uRoughness,0.045,1.0);\n"
        " vec3 N=normalize(vNormal); vec3 V=normalize(uCameraPosition-vWorldPosition);\n"
        " vec3 L=normalize(-uLightDirection); vec3 H=normalize(V+L);\n"
        " float NdotL=max(dot(N,L),0.0); float NdotV=max(dot(N,V),0.0);\n"
        " float NdotH=max(dot(N,H),0.0); float VdotH=max(dot(V,H),0.0);\n"
        " vec3 f0=mix(vec3(0.04),albedo,metallic);\n"
        " vec3 F=fresnelSchlick(VdotH,f0);\n"
        " float a=roughness*roughness; float a2=a*a;\n"
        " float d=NdotH*NdotH*(a2-1.0)+1.0;\n"
        " float D=a2/max(PI*d*d,0.0001);\n"
        " float k=(roughness+1.0); k=k*k/8.0;\n"
        " float Gv=NdotV/max(NdotV*(1.0-k)+k,0.0001);\n"
        " float Gl=NdotL/max(NdotL*(1.0-k)+k,0.0001);\n"
        " vec3 specular=(D*Gv*Gl*F)/max(4.0*NdotV*NdotL,0.0001);\n"
        " vec3 kd=(1.0-F)*(1.0-metallic);\n"
        " vec3 direct=(kd*albedo/PI+specular)*NdotL*uLightColor*uLightIntensity;\n"
        " vec3 ambient=albedo*uAmbientColor*uAmbientIntensity;\n"
        " vec3 color=direct+ambient+uEmissive;\n"
        " color=color/(color+vec3(1.0)); color=pow(max(color,vec3(0.0)),vec3(1.0/2.2));\n"
        " gl_FragColor=vec4(color,base.a);\n"
        "}\n";

    pbrProgram_ = linkProgram(vertexSource, fragmentSource, true);
    if (!pbrProgram_) return false;
    pbrMvpLocation_ = glGetUniformLocation(pbrProgram_, "uMvp");
    pbrModelLocation_ = glGetUniformLocation(pbrProgram_, "uModel");
    pbrCameraLocation_ = glGetUniformLocation(pbrProgram_, "uCameraPosition");
    pbrBaseColorLocation_ = glGetUniformLocation(pbrProgram_, "uBaseColor");
    pbrMetallicLocation_ = glGetUniformLocation(pbrProgram_, "uMetallic");
    pbrRoughnessLocation_ = glGetUniformLocation(pbrProgram_, "uRoughness");
    pbrEmissiveLocation_ = glGetUniformLocation(pbrProgram_, "uEmissive");
    pbrTextureLocation_ = glGetUniformLocation(pbrProgram_, "uBaseColorMap");
    pbrUseTextureLocation_ = glGetUniformLocation(pbrProgram_, "uUseTexture");
    pbrLightDirectionLocation_ = glGetUniformLocation(pbrProgram_, "uLightDirection");
    pbrLightColorLocation_ = glGetUniformLocation(pbrProgram_, "uLightColor");
    pbrLightIntensityLocation_ = glGetUniformLocation(pbrProgram_, "uLightIntensity");
    pbrAmbientColorLocation_ = glGetUniformLocation(pbrProgram_, "uAmbientColor");
    pbrAmbientIntensityLocation_ = glGetUniformLocation(pbrProgram_, "uAmbientIntensity");
    return pbrMvpLocation_ >= 0 && pbrModelLocation_ >= 0 &&
           pbrCameraLocation_ >= 0 && pbrBaseColorLocation_ >= 0 &&
           pbrMetallicLocation_ >= 0 && pbrRoughnessLocation_ >= 0 &&
           pbrEmissiveLocation_ >= 0 && pbrTextureLocation_ >= 0 &&
           pbrUseTextureLocation_ >= 0 && pbrLightDirectionLocation_ >= 0 &&
           pbrLightColorLocation_ >= 0 && pbrLightIntensityLocation_ >= 0 &&
           pbrAmbientColorLocation_ >= 0 && pbrAmbientIntensityLocation_ >= 0;
#else
    return true;
#endif
}

void Renderer::shutdown() {
#ifdef __ANDROID__
    for (auto& entry : meshes_) {
        if (entry.second.vertexBuffer) glDeleteBuffers(1, &entry.second.vertexBuffer);
        if (entry.second.indexBuffer) glDeleteBuffers(1, &entry.second.indexBuffer);
    }
    for (auto& entry : textures_) {
        if (entry.second.texture) glDeleteTextures(1, &entry.second.texture);
    }
    if (program_) glDeleteProgram(program_);
    if (pbrProgram_) glDeleteProgram(pbrProgram_);
#endif
    meshes_.clear();
    textures_.clear();
    program_ = 0;
    pbrProgram_ = 0;
    initialized_ = false;
}

void Renderer::setDirectionalLight(Vec3 direction, Vec3 color, float intensity,
                                    Vec3 ambientColor, float ambientIntensity) {
    const Vec3 normalizedDirection = normalized(direction);
    if (length(normalizedDirection) > 1.0e-5f) lightDirection_ = normalizedDirection;
    lightColor_ = {std::max(0.0f, color.x), std::max(0.0f, color.y),
                   std::max(0.0f, color.z)};
    ambientColor_ = {std::max(0.0f, ambientColor.x), std::max(0.0f, ambientColor.y),
                     std::max(0.0f, ambientColor.z)};
    lightIntensity_ = std::clamp(intensity, 0.0f, 20.0f);
    ambientIntensity_ = std::clamp(ambientIntensity, 0.0f, 4.0f);
}

void Renderer::resize(int width, int height) {
    width_ = std::max(1, width);
    height_ = std::max(1, height);
#ifdef __ANDROID__
    glViewport(0, 0, width_, height_);
#endif
}

void Renderer::beginFrame(float r, float g, float b, float a) {
#ifdef __ANDROID__
    glClearColor(r, g, b, a);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
#else
    (void)r; (void)g; (void)b; (void)a;
#endif
}

MeshHandle Renderer::createMesh(const MeshData& mesh) {
    if (mesh.vertices.empty() || mesh.indices.empty()) return {};
    if (mesh.vertices.size() > 65535U) return {};

    const std::uint32_t id = nextMeshId_++;
    GpuMesh resource;
    resource.cpuData = mesh;
    resource.bounds = calculateBounds(mesh.vertices);
    resource.indexCount = static_cast<std::uint32_t>(mesh.indices.size());

#ifdef __ANDROID__
    if (initialized_) {
        glGenBuffers(1, &resource.vertexBuffer);
        glBindBuffer(GL_ARRAY_BUFFER, resource.vertexBuffer);
        glBufferData(GL_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(mesh.vertices.size() * sizeof(MeshVertex)),
                     mesh.vertices.data(), GL_STATIC_DRAW);
        glGenBuffers(1, &resource.indexBuffer);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, resource.indexBuffer);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(mesh.indices.size() * sizeof(std::uint16_t)),
                     mesh.indices.data(), GL_STATIC_DRAW);
        if (!resource.vertexBuffer || !resource.indexBuffer) {
            if (resource.vertexBuffer) glDeleteBuffers(1, &resource.vertexBuffer);
            if (resource.indexBuffer) glDeleteBuffers(1, &resource.indexBuffer);
            return {};
        }
    }
#endif

    meshes_.emplace(id, std::move(resource));
    return {id};
}

bool Renderer::updateMesh(MeshHandle handle, const MeshData& mesh) {
    const auto it = meshes_.find(handle.id);
    if (it == meshes_.end() || mesh.vertices.empty() || mesh.indices.empty() ||
        mesh.vertices.size() > 65535U) return false;
    for (std::uint16_t index : mesh.indices) {
        if (static_cast<std::size_t>(index) >= mesh.vertices.size()) return false;
    }
    GpuMesh& resource = it->second;
    resource.cpuData = mesh;
    resource.bounds = calculateBounds(mesh.vertices);
    resource.indexCount = static_cast<std::uint32_t>(mesh.indices.size());
#ifdef __ANDROID__
    if (initialized_) {
        if (!resource.vertexBuffer) glGenBuffers(1, &resource.vertexBuffer);
        glBindBuffer(GL_ARRAY_BUFFER, resource.vertexBuffer);
        glBufferData(GL_ARRAY_BUFFER,
            static_cast<GLsizeiptr>(mesh.vertices.size() * sizeof(MeshVertex)),
            mesh.vertices.data(), GL_DYNAMIC_DRAW);
        if (!resource.indexBuffer) glGenBuffers(1, &resource.indexBuffer);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, resource.indexBuffer);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,
            static_cast<GLsizeiptr>(mesh.indices.size() * sizeof(std::uint16_t)),
            mesh.indices.data(), GL_STATIC_DRAW);
        if (!resource.vertexBuffer || !resource.indexBuffer) return false;
    }
#endif
    return true;
}

bool Renderer::destroyMesh(MeshHandle handle) {
    const auto it = meshes_.find(handle.id);
    if (it == meshes_.end()) return false;
#ifdef __ANDROID__
    if (it->second.vertexBuffer) glDeleteBuffers(1, &it->second.vertexBuffer);
    if (it->second.indexBuffer) glDeleteBuffers(1, &it->second.indexBuffer);
#endif
    meshes_.erase(it);
    return true;
}

TextureHandle Renderer::createTexture2D(std::uint32_t width, std::uint32_t height,
                                        const std::vector<std::uint8_t>& rgba8) {
    if (width == 0 || height == 0 ||
        static_cast<std::uint64_t>(width) * height * 4U != rgba8.size()) return {};
    const std::uint32_t id = nextTextureId_++;
    GpuTexture resource;
    resource.width = width;
    resource.height = height;
    resource.cpuData = rgba8;
#ifdef __ANDROID__
    if (initialized_) {
        glGenTextures(1, &resource.texture);
        glBindTexture(GL_TEXTURE_2D, resource.texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, static_cast<GLsizei>(width),
                     static_cast<GLsizei>(height), 0, GL_RGBA, GL_UNSIGNED_BYTE,
                     resource.cpuData.data());
        if (!resource.texture) return {};
    }
#endif
    textures_.emplace(id, std::move(resource));
    return {id};
}

bool Renderer::destroyTexture(TextureHandle handle) {
    const auto it = textures_.find(handle.id);
    if (it == textures_.end()) return false;
#ifdef __ANDROID__
    if (it->second.texture) glDeleteTextures(1, &it->second.texture);
#endif
    textures_.erase(it);
    return true;
}

void Renderer::drawMesh(MeshHandle handle, const Mat4& viewProjection,
                        const Mat4& model, Color color) {
#ifdef __ANDROID__
    const auto it = meshes_.find(handle.id);
    if (!initialized_ || program_ == 0 || it == meshes_.end()) return;
    GpuMesh& mesh = it->second;
    if (!visibleInFrustum(mesh.bounds, viewProjection, model)) return;

    if (!mesh.vertexBuffer || !mesh.indexBuffer) {
        glGenBuffers(1, &mesh.vertexBuffer);
        glBindBuffer(GL_ARRAY_BUFFER, mesh.vertexBuffer);
        glBufferData(GL_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(mesh.cpuData.vertices.size() * sizeof(MeshVertex)),
                     mesh.cpuData.vertices.data(), GL_STATIC_DRAW);
        glGenBuffers(1, &mesh.indexBuffer);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh.indexBuffer);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(mesh.cpuData.indices.size() * sizeof(std::uint16_t)),
                     mesh.cpuData.indices.data(), GL_STATIC_DRAW);
    }

    const Mat4 mvp = viewProjection * model;
    glUseProgram(program_);
    glUniformMatrix4fv(mvpLocation_, 1, GL_FALSE, mvp.values());
    glUniformMatrix4fv(modelLocation_, 1, GL_FALSE, model.values());
    glUniform4f(colorLocation_, color.r, color.g, color.b, color.a);

    glBindBuffer(GL_ARRAY_BUFFER, mesh.vertexBuffer);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh.indexBuffer);
    glEnableVertexAttribArray(static_cast<GLuint>(positionLocation_));
    glEnableVertexAttribArray(static_cast<GLuint>(normalLocation_));
    glVertexAttribPointer(static_cast<GLuint>(positionLocation_), 3, GL_FLOAT, GL_FALSE,
                          sizeof(MeshVertex), reinterpret_cast<const void*>(offsetof(MeshVertex, position)));
    glVertexAttribPointer(static_cast<GLuint>(normalLocation_), 3, GL_FLOAT, GL_FALSE,
                          sizeof(MeshVertex), reinterpret_cast<const void*>(offsetof(MeshVertex, normal)));
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(mesh.indexCount), GL_UNSIGNED_SHORT, nullptr);
    glDisableVertexAttribArray(static_cast<GLuint>(positionLocation_));
    glDisableVertexAttribArray(static_cast<GLuint>(normalLocation_));
#else
    (void)handle; (void)viewProjection; (void)model; (void)color;
#endif
}

void Renderer::drawMeshPbr(MeshHandle handle, const Mat4& viewProjection,
                           const Mat4& model, Vec3 cameraPosition,
                           Color baseColor, float metallic, float roughness,
                           TextureHandle baseColorTexture, Vec3 emissive) {
#ifdef __ANDROID__
    const auto meshIt = meshes_.find(handle.id);
    if (!initialized_ || pbrProgram_ == 0 || meshIt == meshes_.end()) return;
    GpuMesh& mesh = meshIt->second;
    if (!visibleInFrustum(mesh.bounds, viewProjection, model)) return;
    if (!mesh.vertexBuffer || !mesh.indexBuffer) {
        glGenBuffers(1, &mesh.vertexBuffer);
        glBindBuffer(GL_ARRAY_BUFFER, mesh.vertexBuffer);
        glBufferData(GL_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(mesh.cpuData.vertices.size() * sizeof(MeshVertex)),
                     mesh.cpuData.vertices.data(), GL_STATIC_DRAW);
        glGenBuffers(1, &mesh.indexBuffer);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh.indexBuffer);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(mesh.cpuData.indices.size() * sizeof(std::uint16_t)),
                     mesh.cpuData.indices.data(), GL_STATIC_DRAW);
    }

    GpuTexture* texture = nullptr;
    if (baseColorTexture) {
        const auto textureIt = textures_.find(baseColorTexture.id);
        if (textureIt != textures_.end()) {
            texture = &textureIt->second;
            if (!texture->texture) {
                glGenTextures(1, &texture->texture);
                glBindTexture(GL_TEXTURE_2D, texture->texture);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA,
                    static_cast<GLsizei>(texture->width), static_cast<GLsizei>(texture->height),
                    0, GL_RGBA, GL_UNSIGNED_BYTE, texture->cpuData.data());
                if (!texture->texture) texture = nullptr;
            }
        }
    }

    const Mat4 mvp = viewProjection * model;
    glUseProgram(pbrProgram_);
    glUniformMatrix4fv(pbrMvpLocation_, 1, GL_FALSE, mvp.values());
    glUniformMatrix4fv(pbrModelLocation_, 1, GL_FALSE, model.values());
    glUniform3f(pbrCameraLocation_, cameraPosition.x, cameraPosition.y, cameraPosition.z);
    glUniform4f(pbrBaseColorLocation_, baseColor.r, baseColor.g, baseColor.b, baseColor.a);
    glUniform1f(pbrMetallicLocation_, std::clamp(metallic, 0.0f, 1.0f));
    glUniform1f(pbrRoughnessLocation_, std::clamp(roughness, 0.045f, 1.0f));
    glUniform3f(pbrEmissiveLocation_, emissive.x, emissive.y, emissive.z);
    glUniform1f(pbrUseTextureLocation_, texture ? 1.0f : 0.0f);
    glUniform3f(pbrLightDirectionLocation_, lightDirection_.x, lightDirection_.y, lightDirection_.z);
    glUniform3f(pbrLightColorLocation_, lightColor_.x, lightColor_.y, lightColor_.z);
    glUniform1f(pbrLightIntensityLocation_, lightIntensity_);
    glUniform3f(pbrAmbientColorLocation_, ambientColor_.x, ambientColor_.y, ambientColor_.z);
    glUniform1f(pbrAmbientIntensityLocation_, ambientIntensity_);
    glUniform1i(pbrTextureLocation_, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture ? texture->texture : 0);

    glBindBuffer(GL_ARRAY_BUFFER, mesh.vertexBuffer);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh.indexBuffer);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(MeshVertex),
                          reinterpret_cast<const void*>(offsetof(MeshVertex, position)));
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(MeshVertex),
                          reinterpret_cast<const void*>(offsetof(MeshVertex, normal)));
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(MeshVertex),
                          reinterpret_cast<const void*>(offsetof(MeshVertex, uv)));
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(mesh.indexCount), GL_UNSIGNED_SHORT, nullptr);
    glDisableVertexAttribArray(0);
    glDisableVertexAttribArray(1);
    glDisableVertexAttribArray(2);
#else
    (void)handle; (void)viewProjection; (void)model; (void)cameraPosition;
    (void)baseColor; (void)metallic; (void)roughness; (void)baseColorTexture; (void)emissive;
#endif
}

} // namespace meshy
