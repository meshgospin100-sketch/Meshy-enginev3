#include "Engine/Core/Logger.h"

#ifdef __ANDROID__
#include <android/log.h>
#else
#include <iostream>
#endif

namespace meshy {

void Logger::info(const std::string& message) {
#ifdef __ANDROID__
    __android_log_write(ANDROID_LOG_INFO, "MeshyEngine", message.c_str());
#else
    std::cout << "[Meshy][INFO] " << message << '\n';
#endif
}

void Logger::warning(const std::string& message) {
#ifdef __ANDROID__
    __android_log_write(ANDROID_LOG_WARN, "MeshyEngine", message.c_str());
#else
    std::cerr << "[Meshy][WARN] " << message << '\n';
#endif
}

void Logger::error(const std::string& message) {
#ifdef __ANDROID__
    __android_log_write(ANDROID_LOG_ERROR, "MeshyEngine", message.c_str());
#else
    std::cerr << "[Meshy][ERROR] " << message << '\n';
#endif
}

} // namespace meshy
