#include "RendererGL2Immediate.h"
// Legacy OpenGL 2.1 renderer s přímým kreslením.

#include <cstddef>
#include <cstring>

#include "../app/Scene.h"
#include "../app/OrbitCamera.h"
#include "quaternion_algebra.h"

namespace {
// Konstanty a pomocné rutiny pro legacy renderer.
constexpr float kStickerInset = 0.06f;
constexpr float kStickerLift = 0.02f;
constexpr float kWireCubeSize = 1.0f;

// Vykreslení primitivní (wired) kostky jako sada čar.
void drawWireCubeLines(float size)
{
    const float s = size;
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

    glBegin(GL_LINES);
    for (const auto& edge : edges) {
        const Vec3& a = corners[edge[0]];
        const Vec3& b = corners[edge[1]];
        glVertex3f(a.x, a.y, a.z);
        glVertex3f(b.x, b.y, b.z);
    }
    glEnd();
}
}

// Inicializace VBO pro starší OpenGL.
RendererGL2Immediate::RendererGL2Immediate()
{
    glGenBuffers(1, &vbo);
}

// Úklid GPU prostředků.
RendererGL2Immediate::~RendererGL2Immediate()
{
    if (vbo != 0) {
        glDeleteBuffers(1, &vbo);
    }
}

// Příprava frame: viewport + clear.
void RendererGL2Immediate::beginFrame(int w, int h)
{
    glViewport(0, 0, w, h);

    glClearColor(0.85f, 0.85f, 0.88f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

// Render scény přes fixed pipeline.
void RendererGL2Immediate::render(const Scene& scene, const OrbitCamera& camera, int w, int h)
{
    if (vbo == 0) {
        return;
    }

    // Primitivní režim; jen obrys kostky.
    if (scene.wireCubeOnly) {
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        const float aspect = (h == 0) ? 1.0f : (float)w / (float)h;
        glFrustum(-0.8f*aspect, 0.8f*aspect, -0.8f, 0.8f, 1, 300.0);

        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        glTranslatef(0, 0, -camera.getDistance());

        float Rcam[16];
        camera.orientationRef().toMatrix(Rcam);
        glMultMatrixf(Rcam);

        CubeInstance cube;
        if (!scene.cubes.empty()) {
            cube = scene.cubes.front();
        }

        glPushMatrix();
        glTranslatef(cube.T.position.x, cube.T.position.y, cube.T.position.z);
        float Robj[16];
        cube.T.rotation.toMatrix(Robj);
        glMultMatrixf(Robj);
        glScalef(cube.T.scale.x, cube.T.scale.y, cube.T.scale.z);

        glColor3f(0.0f, 0.0f, 0.0f);
        drawWireCubeLines(kWireCubeSize);
        glPopMatrix();
        return; // konec
    }

    ///////////////
    // rubikovky //
    ///////////////
    // vygenerovat mesh kostky jen na začátku
    if (!meshReady) {
        if (scene.cubes.empty()) {
            return;
        }
        buildMeshFromColors(scene.cubes.front().colors);
    } else if (!scene.cubes.empty() && !colorsMatchCache(scene.cubes.front().colors)) {
        buildMeshFromColors(scene.cubes.front().colors);
    }

    // Projekce
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    const float aspect = (h == 0) ? 1.0f : (float)w / (float)h;
    glFrustum(-0.8f*aspect, 0.8f*aspect, -0.8f, 0.8f, 1, 300.0);

    // View (kamera)
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glTranslatef(0, 0, -camera.getDistance());

    float Rcam[16];
    camera.orientationRef().toMatrix(Rcam);
    glMultMatrixf(Rcam);

    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(3, GL_FLOAT, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, px)));
    glColorPointer(3, GL_FLOAT, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, r)));

    // Vykreslení všech kostek (připraveno na N instancí).
    for (const auto& cube : scene.cubes) {
        glPushMatrix();

        // Per-instance transform.
        glTranslatef(cube.T.position.x, cube.T.position.y, cube.T.position.z);

        float Robj[16];
        cube.T.rotation.toMatrix(Robj);
        glMultMatrixf(Robj);

        glScalef(cube.T.scale.x, cube.T.scale.y, cube.T.scale.z);

        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size()));

        glPopMatrix();
    }

    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

// Konec frame (GLFW provede swap).
// Konec frame (GLFW provede swap).
void RendererGL2Immediate::endFrame()
{
    // nic – swap řeší GLFW v main/app
}

// Přestavba mesh z barev kostky.
void RendererGL2Immediate::buildMeshFromColors(const RubikColors& colors)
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

    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(vertices.size() * sizeof(Vertex)),
                 vertices.data(),
                 GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    cachedColors = colors;
    hasCachedColors = true;
    meshReady = true;
}

// Cache kontrola barev.
bool RendererGL2Immediate::colorsMatchCache(const RubikColors& colors) const
{
    if (!hasCachedColors) {
        return false;
    }
    return std::memcmp(&cachedColors, &colors, sizeof(RubikColors)) == 0;
}

// Rozdělení čtyřúhelníku na dva trojúhelníky.
void RendererGL2Immediate::appendQuad(std::vector<Vertex>& out,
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

// Vykreslení stěny rubikovky s nálepkami.
void RendererGL2Immediate::addRubikFace(std::vector<Vertex>& out,
                                        Face face,
                                        float size,
                                        const FaceGrid3x3& colors,
                                        float inset)
{
    const float min = -size;
    const float max =  size;
    const float step = (max - min) / 3.0f;
    const float lift = kStickerLift;

    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) {
            float u0 = min + c * step;
            float u1 = u0 + step;
            float v0 = min + r * step;
            float v1 = v0 + step;

            u0 += inset; u1 -= inset;
            v0 += inset; v1 -= inset;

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

// Vykreslení stěny.
void RendererGL2Immediate::addPlasticFace(std::vector<Vertex>& out,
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
