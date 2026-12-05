#pragma once
namespace meshy {
class Renderer {
public:
    void resize(int width, int height);
    void beginFrame(float r=0.12f, float g=0.14f, float b=0.18f, float a=1.0f);
    int width() const { return width_; }
    int height() const { return height_; }
private:
    int width_ = 1;
    int height_ = 1;
};
}
