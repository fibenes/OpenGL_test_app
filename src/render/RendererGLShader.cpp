#include "RendererGLShader.h"
// Shader-based renderer s VBO a jednoduchými GLSL shadery.

#include <array>
#include <cstddef>
#include <cstring>
#include <iostream>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "../app/Scene.h"
#include "../app/OrbitCamera.h"
#include "quaternion_algebra.h"

namespace {
// Konstanty a pomocné konverze pro shader renderer.
constexpr float kNearPlane = 1.0f;
constexpr float kFarPlane = 300.0f;
constexpr float kFrustumHalf = 0.8f;
constexpr float kStickerInset = 0.06f;
constexpr float kStickerLift = 0.02f;
constexpr float kWireCubeSize = 1.0f;

// Převod quaternionu do glm::mat4.
glm::mat4 quaternionToMat4(const Quaternion& q)
{
    float m[16];
    q.toMatrix(m);
    return glm::mat4(
        m[0], m[1], m[2], m[3],
        m[4], m[5], m[6], m[7],
        m[8], m[9], m[10], m[11],
        m[12], m[13], m[14], m[15]);
}

}

// Načtení GL funkcí z GLFW.
bool RendererGLShader::GLFunctions::load()
{
    auto loadFn = [](const char* name) {
        return reinterpret_cast<void*>(glfwGetProcAddress(name));
    };

    createShader = reinterpret_cast<GlCreateShader>(loadFn("glCreateShader"));
    shaderSource = reinterpret_cast<GlShaderSource>(loadFn("glShaderSource"));
    compileShader = reinterpret_cast<GlCompileShader>(loadFn("glCompileShader"));
    getShaderiv = reinterpret_cast<GlGetShaderiv>(loadFn("glGetShaderiv"));
    getShaderInfoLog = reinterpret_cast<GlGetShaderInfoLog>(loadFn("glGetShaderInfoLog"));
    createProgram = reinterpret_cast<GlCreateProgram>(loadFn("glCreateProgram"));
    attachShader = reinterpret_cast<GlAttachShader>(loadFn("glAttachShader"));
    linkProgram = reinterpret_cast<GlLinkProgram>(loadFn("glLinkProgram"));
    getProgramiv = reinterpret_cast<GlGetProgramiv>(loadFn("glGetProgramiv"));
    getProgramInfoLog = reinterpret_cast<GlGetProgramInfoLog>(loadFn("glGetProgramInfoLog"));
    useProgram = reinterpret_cast<GlUseProgram>(loadFn("glUseProgram"));
    deleteShader = reinterpret_cast<GlDeleteShader>(loadFn("glDeleteShader"));
    deleteProgram = reinterpret_cast<GlDeleteProgram>(loadFn("glDeleteProgram"));
    getUniformLocation = reinterpret_cast<GlGetUniformLocation>(loadFn("glGetUniformLocation"));
    uniformMatrix4fv = reinterpret_cast<GlUniformMatrix4fv>(loadFn("glUniformMatrix4fv"));
    genBuffers = reinterpret_cast<GlGenBuffers>(loadFn("glGenBuffers"));
    bindBuffer = reinterpret_cast<GlBindBuffer>(loadFn("glBindBuffer"));
    bufferData = reinterpret_cast<GlBufferData>(loadFn("glBufferData"));
    enableVertexAttribArray = reinterpret_cast<GlEnableVertexAttribArray>(loadFn("glEnableVertexAttribArray"));
    vertexAttribPointer = reinterpret_cast<GlVertexAttribPointer>(loadFn("glVertexAttribPointer"));
    disableVertexAttribArray = reinterpret_cast<GlDisableVertexAttribArray>(loadFn("glDisableVertexAttribArray"));
    getAttribLocation = reinterpret_cast<GlGetAttribLocation>(loadFn("glGetAttribLocation"));
    deleteBuffers = reinterpret_cast<GlDeleteBuffers>(loadFn("glDeleteBuffers"));

    return isReady();
}

