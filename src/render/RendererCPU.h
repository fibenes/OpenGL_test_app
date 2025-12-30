#pragma once
// Software renderer běžící na CPU (rasterizace do bufferu).

#define GL_SILENCE_DEPRECATION
#include <GLFW/glfw3.h>

#include <vector>

#include "IRenderer.h"
#include "../app/RubikTypes.h"

// RendererCPU: vlastní rasterizace bez GPU.
class RendererCPU final : public IRenderer {
public:
    // Přepnutí drátového režimu.
    void setWireCubeOnly(bool enabled) override { wireCubeOnly = enabled; }
    void beginFrame(int w, int h) override;
    void render(const Scene& scene, const OrbitCamera& camera, int w, int h) override;
    void endFrame() override;

private:
    // Pomocná struktura pro trojúhelníky na CPU.
    struct Triangle {
        Vec3 p0;
        Vec3 p1;
        Vec3 p2;
        Color color;
        float depthBias;
    };

    int width = 0;
    int height = 0;
    std::vector<unsigned char> colorBuffer;
    std::vector<double> depthBuffer;
    bool wireCubeOnly = false;
    std::vector<Triangle> triangles;
    RubikColors cachedColors{};
    bool hasCachedColors = false;
    bool meshReady = false;

    void buildMeshFromColors(const RubikColors& colors);
    bool colorsMatchCache(const RubikColors& colors) const;

    static void appendQuad(std::vector<Triangle>& out,
                           const Vec3& p0,
                           const Vec3& p1,
                           const Vec3& p2,
                           const Vec3& p3,
                           const Color& color,
                           float depthBias);

    static void addRubikFace(std::vector<Triangle>& out,
                             Face face,
                             float size,
                             const FaceGrid3x3& colors,
                             float inset);

    static void addPlasticFace(std::vector<Triangle>& out,
                               Face face,
                               float size,
                               const Color& color);
};
