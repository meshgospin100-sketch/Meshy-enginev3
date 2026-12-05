#pragma once
#include <memory>
#include "Engine/Core/Application.h"

namespace meshy {
class Engine {
public:
    bool initialize();
    void update(float deltaSeconds);
    void shutdown();
    bool isRunning() const { return running_; }
    Application& application() { return application_; }
private:
    Application application_;
    bool running_ = false;
};
}
