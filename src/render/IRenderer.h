#pragma once
// Společné rozhraní pro různé renderery (CPU, OpenGL legacy, shader).

class Scene;
class OrbitCamera;

// Abstraktní renderer: cyklus begin/render/end.
class IRenderer {
public:
    virtual ~IRenderer() = default;

    // Volitelný přepínač pro primitivní režim.
    virtual void setWireCubeOnly(bool /*enabled*/) {}
    virtual void beginFrame(int w, int h) = 0;
    virtual void render(const Scene& scene, const OrbitCamera& camera, int w, int h) = 0;
    virtual void endFrame() = 0;
};
