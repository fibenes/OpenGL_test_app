#pragma once
// Modernější OpenGL renderer se shadery.

#define GL_SILENCE_DEPRECATION
#include <GLFW/glfw3.h>

#include <vector>

#include "IRenderer.h"
#include "../app/RubikTypes.h"

// Renderer se shadery + VBO.
class RendererGLShader final : public IRenderer {
public:
    RendererGLShader();
    ~RendererGLShader() override;

    void beginFrame(int w, int h) override;
    void render(const Scene& scene, const OrbitCamera& camera, int w, int h) override;
    void endFrame() override;

private:
    // Vertex s pozicí a barvou.
    struct Vertex {
        float px;
        float py;
        float pz;
        float r;
        float g;
        float b;
    };

    // Ruční načtení GL funkcí (kvůli kompatibilitě).
    struct GLFunctions {
        using GlCreateShader = GLuint(*)(GLenum);
        using GlShaderSource = void(*)(GLuint, GLsizei, const GLchar* const*, const GLint*);
        using GlCompileShader = void(*)(GLuint);
        using GlGetShaderiv = void(*)(GLuint, GLenum, GLint*);
        using GlGetShaderInfoLog = void(*)(GLuint, GLsizei, GLsizei*, GLchar*);
        using GlCreateProgram = GLuint(*)();
        using GlAttachShader = void(*)(GLuint, GLuint);
        using GlLinkProgram = void(*)(GLuint);
        using GlGetProgramiv = void(*)(GLuint, GLenum, GLint*);
        using GlGetProgramInfoLog = void(*)(GLuint, GLsizei, GLsizei*, GLchar*);
        using GlUseProgram = void(*)(GLuint);
        using GlDeleteShader = void(*)(GLuint);
        using GlDeleteProgram = void(*)(GLuint);
        using GlGetUniformLocation = GLint(*)(GLuint, const GLchar*);
        using GlUniformMatrix4fv = void(*)(GLint, GLsizei, GLboolean, const GLfloat*);
        using GlGenBuffers = void(*)(GLsizei, GLuint*);
        using GlBindBuffer = void(*)(GLenum, GLuint);
        using GlBufferData = void(*)(GLenum, GLsizeiptr, const void*, GLenum);
        using GlEnableVertexAttribArray = void(*)(GLuint);
        using GlVertexAttribPointer = void(*)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*);
        using GlDisableVertexAttribArray = void(*)(GLuint);
        using GlGetAttribLocation = GLint(*)(GLuint, const GLchar*);
        using GlDeleteBuffers = void(*)(GLsizei, const GLuint*);

        GlCreateShader createShader = nullptr;
        GlShaderSource shaderSource = nullptr;
        GlCompileShader compileShader = nullptr;
        GlGetShaderiv getShaderiv = nullptr;
        GlGetShaderInfoLog getShaderInfoLog = nullptr;
        GlCreateProgram createProgram = nullptr;
        GlAttachShader attachShader = nullptr;
        GlLinkProgram linkProgram = nullptr;
        GlGetProgramiv getProgramiv = nullptr;
        GlGetProgramInfoLog getProgramInfoLog = nullptr;
        GlUseProgram useProgram = nullptr;
        GlDeleteShader deleteShader = nullptr;
        GlDeleteProgram deleteProgram = nullptr;
        GlGetUniformLocation getUniformLocation = nullptr;
        GlUniformMatrix4fv uniformMatrix4fv = nullptr;
        GlGenBuffers genBuffers = nullptr;
        GlBindBuffer bindBuffer = nullptr;
        GlBufferData bufferData = nullptr;
        GlEnableVertexAttribArray enableVertexAttribArray = nullptr;
        GlVertexAttribPointer vertexAttribPointer = nullptr;
        GlDisableVertexAttribArray disableVertexAttribArray = nullptr;
        GlGetAttribLocation getAttribLocation = nullptr;
        GlDeleteBuffers deleteBuffers = nullptr;

        bool load();
        bool isReady() const;
    };

    GLuint program = 0;
    GLuint vbo = 0;
    GLuint wireVbo = 0;
    GLint uViewProjLocation = -1;
    GLint uModelLocation = -1;
    GLint aPositionLocation = -1;
    GLint aColorLocation = -1;

    GLFunctions gl;
    std::vector<Vertex> vertices;
    RubikColors cachedColors{};
    bool hasCachedColors = false;
    bool meshReady = false;
    bool wireReady = false;

    // Inicializace shader programu a atributů.
    bool initShaders();
    // Sestavení mesh z barev (rubikové nálepky).
    void buildMeshFromColors(const RubikColors& colors);
    // Sestavení drátového VBO pro rychlé vykreslení.
    void buildWireCube();
    // Cache kontrola barev.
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
