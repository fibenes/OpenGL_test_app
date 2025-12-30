#include "RendererCPU.h"
// CPU renderer: vlastní maticová matematika a rasterizace do bufferu.

#include <algorithm>
#include <cmath>
#include <cstring>

#include "../app/Scene.h"
#include "../app/OrbitCamera.h"
#include "quaternion_algebra.h"

namespace {
// Lokální matematika a konstanty pro software rendering.
constexpr float kStickerInset = 0.06f;
constexpr float kStickerLift = 0.02f;
constexpr float kStickerDepthBias = -0.0035f;
struct Vec4 {
    float x, y, z, w;
};

struct Mat4 {
    float m[16];
};

// Jednotková matice 4x4.
Mat4 identity()
{
    Mat4 out{};
    out.m[0] = out.m[5] = out.m[10] = out.m[15] = 1.0f;
    return out;
}

// Násobení matic 4x4 (sloupcové uspořádání).
Mat4 multiplyMat4(const Mat4& a, const Mat4& b)
{
    Mat4 out{};
    for (int c = 0; c < 4; ++c) {
        for (int r = 0; r < 4; ++r) {
            out.m[c * 4 + r] = a.m[0 * 4 + r] * b.m[c * 4 + 0]
                             + a.m[1 * 4 + r] * b.m[c * 4 + 1]
                             + a.m[2 * 4 + r] * b.m[c * 4 + 2]
                             + a.m[3 * 4 + r] * b.m[c * 4 + 3];
        }
    }
    return out;
}

// Násobení matice a vektoru.
Vec4 multiplyVec4(const Mat4& m, const Vec4& v)
{
    return {
        m.m[0] * v.x + m.m[4] * v.y + m.m[8] * v.z + m.m[12] * v.w,
        m.m[1] * v.x + m.m[5] * v.y + m.m[9] * v.z + m.m[13] * v.w,
        m.m[2] * v.x + m.m[6] * v.y + m.m[10] * v.z + m.m[14] * v.w,
        m.m[3] * v.x + m.m[7] * v.y + m.m[11] * v.z + m.m[15] * v.w
    };
}

// Translační matice.
Mat4 translation(const Vec3& t)
{
    Mat4 out = identity();
    out.m[12] = t.x;
    out.m[13] = t.y;
    out.m[14] = t.z;
    return out;
}

// Měřítko (scale) matice.
Mat4 scale(const Vec3& s)
{
    Mat4 out{};
    out.m[0] = s.x;
    out.m[5] = s.y;
    out.m[10] = s.z;
    out.m[15] = 1.0f;
    return out;
}

// Rotace z quaternionu.
Mat4 rotationFromQuaternion(const Quaternion& q)
{
    Mat4 out{};
    q.toMatrix(out.m);
    return out;
}

// Perspektivní projekční matice (frustum).
Mat4 frustum(float left, float right, float bottom, float top, float nearVal, float farVal)
{
    Mat4 out{};
    const float rl = right - left;
    const float tb = top - bottom;
    const float fn = farVal - nearVal;

    out.m[0] = (2.0f * nearVal) / rl;
    out.m[5] = (2.0f * nearVal) / tb;
    out.m[8] = (right + left) / rl;
    out.m[9] = (top + bottom) / tb;
    out.m[10] = -(farVal + nearVal) / fn;
    out.m[11] = -1.0f;
    out.m[14] = -(2.0f * farVal * nearVal) / fn;
    return out;
}

struct ScreenVertex {
    float x;
    float y;
    double z;
};

// Znaménko plochy pro rasterizaci trojúhelníku.
double edgeFunction(const ScreenVertex& a, const ScreenVertex& b, double x, double y)
{
    return (x - a.x) * (b.y - a.y) - (y - a.y) * (b.x - a.x);
}
}

