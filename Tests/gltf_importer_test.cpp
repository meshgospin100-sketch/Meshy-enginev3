#include "Engine/Assets/GltfImporter.h"

#include <cassert>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

using namespace meshy;

namespace {
void appendU32(std::vector<std::uint8_t>& out,std::uint32_t value) {
    out.push_back(static_cast<std::uint8_t>(value));
    out.push_back(static_cast<std::uint8_t>(value>>8U));
    out.push_back(static_cast<std::uint8_t>(value>>16U));
    out.push_back(static_cast<std::uint8_t>(value>>24U));
}
void appendFloat(std::vector<std::uint8_t>& out,float value) {
    std::uint8_t raw[4]{};
    std::memcpy(raw,&value,4);
    out.insert(out.end(),raw,raw+4);
}
std::vector<std::uint8_t> makeGlb() {
    const std::string json=R"({
      "asset":{"version":"2.0"},
      "buffers":[{"byteLength":104}],
      "bufferViews":[
        {"buffer":0,"byteOffset":0,"byteLength":36},
        {"buffer":0,"byteOffset":36,"byteLength":6},
        {"buffer":0,"byteOffset":44,"byteLength":12},
        {"buffer":0,"byteOffset":56,"byteLength":48}
      ],
      "accessors":[
        {"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"},
        {"bufferView":1,"componentType":5123,"count":3,"type":"SCALAR"},
        {"bufferView":2,"componentType":5121,"count":3,"type":"VEC4"},
        {"bufferView":3,"componentType":5126,"count":3,"type":"VEC4"}
      ],
      "meshes":[{"primitives":[{"attributes":{"POSITION":0,"JOINTS_0":2,"WEIGHTS_0":3},"indices":1}]}],
      "nodes":[{"name":"Root","children":[1]},{"name":"Triangle","mesh":0,"skin":0}],
      "skins":[{"name":"TestSkin","joints":[0,1]}],
      "scenes":[{"nodes":[0]}],"scene":0
    })";
    std::string paddedJson=json;
    while(paddedJson.size()%4) paddedJson.push_back(' ');
    std::vector<std::uint8_t> binary;
    const float positions[9]={0,0,0, 1,0,0, 0,1,0};
    for(float value:positions) appendFloat(binary,value);
    binary.push_back(0); binary.push_back(0);
    binary.push_back(1); binary.push_back(0);
    binary.push_back(2); binary.push_back(0);
    while(binary.size()%4) binary.push_back(0);
    for(int v=0;v<3;++v) binary.insert(binary.end(),{0,0,0,0});
    for(int v=0;v<3;++v) {
        appendFloat(binary,1.0f);
        appendFloat(binary,0.0f);
        appendFloat(binary,0.0f);
        appendFloat(binary,0.0f);
    }

    const std::uint32_t total=static_cast<std::uint32_t>(
        12+8+paddedJson.size()+8+binary.size());
    std::vector<std::uint8_t> out;
    appendU32(out,0x46546C67U); appendU32(out,2); appendU32(out,total);
    appendU32(out,static_cast<std::uint32_t>(paddedJson.size()));
    appendU32(out,0x4E4F534AU);
    out.insert(out.end(),paddedJson.begin(),paddedJson.end());
    appendU32(out,static_cast<std::uint32_t>(binary.size()));
    appendU32(out,0x004E4942U);
    out.insert(out.end(),binary.begin(),binary.end());
    return out;
}
}

int main() {
    const std::vector<std::uint8_t> bytes=makeGlb();
    GltfAsset asset;
    std::string error;
    assert(GltfImporter::loadGlbBytes(bytes,asset,&error));
    assert(asset.primitives.size()==1);
    assert(asset.primitives[0].mesh.vertices.size()==3);
    assert(asset.primitives[0].mesh.indices.size()==3);
    assert(asset.nodes.size()==2);
    assert(asset.nodes[1].parent==0);
    assert(asset.skeleton.bones.size()==2);
    assert(asset.skins.size()==1);
    assert(asset.skins[0].jointNodeIndices.size()==2);
    assert(asset.primitives[0].skin.size()==3);
    assert(asset.primitives[0].skin[0].joints[0]==0);
    std::vector<Mat4> skinPalette;
    assert(asset.buildSkinPalette(0,skinPalette,&error));
    assert(skinPalette.size()==2);
    std::vector<MeshVertex> deformed=asset.primitives[0].mesh.vertices;
    assert(applySkinning(deformed,asset.primitives[0].skin,skinPalette,&error));
    assert(asset.primitives[0].mesh.vertices[0].normal.z>0.9f);

    std::vector<std::uint8_t> malformed=bytes;
    malformed[0]=0;
    assert(!GltfImporter::loadGlbBytes(malformed,asset,&error));
    assert(!error.empty());
    return 0;
}
