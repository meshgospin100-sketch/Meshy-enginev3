#include "Engine/Core/Engine.h"
#include "Engine/Core/Logger.h"

namespace meshy {
bool Engine::initialize() {
    if (running_) return true;
    Logger::info("Meshy Engine V3 initializing");
    running_ = application_.initialize();
    return running_;
}
void Engine::update(float deltaSeconds) {
    if (running_) application_.update(deltaSeconds);
}
void Engine::shutdown() {
    if (!running_) return;
    application_.shutdown();
    running_ = false;
    Logger::info("Meshy Engine V3 stopped");
}
}