// Kontrola, zda jsou funkce k dispozici.
bool RendererGLShader::GLFunctions::isReady() const
{
    return createShader && shaderSource && compileShader && getShaderiv && getShaderInfoLog &&
           createProgram && attachShader && linkProgram && getProgramiv && getProgramInfoLog &&
           useProgram && deleteShader && deleteProgram && getUniformLocation && uniformMatrix4fv &&
           genBuffers && bindBuffer && bufferData && enableVertexAttribArray && vertexAttribPointer &&
           disableVertexAttribArray && getAttribLocation && deleteBuffers;
}

// Inicializace shader programu a VBO.
RendererGLShader::RendererGLShader()
{
    if (!gl.load()) {
        std::cerr << "Failed to load OpenGL shader functions\n";
        return;
    }

    if (!initShaders()) {
        std::cerr << "Failed to init shader renderer\n";
        return;
    }

    gl.genBuffers(1, &vbo);
    gl.genBuffers(1, &wireVbo);
}

// Úklid GPU prostředků.
RendererGLShader::~RendererGLShader()
{
    if (gl.isReady()) {
        if (vbo != 0) {
            gl.deleteBuffers(1, &vbo);
        }
        if (wireVbo != 0) {
            gl.deleteBuffers(1, &wireVbo);
        }
        if (program != 0) {
            gl.deleteProgram(program);
        }
    }
}

// Příprava frame: viewport + clear.
void RendererGLShader::beginFrame(int w, int h)
{
    glViewport(0, 0, w, h);
    glClearColor(0.85f, 0.85f, 0.88f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

// Render scény přes shadery.
void RendererGLShader::render(const Scene& scene, const OrbitCamera& camera, int w, int h)
{
    if (program == 0 || vbo == 0) {
        return;
    }

    // Režim kostky.
    if (scene.wireCubeOnly) {
        if (wireVbo == 0) {
            return;
        }
        if (!wireReady) {
            buildWireCube();
        }
    } else if (!meshReady) {
        if (scene.cubes.empty()) {
            return;
        }
        buildMeshFromColors(scene.cubes.front().colors);
    } else if (!scene.cubes.empty() && !colorsMatchCache(scene.cubes.front().colors)) {
        buildMeshFromColors(scene.cubes.front().colors);
    }

    // Aktivace programu a příprava společné projekce/kamery.
    gl.useProgram(program);

    const float aspect = (h == 0) ? 1.0f : static_cast<float>(w) / static_cast<float>(h);
    glm::mat4 projection = glm::frustum(-kFrustumHalf * aspect,
                                        kFrustumHalf * aspect,
                                        -kFrustumHalf,
                                        kFrustumHalf,
                                        kNearPlane,
                                        kFarPlane);

    // View matice z kamery.
    glm::mat4 view = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, -camera.getDistance()));
    view *= quaternionToMat4(camera.orientationRef());

    // Spojení projekce a view do jedné matice pro shader.
    glm::mat4 viewProj = projection * view;
    gl.uniformMatrix4fv(uViewProjLocation, 1, GL_FALSE, &viewProj[0][0]);

    // Napojení bufferu na atributy pozice/barvy.
    gl.bindBuffer(GL_ARRAY_BUFFER, scene.wireCubeOnly ? wireVbo : vbo);
    gl.enableVertexAttribArray(static_cast<GLuint>(aPositionLocation));
    gl.enableVertexAttribArray(static_cast<GLuint>(aColorLocation));

    gl.vertexAttribPointer(static_cast<GLuint>(aPositionLocation), 3, GL_FLOAT, GL_FALSE,
                           sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, px)));
    gl.vertexAttribPointer(static_cast<GLuint>(aColorLocation), 3, GL_FLOAT, GL_FALSE,
                           sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, r)));

    // Vykreslení: drátová kostka má pevný počet linek, jinak N instancí trojúhelníků.
    if (scene.wireCubeOnly) {
        CubeInstance cube;
        if (!scene.cubes.empty()) {
            cube = scene.cubes.front();
        }
        glm::mat4 model = glm::translate(glm::mat4(1.0f),
                                         glm::vec3(cube.T.position.x, cube.T.position.y, cube.T.position.z));
        model *= quaternionToMat4(cube.T.rotation);
        model = glm::scale(model, glm::vec3(cube.T.scale.x, cube.T.scale.y, cube.T.scale.z));

        gl.uniformMatrix4fv(uModelLocation, 1, GL_FALSE, &model[0][0]);
        glDrawArrays(GL_LINES, 0, 24);
    } else {
        for (const auto& cube : scene.cubes) {
            glm::mat4 model = glm::translate(glm::mat4(1.0f),
                                             glm::vec3(cube.T.position.x, cube.T.position.y, cube.T.position.z));
            model *= quaternionToMat4(cube.T.rotation);
            model = glm::scale(model, glm::vec3(cube.T.scale.x, cube.T.scale.y, cube.T.scale.z));

            gl.uniformMatrix4fv(uModelLocation, 1, GL_FALSE, &model[0][0]);
            glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size()));
        }
    }

    // Uklid atributů a programu.
    gl.disableVertexAttribArray(static_cast<GLuint>(aPositionLocation));
    gl.disableVertexAttribArray(static_cast<GLuint>(aColorLocation));
    gl.bindBuffer(GL_ARRAY_BUFFER, 0);
    gl.useProgram(0);
}

