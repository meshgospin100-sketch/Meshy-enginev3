#pragma once
namespace meshy {
class Application {
public:
    bool initialize();
    void update(float deltaSeconds);
    void shutdown();
    bool isInitialized() const { return initialized_; }
private:
    bool initialized_ = false;
};
}
