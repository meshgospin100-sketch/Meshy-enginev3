#include "Engine/Core/Engine.h"
#include "Engine/Core/Logger.h"

#include <algorithm>
#include <cmath>

namespace meshy {

bool Engine::initialize() {
    if (running_) return true;
    Logger::info("Meshy Engine V3 initializing");
    running_ = application_.initialize();
    return running_;
}

void Engine::update(float deltaSeconds) {
    if (!running_ || !std::isfinite(deltaSeconds) || deltaSeconds <= 0.0f) return;
    application_.update(std::min(deltaSeconds, 0.25f));
}

void Engine::shutdown() {
    if (!running_) return;
    application_.shutdown();
    running_ = false;
    Logger::info("Meshy Engine V3 stopped");
}

} // namespace meshy
