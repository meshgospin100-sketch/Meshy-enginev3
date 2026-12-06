#pragma once

#include <string>
#include "Engine/Renderer/Mesh.h"

namespace meshy {

class ObjImporter {
public:
    static bool loadFile(const std::string& filePath, MeshData& destination,
                         std::string* error = nullptr);
};

} // namespace meshy
