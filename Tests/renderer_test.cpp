#include "Engine/Renderer/Camera.h"
#include "Engine/Renderer/Mesh.h"
#include "Engine/Renderer/Renderer.h"
#include "Engine/Renderer/Frustum.h"

#include <cassert>

int main() {
    const meshy::MeshData cube = meshy::makeCubeMesh(2.0f);
    assert(cube.vertices.size() == 24);
    assert(cube.indices.size() == 36);

    meshy::Camera camera;
    camera.setPosition({0,0,5});
    camera.lookAt({0,0,0});
    camera.setPerspective(60.0f, 2.0f, 0.1f, 100.0f);
    const meshy::Mat4 vp = camera.viewProjection();
    const meshy::Bounds3 cubeBounds = meshy::calculateBounds(cube.vertices);
    assert(cubeBounds.valid);
    assert(meshy::visibleInFrustum(cubeBounds, vp, meshy::Mat4::identity()));
    assert(!meshy::visibleInFrustum(cubeBounds, vp,
                                    meshy::translationMatrix({100.0f, 0.0f, 0.0f})));
    assert(!meshy::visibleInFrustum(cubeBounds, vp,
                                    meshy::translationMatrix({0.0f, 0.0f, 10.0f})));
    assert(meshy::visibleInFrustum(cubeBounds, vp,
                                   meshy::translationMatrix({0.0f, 0.0f, -20.0f})));
    assert(vp.at(0,0) != 0.0f);
    assert(vp.at(1,1) != 0.0f);

    meshy::Renderer renderer;
    assert(renderer.initialize());
    const meshy::MeshHandle handle = renderer.createMesh(cube);
    assert(static_cast<bool>(handle));
    meshy::MeshData deformed = cube;
    deformed.vertices[0].position.x += 0.25f;
    assert(renderer.updateMesh(handle, deformed));
    assert(!renderer.updateMesh({}, deformed));
    meshy::MeshData invalid = deformed;
    invalid.indices[0] = 65535;
    assert(!renderer.updateMesh(handle, invalid));
    renderer.drawMesh(handle, vp, meshy::Mat4::identity(), {1,0,0,1});
    const meshy::TextureHandle texture =
        renderer.createTexture2D(1, 1, {255, 128, 64, 255});
    assert(static_cast<bool>(texture));
    assert(!renderer.createTexture2D(0, 1, {}));
    renderer.drawMeshPbr(handle, vp, meshy::Mat4::identity(),
                         {0, 0, 5}, {1, 1, 1, 1}, 0.2f, 0.5f, texture);
    assert(renderer.destroyTexture(texture));
    assert(renderer.destroyMesh(handle));
    renderer.shutdown();
}