// Ukončení frame (bez swappu).
void RendererGLShader::endFrame()
{
    gl.bindBuffer(GL_ARRAY_BUFFER, 0);
}

// Sestavení VBO s čarami primitivní kostky.
void RendererGLShader::buildWireCube()
{
    if (wireVbo == 0) {
        return;
    }
    std::vector<Vertex> wireVertices;
    wireVertices.reserve(24);
    const float s = kWireCubeSize;
    const Vec3 corners[] = {
        {-s, -s, -s},
        { s, -s, -s},
        { s,  s, -s},
        {-s,  s, -s},
        {-s, -s,  s},
        { s, -s,  s},
        { s,  s,  s},
        {-s,  s,  s}
    };
    const int edges[][2] = {
        {0,1},{1,2},{2,3},{3,0},
        {4,5},{5,6},{6,7},{7,4},
        {0,4},{1,5},{2,6},{3,7}
    };
    Color wireColor{0.0f, 0.0f, 0.0f};
    for (const auto& edge : edges) {
        const Vec3& a = corners[edge[0]];
        const Vec3& b = corners[edge[1]];
        wireVertices.push_back({a.x, a.y, a.z, wireColor.r, wireColor.g, wireColor.b});
        wireVertices.push_back({b.x, b.y, b.z, wireColor.r, wireColor.g, wireColor.b});
    }

    gl.bindBuffer(GL_ARRAY_BUFFER, wireVbo);
    gl.bufferData(GL_ARRAY_BUFFER,
                  static_cast<GLsizeiptr>(wireVertices.size() * sizeof(Vertex)),
                  wireVertices.data(),
                  GL_STATIC_DRAW);
    gl.bindBuffer(GL_ARRAY_BUFFER, 0);
    wireReady = true;
}