// Příprava bufferů a vyčištění pozadí.
void RendererCPU::beginFrame(int w, int h)
{
    if (w <= 0 || h <= 0) {
        return;
    }

    if (w != width || h != height) {
        width = w;
        height = h;
        colorBuffer.resize(static_cast<size_t>(width * height * 3));
        depthBuffer.resize(static_cast<size_t>(width * height));
    }

    const Color clear{0.85f, 0.85f, 0.88f};
    const unsigned char r = static_cast<unsigned char>(std::clamp(clear.r, 0.0f, 1.0f) * 255.0f);
    const unsigned char g = static_cast<unsigned char>(std::clamp(clear.g, 0.0f, 1.0f) * 255.0f);
    const unsigned char b = static_cast<unsigned char>(std::clamp(clear.b, 0.0f, 1.0f) * 255.0f);

    for (int i = 0; i < width * height; ++i) {
        colorBuffer[static_cast<size_t>(i * 3 + 0)] = r;
        colorBuffer[static_cast<size_t>(i * 3 + 1)] = g;
        colorBuffer[static_cast<size_t>(i * 3 + 2)] = b;
    }
    if (!wireCubeOnly) {
        for (int i = 0; i < width * height; ++i) {
            depthBuffer[static_cast<size_t>(i)] = 1.0;
        }
    }
}

