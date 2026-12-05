#include "Engine/Core/Application.h"
#include "Engine/Core/Logger.h"
namespace meshy {
bool Application::initialize() {
    initialized_ = true;
    Logger::info("Application initialized");
    return true;
}
void Application::update(float deltaSeconds) {
    if (!initialized_ || deltaSeconds < 0.0f) return;
}
void Application::shutdown() {
    initialized_ = false;
}
}