// Kompilace/napojení shaderů a vyhledání uniformů/atributů.
bool RendererGLShader::initShaders()
{
    // Jednoduché shadery: jen barva vertexu a standardní MVP transformace.
    const char* vertexShaderSource =
        "#version 120\n"
        "attribute vec3 aPosition;\n"
        "attribute vec3 aColor;\n"
        "varying vec3 vColor;\n"
        "uniform mat4 uViewProj;\n"
        "uniform mat4 uModel;\n"
        "void main() {\n"
        "    vColor = aColor;\n"
        "    gl_Position = uViewProj * uModel * vec4(aPosition, 1.0);\n"
        "}\n";

    const char* fragmentShaderSource =
        "#version 120\n"
        "varying vec3 vColor;\n"
        "void main() {\n"
        "    gl_FragColor = vec4(vColor, 1.0);\n"
        "}\n";

    // Kompilace vertex shaderu.
    GLuint vertexShader = gl.createShader(GL_VERTEX_SHADER);
    gl.shaderSource(vertexShader, 1, &vertexShaderSource, nullptr);
    gl.compileShader(vertexShader);

    GLint compiled = 0;
    gl.getShaderiv(vertexShader, GL_COMPILE_STATUS, &compiled);
    if (compiled == GL_FALSE) {
        std::array<char, 512> log{};
        gl.getShaderInfoLog(vertexShader, static_cast<GLsizei>(log.size()), nullptr, log.data());
        std::cerr << "Vertex shader compile failed: " << log.data() << "\n";
        gl.deleteShader(vertexShader);
        return false;
    }

    // Kompilace fragment shaderu.
    GLuint fragmentShader = gl.createShader(GL_FRAGMENT_SHADER);
    gl.shaderSource(fragmentShader, 1, &fragmentShaderSource, nullptr);
    gl.compileShader(fragmentShader);

    gl.getShaderiv(fragmentShader, GL_COMPILE_STATUS, &compiled);
    if (compiled == GL_FALSE) {
        std::array<char, 512> log{};
        gl.getShaderInfoLog(fragmentShader, static_cast<GLsizei>(log.size()), nullptr, log.data());
        std::cerr << "Fragment shader compile failed: " << log.data() << "\n";
        gl.deleteShader(vertexShader);
        gl.deleteShader(fragmentShader);
        return false;
    }

    // Linkování programu z obou shaderů.
    program = gl.createProgram();
    gl.attachShader(program, vertexShader);
    gl.attachShader(program, fragmentShader);
    gl.linkProgram(program);

    GLint linked = 0;
    gl.getProgramiv(program, GL_LINK_STATUS, &linked);
    if (linked == GL_FALSE) {
        std::array<char, 512> log{};
        gl.getProgramInfoLog(program, static_cast<GLsizei>(log.size()), nullptr, log.data());
        std::cerr << "Shader link failed: " << log.data() << "\n";
        gl.deleteShader(vertexShader);
        gl.deleteShader(fragmentShader);
        gl.deleteProgram(program);
        program = 0;
        return false;
    }

    gl.deleteShader(vertexShader);
    gl.deleteShader(fragmentShader);

    // Nalezení umístění uniformů/atributů.
    uViewProjLocation = gl.getUniformLocation(program, "uViewProj");
    uModelLocation = gl.getUniformLocation(program, "uModel");
    aPositionLocation = gl.getAttribLocation(program, "aPosition");
    aColorLocation = gl.getAttribLocation(program, "aColor");

    if (uViewProjLocation < 0 || uModelLocation < 0 || aPositionLocation < 0 || aColorLocation < 0) {
        std::cerr << "Shader attribute/uniform lookup failed\n";
        gl.deleteProgram(program);
        program = 0;
        return false;
    }

    return true;
}

// Přestavba mesh (trojúhelníky) z barev kostky.
void RendererGLShader::buildMeshFromColors(const RubikColors& colors)
{
    vertices.clear();
    vertices.reserve(6 * 9 * 2 * 3);

    Color plastic{0.15f, 0.15f, 0.17f};
    addPlasticFace(vertices, Front, 1.0f, plastic);
    addPlasticFace(vertices, Back, 1.0f, plastic);
    addPlasticFace(vertices, Left, 1.0f, plastic);
    addPlasticFace(vertices, Right, 1.0f, plastic);
    addPlasticFace(vertices, Up, 1.0f, plastic);
    addPlasticFace(vertices, Down, 1.0f, plastic);

    addRubikFace(vertices, Front, 1.0f, colors.front, kStickerInset);
    addRubikFace(vertices, Back, 1.0f, colors.back, kStickerInset);
    addRubikFace(vertices, Left, 1.0f, colors.left, kStickerInset);
    addRubikFace(vertices, Right, 1.0f, colors.right, kStickerInset);
    addRubikFace(vertices, Up, 1.0f, colors.up, kStickerInset);
    addRubikFace(vertices, Down, 1.0f, colors.down, kStickerInset);

    gl.bindBuffer(GL_ARRAY_BUFFER, vbo);
    gl.bufferData(GL_ARRAY_BUFFER,
                  static_cast<GLsizeiptr>(vertices.size() * sizeof(Vertex)),
                  vertices.data(),
                  GL_STATIC_DRAW);
    gl.bindBuffer(GL_ARRAY_BUFFER, 0);

    cachedColors = colors;
    hasCachedColors = true;
    meshReady = true;
}

// Cache kontrola barev.
bool RendererGLShader::colorsMatchCache(const RubikColors& colors) const
{
    if (!hasCachedColors) {
        return false;
    }
    return std::memcmp(&cachedColors, &colors, sizeof(RubikColors)) == 0;
}

