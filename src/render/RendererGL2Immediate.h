#pragma once
// OpenGL 2.1 immediate/legacy renderer (fixed pipeline).

#define GL_SILENCE_DEPRECATION
#include <GLFW/glfw3.h>

#include <vector>

#include "IRenderer.h"
#include "../app/RubikTypes.h"

// Renderer s OpenGL 2.1 a immediate style (glBegin/glEnd).
class RendererGL2Immediate final : public IRenderer {
public:
    RendererGL2Immediate();
    ~RendererGL2Immediate() override;

    void beginFrame(int w, int h) override;
    void render(const Scene& scene, const OrbitCamera& camera, int w, int h) override;
    void endFrame() override;

private:
    // Jednoduchý vertex s pozicí a barvou.
    struct Vertex {
        float px;
        float py;
        float pz;
        float r;
        float g;
        float b;
    };

    GLuint vbo = 0;
    std::vector<Vertex> vertices;
    RubikColors cachedColors{};
    bool hasCachedColors = false;
    bool meshReady = false;

    void buildMeshFromColors(const RubikColors& colors);
    bool colorsMatchCache(const RubikColors& colors) const;

    static void appendQuad(std::vector<Vertex>& out,
                           const Vec3& p0,
                           const Vec3& p1,
                           const Vec3& p2,
                           const Vec3& p3,
                           const Color& color);

    static void addRubikFace(std::vector<Vertex>& out,
                             Face face,
                             float size,
                             const FaceGrid3x3& colors,
                             float inset);

    static void addPlasticFace(std::vector<Vertex>& out,
                               Face face,
                               float size,
                               Color color);
};
