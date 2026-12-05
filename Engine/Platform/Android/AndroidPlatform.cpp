#include "Engine/Platform/Android/AndroidPlatform.h"

#ifdef __ANDROID__
#include <android/log.h>
#else
#include <iostream>
#endif

namespace meshy {

const char* AndroidPlatform::name() { return "Android"; }

void AndroidPlatform::log(const std::string& message) {
#ifdef __ANDROID__
    __android_log_write(ANDROID_LOG_INFO, "MeshyEngine", message.c_str());
#else
    std::cout << "[MeshyEngine] " << message << '\n';
#endif
}

} // namespace meshy
