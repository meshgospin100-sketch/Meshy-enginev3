#pragma once

#include <string>

namespace meshy {
class AndroidPlatform {
public:
    static const char* name();
    static void log(const std::string& message);
};
} // namespace meshy
