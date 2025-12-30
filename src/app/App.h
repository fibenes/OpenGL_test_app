#pragma once
// Rozhraní hlavní aplikační třídy (scéna + kamera + renderer).
#include <memory>

struct GLFWwindow;

#include "Scene.h"
#include "OrbitCamera.h"
#include "TrackballController.h"
#include "../render/IRenderer.h"

// Režim zátěže pro benchmark/animaci.
enum class WorkloadMode {
    Static,
    Dynamic
};

// Konfigurace pro App (velikost mřížky, seed, režimy).
struct AppConfig {
    int cubeSideLength = 3;
    unsigned int seed = 123;
    WorkloadMode mode = WorkloadMode::Dynamic;
    bool interactive = true;
    bool autoRotateCamera = false;
    bool wireCubeOnly = false;
};

// Časování jedné aktualizace/renderu.
struct FrameTimings {
    double updateMs = 0.0;
    double renderBuildMs = 0.0;
    bool updated = false;
    bool rendered = false;
};

// App drží vše potřebné pro update/render cyklus.
class App {
public:
    App(std::unique_ptr<IRenderer> renderer, const AppConfig& config);

    void onScroll(double yoffset);
    void requestRedraw();
    FrameTimings updateAndRender(GLFWwindow* window);
    void configure(const AppConfig& config);

private:
    double lastTime = 0.0;
    bool needsRedraw = true;
    AppConfig config;
    
    std::unique_ptr<IRenderer> renderer;

    Scene scene;
    OrbitCamera camera;
    TrackballController trackball;

    void initScene();
};
