#include "Engine/Core/Logger.h"
#include <iostream>
namespace meshy {
void Logger::info(const std::string& m) { std::cout << "[Meshy][INFO] " << m << '\n'; }
void Logger::warning(const std::string& m) { std::cerr << "[Meshy][WARN] " << m << '\n'; }
void Logger::error(const std::string& m) { std::cerr << "[Meshy][ERROR] " << m << '\n'; }
}
