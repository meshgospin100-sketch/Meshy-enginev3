#include "Engine/Renderer/Renderer.h"

#include <algorithm>
#include <cstddef>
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
#endif

} // namespace

Renderer::~Renderer() {
    shutdown();
}

bool Renderer::initialize() {
    if (initialized_) return true;
#ifdef __ANDROID__
    if (!createProgram()) return false;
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

    const GLuint vertex = compileShader(GL_VERTEX_SHADER, vertexSource);
    const GLuint fragment = compileShader(GL_FRAGMENT_SHADER, fragmentSource);
    if (!vertex || !fragment) {
        if (vertex) glDeleteShader(vertex);
        if (fragment) glDeleteShader(fragment);
        return false;
    }

    const GLuint program = glCreateProgram();
    glAttachShader(program, vertex);
    glAttachShader(program, fragment);
    glBindAttribLocation(program, 0, "aPosition");
    glBindAttribLocation(program, 1, "aNormal");
    glLinkProgram(program);
    glDeleteShader(vertex);
    glDeleteShader(fragment);

    GLint success = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &success);
    if (success != GL_TRUE) {
        glDeleteProgram(program);
        return false;
    }
    program_ = program;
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

void Renderer::shutdown() {
#ifdef __ANDROID__
    for (auto& entry : meshes_) {
        if (entry.second.vertexBuffer) glDeleteBuffers(1, &entry.second.vertexBuffer);
        if (entry.second.indexBuffer) glDeleteBuffers(1, &entry.second.indexBuffer);
    }
    if (program_) glDeleteProgram(program_);
#endif
    meshes_.clear();
    program_ = 0;
    initialized_ = false;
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

void Renderer::drawMesh(MeshHandle handle, const Mat4& viewProjection,
                        const Mat4& model, Color color) {
#ifdef __ANDROID__
    const auto it = meshes_.find(handle.id);
    if (!initialized_ || program_ == 0 || it == meshes_.end()) return;
    GpuMesh& mesh = it->second;

    // Lazily upload resources created before the EGL context was ready.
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

} // namespace meshy