// Rozdělení čtyřúhelníku na dva trojúhelníky.
void RendererGLShader::appendQuad(std::vector<Vertex>& out,
                                  const Vec3& p0,
                                  const Vec3& p1,
                                  const Vec3& p2,
                                  const Vec3& p3,
                                  const Color& color)
{
    out.push_back({p0.x, p0.y, p0.z, color.r, color.g, color.b});
    out.push_back({p1.x, p1.y, p1.z, color.r, color.g, color.b});
    out.push_back({p2.x, p2.y, p2.z, color.r, color.g, color.b});

    out.push_back({p0.x, p0.y, p0.z, color.r, color.g, color.b});
    out.push_back({p2.x, p2.y, p2.z, color.r, color.g, color.b});
    out.push_back({p3.x, p3.y, p3.z, color.r, color.g, color.b});
}

// Vykreslení stěny rubikovy kostky s nálepkami.
void RendererGLShader::addRubikFace(std::vector<Vertex>& out,
                                    Face face,
                                    float size,
                                    const FaceGrid3x3& colors,
                                    float inset)
{
    const float min = -size;
    const float max = size;
    const float step = (max - min) / 3.0f;
    const float lift = kStickerLift;

    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) {
            float u0 = min + c * step;
            float u1 = u0 + step;
            float v0 = min + r * step;
            float v1 = v0 + step;

            u0 += inset;
            u1 -= inset;
            v0 += inset;
            v1 -= inset;

            Vec3 p0{};
            Vec3 p1{};
            Vec3 p2{};
            Vec3 p3{};

            switch (face) {
                case Front: {
                    const float z = +size + lift;
                    p0 = {u0, v0, z};
                    p1 = {u1, v0, z};
                    p2 = {u1, v1, z};
                    p3 = {u0, v1, z};
                } break;
                case Back: {
                    const float z = -size - lift;
                    p0 = {u1, v0, z};
                    p1 = {u0, v0, z};
                    p2 = {u0, v1, z};
                    p3 = {u1, v1, z};
                } break;
                case Left: {
                    const float x = -size - lift;
                    p0 = {x, v0, u0};
                    p1 = {x, v0, u1};
                    p2 = {x, v1, u1};
                    p3 = {x, v1, u0};
                } break;
                case Right: {
                    const float x = +size + lift;
                    p0 = {x, v0, u1};
                    p1 = {x, v0, u0};
                    p2 = {x, v1, u0};
                    p3 = {x, v1, u1};
                } break;
                case Up: {
                    const float y = +size + lift;
                    p0 = {u0, y, v1};
                    p1 = {u1, y, v1};
                    p2 = {u1, y, v0};
                    p3 = {u0, y, v0};
                } break;
                case Down: {
                    const float y = -size - lift;
                    p0 = {u0, y, v0};
                    p1 = {u1, y, v0};
                    p2 = {u1, y, v1};
                    p3 = {u0, y, v1};
                } break;
            }

            appendQuad(out, p0, p1, p2, p3, colors[r][c]);
        }
    }
}

// Vykreslení plastové stěny.
void RendererGLShader::addPlasticFace(std::vector<Vertex>& out,
                                      Face face,
                                      float size,
                                      Color color)
{
    const float s = size;
    Vec3 p0{};
    Vec3 p1{};
    Vec3 p2{};
    Vec3 p3{};

    switch (face) {
        case Front:
            p0 = {-s, -s, s};
            p1 = {s, -s, s};
            p2 = {s, s, s};
            p3 = {-s, s, s};
            break;
        case Back:
            p0 = {s, -s, -s};
            p1 = {-s, -s, -s};
            p2 = {-s, s, -s};
            p3 = {s, s, -s};
            break;
        case Left:
            p0 = {-s, -s, -s};
            p1 = {-s, -s, s};
            p2 = {-s, s, s};
            p3 = {-s, s, -s};
            break;
        case Right:
            p0 = {s, -s, s};
            p1 = {s, -s, -s};
            p2 = {s, s, -s};
            p3 = {s, s, s};
            break;
        case Up:
            p0 = {-s, s, s};
            p1 = {s, s, s};
            p2 = {s, s, -s};
            p3 = {-s, s, -s};
            break;
        case Down:
            p0 = {-s, -s, -s};
            p1 = {s, -s, -s};
            p2 = {s, -s, s};
            p3 = {-s, -s, s};
            break;
    }

    appendQuad(out, p0, p1, p2, p3, color);
}