// Hlavní render: primitivní kostka nebo rubikovky.
void RendererCPU::render(const Scene& scene, const OrbitCamera& camera, int w, int h)
{
    if (w <= 0 || h <= 0) {
        return;
    }

    if (scene.wireCubeOnly) {
        const float aspect = (h == 0) ? 1.0f : static_cast<float>(w) / static_cast<float>(h);
        Mat4 projection = frustum(-0.8f * aspect, 0.8f * aspect, -0.8f, 0.8f, 1.0f, 300.0f);

        Mat4 viewTranslate = translation({0.0f, 0.0f, -camera.getDistance()});
        Mat4 viewRotate = rotationFromQuaternion(camera.orientationRef());
        Mat4 view = multiplyMat4(viewTranslate, viewRotate);

        CubeInstance cube;
        if (!scene.cubes.empty()) {
            cube = scene.cubes.front();
        }

        Mat4 model = multiplyMat4(translation(cube.T.position),
                                  multiplyMat4(rotationFromQuaternion(cube.T.rotation), scale(cube.T.scale)));
        Mat4 mvp = multiplyMat4(projection, multiplyMat4(view, model));

        auto projectVertex = [this](const Mat4& mvp, const Vec3& pos, ScreenVertex& out) -> bool {
            Vec4 position{pos.x, pos.y, pos.z, 1.0f};
            Vec4 clip = multiplyVec4(mvp, position);
            if (clip.w <= 0.0001f) {
                return false;
            }
            const double invW = 1.0 / static_cast<double>(clip.w);
            const double ndcX = static_cast<double>(clip.x) * invW;
            const double ndcY = static_cast<double>(clip.y) * invW;
            const double ndcZ = static_cast<double>(clip.z) * invW;

            out.x = static_cast<float>((ndcX * 0.5 + 0.5) * static_cast<double>(width - 1));
            out.y = static_cast<float>((ndcY * 0.5 + 0.5) * static_cast<double>(height - 1));
            out.z = ndcZ * 0.5 + 0.5;
            return true;
        };

        auto drawLine = [this](int x0, int y0, int x1, int y1, const Color& col) {
            int dx = std::abs(x1 - x0);
            int sx = x0 < x1 ? 1 : -1;
            int dy = -std::abs(y1 - y0);
            int sy = y0 < y1 ? 1 : -1;
            int err = dx + dy;
            while (true) {
                if (x0 >= 0 && x0 < width && y0 >= 0 && y0 < height) {
                    const size_t idx = static_cast<size_t>(y0 * width + x0);
                    const size_t colorIdx = idx * 3;
                    colorBuffer[colorIdx + 0] = static_cast<unsigned char>(std::clamp(col.r, 0.0f, 1.0f) * 255.0f);
                    colorBuffer[colorIdx + 1] = static_cast<unsigned char>(std::clamp(col.g, 0.0f, 1.0f) * 255.0f);
                    colorBuffer[colorIdx + 2] = static_cast<unsigned char>(std::clamp(col.b, 0.0f, 1.0f) * 255.0f);
                }
                if (x0 == x1 && y0 == y1) {
                    break;
                }
                int e2 = 2 * err;
                if (e2 >= dy) {
                    err += dy;
                    x0 += sx;
                }
                if (e2 <= dx) {
                    err += dx;
                    y0 += sy;
                }
            }
        };

        const float s = 1.0f;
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
        const Color wireColor{0.0f, 0.0f, 0.0f};
        for (const auto& edge : edges) {
            ScreenVertex a{}, b{};
            if (!projectVertex(mvp, corners[edge[0]], a) || !projectVertex(mvp, corners[edge[1]], b)) {
                continue;
            }
            drawLine(static_cast<int>(std::round(a.x)), static_cast<int>(std::round(a.y)),
                     static_cast<int>(std::round(b.x)), static_cast<int>(std::round(b.y)), wireColor);
        }
        return;
    }

    if (!meshReady) {
        if (scene.cubes.empty()) {
            return;
        }
        buildMeshFromColors(scene.cubes.front().colors);
    } else if (!scene.cubes.empty() && !colorsMatchCache(scene.cubes.front().colors)) {
        buildMeshFromColors(scene.cubes.front().colors);
    }

    const float aspect = (h == 0) ? 1.0f : static_cast<float>(w) / static_cast<float>(h);
    Mat4 projection = frustum(-0.8f * aspect, 0.8f * aspect, -0.8f, 0.8f, 1.0f, 300.0f);

    Mat4 viewTranslate = translation({0.0f, 0.0f, -camera.getDistance()});
    Mat4 viewRotate = rotationFromQuaternion(camera.orientationRef());
    Mat4 view = multiplyMat4(viewTranslate, viewRotate);

    auto projectVertex = [this](const Mat4& mvp, const Vec3& pos, ScreenVertex& out) -> bool {
        Vec4 position{pos.x, pos.y, pos.z, 1.0f};
        Vec4 clip = multiplyVec4(mvp, position);
        if (clip.w <= 0.0001f) {
            return false;
        }
        const double invW = 1.0 / static_cast<double>(clip.w);
        const double ndcX = static_cast<double>(clip.x) * invW;
        const double ndcY = static_cast<double>(clip.y) * invW;
        const double ndcZ = static_cast<double>(clip.z) * invW;

        const float halfW = static_cast<float>(width - 1) * 0.5f;
        const float halfH = static_cast<float>(height - 1) * 0.5f;
        out.x = static_cast<float>((ndcX * 0.5 + 0.5) * static_cast<double>(width - 1));
        out.y = static_cast<float>((ndcY * 0.5 + 0.5) * static_cast<double>(height - 1));
        out.z = ndcZ * 0.5 + 0.5;
        return true;
    };

    auto rasterizeTriangle = [this](const ScreenVertex& v0, const ScreenVertex& v1,
                                   const ScreenVertex& v2, const Color& col) {
        const float minXf = std::min({v0.x, v1.x, v2.x});
        const float maxXf = std::max({v0.x, v1.x, v2.x});
        const float minYf = std::min({v0.y, v1.y, v2.y});
        const float maxYf = std::max({v0.y, v1.y, v2.y});

        int minX = std::max(0, static_cast<int>(std::floor(minXf)));
        int maxX = std::min(width - 1, static_cast<int>(std::ceil(maxXf)));
        int minY = std::max(0, static_cast<int>(std::floor(minYf)));
        int maxY = std::min(height - 1, static_cast<int>(std::ceil(maxYf)));

        double area = edgeFunction(v0, v1, v2.x, v2.y);
        constexpr double frontFaceSign = -1.0;
        if (area * frontFaceSign <= 1e-12) {
            return;
        }

        area *= frontFaceSign;
        const double invArea = 1.0 / area;

        const unsigned char r = static_cast<unsigned char>(std::clamp(col.r, 0.0f, 1.0f) * 255.0f);
        const unsigned char g = static_cast<unsigned char>(std::clamp(col.g, 0.0f, 1.0f) * 255.0f);
        const unsigned char b = static_cast<unsigned char>(std::clamp(col.b, 0.0f, 1.0f) * 255.0f);

        for (int y = minY; y <= maxY; ++y) {
            for (int x = minX; x <= maxX; ++x) {
                const double px = static_cast<double>(x) + 0.5;
                const double py = static_cast<double>(y) + 0.5;

                double w0 = edgeFunction(v1, v2, px, py) * frontFaceSign;
                double w1 = edgeFunction(v2, v0, px, py) * frontFaceSign;
                double w2 = edgeFunction(v0, v1, px, py) * frontFaceSign;

                if (w0 < 0.0 || w1 < 0.0 || w2 < 0.0) {
                    continue;
                }

                w0 *= invArea;
                w1 *= invArea;
                w2 *= invArea;

                double depth = v0.z * w0 + v1.z * w1 + v2.z * w2;
                if (depth < 0.0 || depth > 1.0) {
                    continue;
                }

                const size_t idx = static_cast<size_t>(y * width + x);
                if (depth < depthBuffer[idx]) {
                    depthBuffer[idx] = depth;
                    const size_t colorIdx = idx * 3;
                    colorBuffer[colorIdx + 0] = r;
                    colorBuffer[colorIdx + 1] = g;
                    colorBuffer[colorIdx + 2] = b;
                }
            }
        }
    };

    for (const auto& cube : scene.cubes) {
        Mat4 modelTranslate = translation(cube.T.position);
        Mat4 modelRotate = rotationFromQuaternion(cube.T.rotation);
        Mat4 modelScale = scale(cube.T.scale);
        Mat4 model = multiplyMat4(modelTranslate, multiplyMat4(modelRotate, modelScale));
        Mat4 mvp = multiplyMat4(projection, multiplyMat4(view, model));

        for (const auto& tri : triangles) {
            ScreenVertex v0{}, v1{}, v2{};
            if (!projectVertex(mvp, tri.p0, v0) || !projectVertex(mvp, tri.p1, v1) ||
                !projectVertex(mvp, tri.p2, v2)) {
                continue;
            }
            const double bias = static_cast<double>(tri.depthBias);
            v0.z = std::clamp(v0.z + bias, 0.0, 1.0);
            v1.z = std::clamp(v1.z + bias, 0.0, 1.0);
            v2.z = std::clamp(v2.z + bias, 0.0, 1.0);
            rasterizeTriangle(v0, v1, v2, tri.color);
        }
    }
}

