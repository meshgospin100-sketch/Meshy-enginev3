#pragma once

#include <string>

namespace meshy {

class Scene;

class SceneSerializer {
public:
    static bool save(const Scene& scene, const std::string& filePath,
                     std::string* error = nullptr);
    static bool load(Scene& scene, const std::string& filePath,
                     std::string* error = nullptr);
};

} // namespace meshy
