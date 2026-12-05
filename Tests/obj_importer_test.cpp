#include "Engine/Assets/ObjImporter.h"

#include <cassert>
#include <cstdio>
#include <fstream>
#include <string>

int main() {
    const std::string path = "meshy_obj_import_test.obj";
    {
        std::ofstream obj(path);
        assert(obj.good());
        obj << "# quad with UVs and a normal\n"
            << "v 0 0 0\n"
            << "v 1 0 0\n"
            << "v 1 1 0\n"
            << "v 0 1 0\n"
            << "vt 0 0\n"
            << "vt 1 0\n"
            << "vt 1 1\n"
            << "vt 0 1\n"
            << "vn 0 0 1\n"
            << "f 1/1/1 2/2/1 3/3/1 4/4/1\n";
    }

    meshy::MeshData mesh;
    std::string error;
    assert(meshy::ObjImporter::loadFile(path, mesh, &error));
    assert(mesh.vertices.size() == 6);
    assert(mesh.indices.size() == 6);
    assert(mesh.vertices.front().normal.z > 0.99f);
    assert(mesh.vertices[2].uv.x == 1.0f);
    std::remove(path.c_str());

    const std::string badPath = "meshy_bad_obj_import_test.obj";
    {
        std::ofstream obj(badPath);
        obj << "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 9\n";
    }
    assert(!meshy::ObjImporter::loadFile(badPath, mesh, &error));
    std::remove(badPath.c_str());
}