// Odeslání CPU bufferu do OpenGL (glDrawPixels).
void RendererCPU::endFrame()
{
    if (width <= 0 || height <= 0 || colorBuffer.empty()) {
        return;
    }

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    glRasterPos2f(-1.0f, -1.0f);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glDrawPixels(width, height, GL_RGB, GL_UNSIGNED_BYTE, colorBuffer.data());
}

// Rozdělení čtyřúhelníku na dva trojúhelníky.
void RendererCPU::appendQuad(std::vector<Triangle>& out,
                             const Vec3& p0,
                             const Vec3& p1,
                             const Vec3& p2,
                             const Vec3& p3,
                             const Color& color,
                             float depthBias)
{
    out.push_back({p0, p1, p2, color, depthBias});
    out.push_back({p0, p2, p3, color, depthBias});
}

// Vykreslení jedné rubikové stěny (s nálepkami).
void RendererCPU::addRubikFace(std::vector<Triangle>& out,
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

            appendQuad(out, p0, p1, p2, p3, colors[r][c], kStickerDepthBias);
        }
    }
}

// Vykreslení plastové stěny (bez nálepek).
void RendererCPU::addPlasticFace(std::vector<Triangle>& out,
                                 Face face,
                                 float size,
                                 const Color& color)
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

    appendQuad(out, p0, p1, p2, p3, color, 0.0f);
}

// Přestavba CPU mesh z barev kostky.
void RendererCPU::buildMeshFromColors(const RubikColors& colors)
{
    triangles.clear();
    triangles.reserve(6 * 9 * 2 * 3);

    Color plastic{0.15f, 0.15f, 0.17f};
    addPlasticFace(triangles, Front, 1.0f, plastic);
    addPlasticFace(triangles, Back, 1.0f, plastic);
    addPlasticFace(triangles, Left, 1.0f, plastic);
    addPlasticFace(triangles, Right, 1.0f, plastic);
    addPlasticFace(triangles, Up, 1.0f, plastic);
    addPlasticFace(triangles, Down, 1.0f, plastic);

    addRubikFace(triangles, Front, 1.0f, colors.front, kStickerInset);
    addRubikFace(triangles, Back, 1.0f, colors.back, kStickerInset);
    addRubikFace(triangles, Left, 1.0f, colors.left, kStickerInset);
    addRubikFace(triangles, Right, 1.0f, colors.right, kStickerInset);
    addRubikFace(triangles, Up, 1.0f, colors.up, kStickerInset);
    addRubikFace(triangles, Down, 1.0f, colors.down, kStickerInset);

    cachedColors = colors;
    hasCachedColors = true;
    meshReady = true;
}

// Kontrola, zda se barvy nezměnily (cache).
bool RendererCPU::colorsMatchCache(const RubikColors& colors) const
{
    if (!hasCachedColors) {
        return false;
    }
    return std::memcmp(&cachedColors, &colors, sizeof(RubikColors)) == 0;
}
