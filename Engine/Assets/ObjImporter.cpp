#include "Engine/Assets/ObjImporter.h"

#include <cmath>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <utility>

namespace meshy {
namespace {

struct ObjCorner {
    std::size_t position = 0;
    std::size_t texCoord = static_cast<std::size_t>(-1);
    std::size_t normal = static_cast<std::size_t>(-1);
};

bool setError(std::string* error, const std::string& message) {
    if (error) *error = message;
    return false;
}

bool resolveIndex(long raw, std::size_t count, std::size_t& result) {
    if (raw == 0) return false; // OBJ indices are one-based; zero is invalid.
    const long resolved = raw > 0
        ? raw - 1
        : static_cast<long>(count) + raw;
    if (resolved < 0 || static_cast<std::size_t>(resolved) >= count) return false;
    result = static_cast<std::size_t>(resolved);
    return true;
}

bool parseCorner(const std::string& token, std::size_t positionCount,
                 std::size_t texCoordCount, std::size_t normalCount,
                 ObjCorner& result) {
    const std::size_t firstSlash = token.find('/');
    const std::string positionText = token.substr(0, firstSlash);
    if (positionText.empty()) return false;

    try {
        if (!resolveIndex(std::stol(positionText), positionCount, result.position)) return false;
        if (firstSlash == std::string::npos) return true;

        const std::size_t secondSlash = token.find('/', firstSlash + 1);
        const std::string uvText = token.substr(
            firstSlash + 1,
            secondSlash == std::string::npos ? std::string::npos : secondSlash - firstSlash - 1);
        if (!uvText.empty() &&
            !resolveIndex(std::stol(uvText), texCoordCount, result.texCoord)) return false;

        if (secondSlash != std::string::npos) {
            const std::string normalText = token.substr(secondSlash + 1);
            if (!normalText.empty() &&
                !resolveIndex(std::stol(normalText), normalCount, result.normal)) return false;
        }
    } catch (...) {
        return false;
    }
    return true;
}

bool finite(Vec3 value) {
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

} // namespace

bool ObjImporter::loadFile(const std::string& filePath, MeshData& destination,
                           std::string* error) {
    std::ifstream input(filePath);
    if (!input) return setError(error, "Could not open OBJ file: " + filePath);

    std::vector<Vec3> positions;
    std::vector<Vec3> normals;
    std::vector<Vec2> texCoords;
    MeshData parsed;
    std::string line;
    std::size_t lineNumber = 0;

    while (std::getline(input, line)) {
        ++lineNumber;
        std::istringstream row(line);
        std::string command;
        if (!(row >> command) || command[0] == '#') continue;

        if (command == "v") {
            Vec3 value;
            if (!(row >> value.x >> value.y >> value.z) || !finite(value)) {
                return setError(error, "Invalid vertex position on OBJ line " + std::to_string(lineNumber));
            }
            positions.push_back(value);
        } else if (command == "vn") {
            Vec3 value;
            if (!(row >> value.x >> value.y >> value.z) || !finite(value)) {
                return setError(error, "Invalid vertex normal on OBJ line " + std::to_string(lineNumber));
            }
            normals.push_back(normalized(value));
        } else if (command == "vt") {
            Vec2 value;
            if (!(row >> value.x >> value.y) ||
                !std::isfinite(value.x) || !std::isfinite(value.y)) {
                return setError(error, "Invalid texture coordinate on OBJ line " + std::to_string(lineNumber));
            }
            texCoords.push_back(value);
        } else if (command == "f") {
            std::vector<ObjCorner> polygon;
            std::string token;
            while (row >> token) {
                if (!token.empty() && token[0] == '#') break;
                ObjCorner corner;
                if (!parseCorner(token, positions.size(), texCoords.size(), normals.size(), corner)) {
                    return setError(error, "Invalid face index on OBJ line " + std::to_string(lineNumber));
                }
                polygon.push_back(corner);
            }
            if (polygon.size() < 3) {
                return setError(error, "Face has fewer than three vertices on OBJ line " + std::to_string(lineNumber));
            }

            // Fan triangulation handles convex polygons (including quads and n-gons).
            for (std::size_t triangle = 1; triangle + 1 < polygon.size(); ++triangle) {
                const ObjCorner corners[3] = {polygon[0], polygon[triangle], polygon[triangle+1]};
                const Vec3 p0 = positions[corners[0].position];
                const Vec3 p1 = positions[corners[1].position];
                const Vec3 p2 = positions[corners[2].position];
                const Vec3 faceNormal = normalized(cross(p1 - p0, p2 - p0));
                if (lengthSquared(faceNormal) < 1.0e-8f) {
                    return setError(error, "Degenerate triangle on OBJ line " + std::to_string(lineNumber));
                }
                if (parsed.vertices.size() + 3 > 65535U) {
                    return setError(error, "OBJ exceeds the 16-bit index limit; split the model into submeshes");
                }

                for (const ObjCorner& corner : corners) {
                    const Vec3 normal = corner.normal == static_cast<std::size_t>(-1)
                        ? faceNormal : normals[corner.normal];
                    const Vec2 uv = corner.texCoord == static_cast<std::size_t>(-1)
                        ? Vec2{} : texCoords[corner.texCoord];
                    const std::uint16_t index = static_cast<std::uint16_t>(parsed.vertices.size());
                    parsed.vertices.push_back({positions[corner.position], normal, uv});
                    parsed.indices.push_back(index);
                }
            }
        }
        // Object/group/material declarations are metadata for a future
        // multi-material importer; geometry is still loaded into this mesh.
    }

    if (input.bad()) return setError(error, "I/O error while reading OBJ file");
    if (parsed.vertices.empty()) return setError(error, "OBJ contains no triangle faces");

    destination = std::move(parsed);
    if (error) error->clear();
    return true;
}

} // namespace meshy
