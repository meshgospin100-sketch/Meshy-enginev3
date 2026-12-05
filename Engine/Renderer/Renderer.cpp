#include "Engine/Renderer/Renderer.h"
#include <algorithm>
#ifdef __ANDROID__
#include <GLES2/gl2.h>
#endif
namespace meshy {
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
}
