#include "App.h"

#define GL_SILENCE_DEPRECATION
#include <GLFW/glfw3.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <random>

// Pomocná funkce: vyplní celou stěnu jednou barvou.
static FaceGrid3x3 makeSolidFace(Color c)
{
    FaceGrid3x3 f{};
    for (int r = 0; r < 3; ++r)
        for (int col = 0; col < 3; ++col)
            f[r][col] = c;
    return f;
}

// Rychlá kontrola, jestli je quaternion jednotkový (bez rotace).
bool isIdentityQuat(const Quaternion& q)
{
    constexpr float kEpsilon = 1e-5f;
    return std::abs(q.x) < kEpsilon && std::abs(q.y) < kEpsilon &&
           std::abs(q.z) < kEpsilon && std::abs(q.w - 1.0f) < kEpsilon;
}

// Konstruktor appky: uloží renderer a připraví scénu.
App::App(std::unique_ptr<IRenderer> r, const AppConfig& config)
: config(config)
, renderer(std::move(r))
{
    if (renderer) {
        renderer->setWireCubeOnly(config.wireCubeOnly);
    }
    initScene();
}

// Přenastavení konfigurace (např. při benchmarku).
void App::configure(const AppConfig& newConfig)
{
    config = newConfig;
    if (renderer) {
        renderer->setWireCubeOnly(config.wireCubeOnly);
    }
    lastTime = 0.0;
    needsRedraw = true;
    camera.orientationRef() = Quaternion::identity();
    trackball = TrackballController{};
    initScene();
}

// Vytvoření scény (jedna nebo mřížka kostek podle configu).
void App::initScene()
{
    // šablona kostky s barvami jednotlivých stěn
    CubeInstance cube1;
    //cube1.id = 1;

    // Barvy jednotlivých stěn
    cube1.colors.front = makeSolidFace({0.2f, 0.8f, 0.2f});    // green
    cube1.colors.back  = makeSolidFace({0.2f, 0.3f, 0.9f});    // blue
    cube1.colors.left  = makeSolidFace({1.0f, 0.5f, 0.1f});    // orange
    cube1.colors.right = makeSolidFace({0.95f,0.2f, 0.2f});    // red
    cube1.colors.up    = makeSolidFace({0.95f,0.95f,0.95f});   // white
    cube1.colors.down  = makeSolidFace({0.95f,0.9f, 0.2f});    // yellow

    //scene.cubes.push_back(cube1);

    std::mt19937 rng(config.seed);
    std::uniform_real_distribution<float> dist(0.0, 4.0f);

    scene.cubes.clear();
    scene.wireCubeOnly = config.wireCubeOnly;

    // Režim: jen primitivní kostka z hran.
    if (config.wireCubeOnly) {
        CubeInstance cube_x = cube1;
        cube_x.id = 1;
        cube_x.spinning = false;
        cube_x.T.position = {0.0f, 0.0f, 0.0f};
        scene.cubes.push_back(cube_x);

        const float defaultDistance = 6.0f;
        camera.setDistance(defaultDistance);
        needsRedraw = true;
        return;
    }

    // Režim: mřížka rubikovek (n x n x n).
    const float spacing = 4.0f;
    const int side = std::max(1, config.cubeSideLength);
    const int totalCount = side * side * side;
    const float halfExtent = (static_cast<float>(side - 1) * spacing) * 0.5f;

    int id = 1;
    for (int i = 0; i < side && static_cast<int>(scene.cubes.size()) < totalCount; ++i) {
        for (int j = 0; j < side && static_cast<int>(scene.cubes.size()) < totalCount; ++j) {
            for (int k = 0; k < side && static_cast<int>(scene.cubes.size()) < totalCount; ++k) {
                CubeInstance cube_x = cube1;
                cube_x.id = id++;
                cube_x.T.position = {
                    spacing * static_cast<float>(i) - halfExtent,
                    spacing * static_cast<float>(j) - halfExtent,
                    spacing * static_cast<float>(k) - halfExtent
                };
                cube_x.spinning = true;
                cube_x.angularVelocity = {dist(rng), dist(rng), dist(rng)};
                scene.cubes.push_back(cube_x);
            }
        }
    }

    const float defaultDistance = 15.0f;
    const float gridExtent = static_cast<float>(side) * spacing;
    camera.setDistance(std::max(defaultDistance, gridExtent * 1.2f));
    needsRedraw = true;
}

// Zoom kamery kolečkem myši.
void App::onScroll(double yoffset)
{
    float d = camera.getDistance();
    d -= static_cast<float>(yoffset) * 0.4f;
    camera.setDistance(d);
}

// Vynucení překreslení při změnách okna.
void App::requestRedraw()
{
    needsRedraw = true;
}

// Aktualizace scény + volání rendereru v jednom kroku.
FrameTimings App::updateAndRender(GLFWwindow* window)
{

    using clock = std::chrono::steady_clock;
    auto updateStart = clock::now();

    bool sceneChanged = false;
    int w, h;
    glfwGetFramebufferSize(window, &w, &h);

    double currentTime = glfwGetTime();
    double deltaTime = currentTime - lastTime;
    if (lastTime == 0.0) {
        deltaTime = 0.0;
    }
    lastTime = currentTime;

    // Interaktivní režim: trackball ovládá kameru.
    if (config.interactive) {
        double x, y;
        glfwGetCursorPos(window, &x, &y);

        const bool lmbDown = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;

        // Trackball -> aplikujeme na kameru (orbit kolem scény)
        Quaternion dq = trackball.update(lmbDown, x, y, w, h);

        if (!isIdentityQuat(dq)) {
            camera.orientationRef() = (dq * camera.orientationRef()).normalized();
            sceneChanged = true;
        }
    // Neinteraktivní režim / volitelná animace: automatická rotace kamery.
    }
    if (config.mode == WorkloadMode::Dynamic && (!config.interactive || config.autoRotateCamera)) {
        constexpr float kRotationPeriodSeconds = 8.0f;
        constexpr double kPi = 3.14159265358979323846;
        constexpr float kAngularSpeed = static_cast<float>(2.0 * kPi) / kRotationPeriodSeconds;
        Quaternion dq = Quaternion::fromAxisAngle({0.0f, 1.0f, 0.0f},
                                                  static_cast<float>(deltaTime) * kAngularSpeed);
        camera.orientationRef() = (dq * camera.orientationRef()).normalized();
        sceneChanged = true;
    }

    // rotace objektu pomocí quaternionu (pro každou kostku)
    for (auto& cube : scene.cubes) {
        if (!cube.spinning) continue;

        Vec3 w = cube.angularVelocity;                // rad/s
        float speed = length(w);                      // rad/s

        if (speed > 0.0f) {
            Vec3 axis = normalize(w);                 // osa rotace
            Quaternion dq = Quaternion::fromAxisAngle(
                axis,
                speed * static_cast<float>(deltaTime) // rad za frame
            );
            cube.T.rotation = (dq * cube.T.rotation).normalized();
            sceneChanged = true;
        }
    }

    auto updateEnd = clock::now();
    FrameTimings timings;
    timings.updateMs = std::chrono::duration<double, std::milli>(updateEnd - updateStart).count();
    timings.updated = sceneChanged;

    if (needsRedraw || sceneChanged) {
        renderer->beginFrame(w, h);
        renderer->render(scene, camera, w, h);
        renderer->endFrame();
        auto renderEnd = clock::now();
        timings.renderBuildMs = std::chrono::duration<double, std::milli>(renderEnd - updateEnd).count();
        timings.rendered = true;
        needsRedraw = false;
    }
    return timings;
}
