#include "Engine/World/TerrainEditor.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <string>

int main() {
    meshy::TerrainHeightfield field;
    assert(field.create(33,33,1.0f));
    meshy::TerrainEditor terrain(field);
    assert(terrain.apply(meshy::TerrainTool::Raise,16,16,8,1.0f));
    assert(field.heightAt(16,16)>0.5f);
    assert(terrain.apply(meshy::TerrainTool::Ramp,16,16,8,0.8f));
    assert(terrain.apply(meshy::TerrainTool::Terrace,16,16,8,0.5f,0.0f));
    assert(terrain.apply(meshy::TerrainTool::Noise,16,16,8,0.2f,0.0f,42));
    assert(terrain.apply(meshy::TerrainTool::Ridge,16,16,8,0.4f));
    assert(terrain.apply(meshy::TerrainTool::Valley,16,16,8,0.4f));
    assert(terrain.apply(meshy::TerrainTool::Slope,16,16,8,0.2f));
    assert(terrain.apply(meshy::TerrainTool::HydraulicErosion,16,16,8,0.5f));
    assert(terrain.apply(meshy::TerrainTool::ThermalErosion,16,16,8,0.5f));
    assert(terrain.apply(meshy::TerrainTool::Weathering,16,16,8,0.5f));
    assert(terrain.paint(meshy::TerrainPaintLayer::Grass,16,16,6,0.8f));
    assert(terrain.paint(meshy::TerrainPaintLayer::Rock,16,16,4,0.5f));
    assert(terrain.paintWeight(meshy::TerrainPaintLayer::Grass,16,16)>0.7f);
    assert(terrain.scatter(meshy::TerrainFoliageType::Grass,0,0,12,12,1.5f,0.8f,7));
    assert(terrain.scatter(meshy::TerrainFoliageType::Tree,0,0,12,12,4.0f,0.5f,9));
    assert(!terrain.foliage().empty());
    const auto chunks=terrain.buildChunks(8);
    assert(chunks.size()>1);
    meshy::MeshData collision;
    assert(terrain.updateCollisionMesh(collision));
    assert(collision.vertices.size()==33U*33U);
    const float ground=terrain.groundHeight(16,16);
    assert(std::isfinite(ground));
    const meshy::Vec3 normal=terrain.groundNormal(16,16);
    assert(std::isfinite(normal.y));
    const auto hit=terrain.raycast({16,ground+10,16},{0,-1,0},20,0.1f);
    assert(hit.hit);
    const std::string file="terrain_editor_test.meshyheight";
    assert(terrain.saveHeightmap(file));
    meshy::TerrainHeightfield loadedField;
    assert(loadedField.create(2,2));
    meshy::TerrainEditor loaded(loadedField);
    assert(loaded.loadHeightmap(file));
    assert(loadedField.width()==33&&loadedField.height()==33);
    std::remove(file.c_str());
    const std::string stateFile="terrain_editor_test.meshystate";
    assert(terrain.saveState(stateFile));
    meshy::TerrainHeightfield stateField;
    assert(stateField.create(2,2));
    meshy::TerrainEditor restored(stateField);
    assert(restored.loadState(stateFile));
    assert(stateField.width()==33 && stateField.height()==33);
    assert(std::abs(restored.paintWeight(meshy::TerrainPaintLayer::Grass,16,16)-
                    terrain.paintWeight(meshy::TerrainPaintLayer::Grass,16,16))<0.0001f);
    assert(restored.foliage().size()==terrain.foliage().size());
    assert(std::abs(stateField.heightAt(16,16)-field.heightAt(16,16))<0.0001f);
    std::remove(stateFile.c_str());
    const std::string pgm="terrain_editor_test.pgm";
    assert(terrain.exportHeightmapPgm(pgm));
    assert(loaded.importHeightmapPgm(pgm));
    std::remove(pgm.c_str());
    terrain.clearFoliage(meshy::TerrainFoliageType::Tree);
    for(const auto& f:terrain.foliage()) assert(f.type!=meshy::TerrainFoliageType::Tree);
    return 0;
}
