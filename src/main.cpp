// Hlavní vstup aplikace: parsování argumentů, volba rendereru a spuštění okna.
#define GL_SILENCE_DEPRECATION

#include <GLFW/glfw3.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <cerrno>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <thread>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#else
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/resource.h>
#include <sys/utsname.h>
#endif

#include "app/App.h"

#include "render/RendererCPU.h"
#include "render/RendererGL2Immediate.h"
#include "render/RendererGLShader.h"

#define PREFIX "3D rubik cubes – "

namespace {
// Konstanty a pomocné struktury pro běh aplikace/benchmarku.
constexpr const char* kRendererCpu = "cpu";
constexpr const char* kRendererLegacy = "gl_legacy";
constexpr const char* kRendererShader = "gl_adv";

constexpr double kDefaultWarmupSeconds = 2.0;
constexpr double kDefaultDurationSeconds = 10.0;

// Konfigurace spuštění (CLI argumenty + přepínače pro benchmark).
struct RunConfig {
    std::string renderer = kRendererShader;
    bool benchmark = false;
    int width = 900;
    int height = 700;
    bool vsync = true;
    bool vsyncSet = false;
    int cubeSideLength = 3;
    unsigned int seed = 123;
    WorkloadMode mode = WorkloadMode::Dynamic;
    double warmupSeconds = kDefaultWarmupSeconds;
    double durationSeconds = kDefaultDurationSeconds;
    bool gpuTiming = true;
    std::vector<int> cubeSideLengthList;
    std::string outputDir = ".";
    bool wireCubeOnly = false;
    bool noBenchmark = false;
};

// Základní statistiky z naměřených časů.
struct SampleStats {
    double median = 0.0;
    double p95 = 0.0;
    double p99 = 0.0;
    double min = 0.0;
    double max = 0.0;
};

// Převod do milisekund kvůli přehlednému výpisu.
double toMilliseconds(std::chrono::steady_clock::duration duration)
{
    return std::chrono::duration<double, std::milli>(duration).count();
}

std::string joinPath(const std::string& base, const std::string& leaf)
{
    if (base.empty()) {
        return leaf;
    }
#ifdef _WIN32
    const char separator = '\\';
#else
    const char separator = '/';
#endif
    const char lastChar = base.back();
    if (lastChar == '/' || lastChar == '\\') {
        return base + leaf;
    }
    return base + separator + leaf;
}

bool createDirectories(const std::string& path)
{
    if (path.empty() || path == ".") {
        return true;
    }

    std::string current;
    current.reserve(path.size());
    for (size_t i = 0; i < path.size(); ++i) {
        char c = path[i];
#ifdef _WIN32
        if (c == '/') {
            c = '\\';
        }
#else
        if (c == '\\') {
            c = '/';
        }
#endif
        current.push_back(c);
        if (c == '/' || c == '\\') {
            if (current.size() == 1) {
                continue;
            }
#ifdef _WIN32
            if (current.size() == 3 && current[1] == ':' && current[2] == '\\') {
                continue;
            }
            if (_mkdir(current.c_str()) != 0 && errno != EEXIST) {
                return false;
            }
#else
            if (mkdir(current.c_str(), 0755) != 0 && errno != EEXIST) {
                return false;
            }
#endif
        }
    }

#ifdef _WIN32
    if (_mkdir(current.c_str()) != 0 && errno != EEXIST) {
        return false;
    }
#else
    if (mkdir(current.c_str(), 0755) != 0 && errno != EEXIST) {
        return false;
    }
#endif
    return true;
}

// CPU čas procesu (dle platformy, win32 netestován)
double getProcessCpuTimeSeconds()
{
#ifdef _WIN32
    FILETIME creation{}, exit{}, kernel{}, user{};
    if (!GetProcessTimes(GetCurrentProcess(), &creation, &exit, &kernel, &user)) {
        return 0.0;
    }
    ULARGE_INTEGER kernelTime{};
    kernelTime.LowPart = kernel.dwLowDateTime;
    kernelTime.HighPart = kernel.dwHighDateTime;
    ULARGE_INTEGER userTime{};
    userTime.LowPart = user.dwLowDateTime;
    userTime.HighPart = user.dwHighDateTime;
    constexpr double kTicksPerSecond = 10000000.0;
    return (static_cast<double>(kernelTime.QuadPart) + static_cast<double>(userTime.QuadPart)) / kTicksPerSecond;
#else
    rusage usage{};
    if (getrusage(RUSAGE_SELF, &usage) != 0) {
        return 0.0;
    }
    const double userSeconds = static_cast<double>(usage.ru_utime.tv_sec)
                             + static_cast<double>(usage.ru_utime.tv_usec) / 1'000'000.0;
    const double sysSeconds = static_cast<double>(usage.ru_stime.tv_sec)
                            + static_cast<double>(usage.ru_stime.tv_usec) / 1'000'000.0;
    return userSeconds + sysSeconds;
#endif
}

// Verze OS do reportu.
std::string getOsVersion()
{
#ifdef _WIN32
    OSVERSIONINFOEX info{};
    info.dwOSVersionInfoSize = sizeof(info);
    if (GetVersionEx(reinterpret_cast<OSVERSIONINFO*>(&info)) != 0) {
        return std::to_string(info.dwMajorVersion) + "." + std::to_string(info.dwMinorVersion) +
               " (build " + std::to_string(info.dwBuildNumber) + ")";
    }
    return "unknown";
#else
    utsname info{};
    if (uname(&info) == 0) {
        return std::string(info.sysname) + " " + info.release;
    }
    return "unknown";
#endif
}

// Architektura CPU do reportu.
std::string getCpuArch()
{
#if defined(__aarch64__) || defined(_M_ARM64)
    return "arm64";
#elif defined(__x86_64__) || defined(_M_X64)
    return "x64";
#elif defined(__i386__) || defined(_M_IX86)
    return "x86";
#else
    return "unknown";
#endif
}

// Název OS do reportu.
std::string getOsName()
{
#if defined(_WIN32)
    return "Windows";
#elif defined(__APPLE__)
    return "macOS";
#elif defined(__linux__)
    return "Linux";
#else
    return "Unknown";
#endif
}

// Výpočet min/median/p95/p99 z naměřených hodnot.
SampleStats computeStats(const std::vector<double>& values)
{
    SampleStats stats{};
    if (values.empty()) {
        return stats;
    }
    std::vector<double> sorted = values;
    std::sort(sorted.begin(), sorted.end());

    auto percentile = [&](double p) -> double {
        if (sorted.empty()) {
            return 0.0;
        }
        double index = p * static_cast<double>(sorted.size() - 1);
        size_t lower = static_cast<size_t>(std::floor(index));
        size_t upper = static_cast<size_t>(std::ceil(index));
        double weight = index - static_cast<double>(lower);
        if (upper >= sorted.size()) {
            upper = sorted.size() - 1;
        }
        return sorted[lower] * (1.0 - weight) + sorted[upper] * weight;
    };

    stats.min = sorted.front();
    stats.max = sorted.back();
    stats.median = percentile(0.50);
    stats.p95 = percentile(0.95);
    stats.p99 = percentile(0.99);
    return stats;
}

// Převod enumu do textu.
std::string workModeToString(WorkloadMode mode)
{
    switch (mode) {
        case WorkloadMode::Static:
            return "static";
        case WorkloadMode::Dynamic:
            return "dynamic";
    }
    return "unknown";
}

// Bezpečný parser boolean hodnot z CLI.
bool parseBool(const std::string& value, bool defaultValue)
{
    if (value == "1" || value == "true" || value == "on") {
        return true;
    }
    if (value == "0" || value == "false" || value == "off") {
        return false;
    }
    return defaultValue;
}

// Parsování rozlišení ve tvaru WIDTHxHEIGHT.
bool parseResolution(const std::string& value, int& outW, int& outH)
{
    auto pos = value.find('x');
    if (pos == std::string::npos) {
        return false;
    }
    outW = std::atoi(value.substr(0, pos).c_str());
    outH = std::atoi(value.substr(pos + 1).c_str());
    return outW > 0 && outH > 0;
}

// Parsování seznamu čísel (např. 3,5,7).
std::vector<int> parseList(const std::string& value)
{
    std::vector<int> result;
    size_t start = 0;
    while (start < value.size()) {
        size_t comma = value.find(',', start);
        if (comma == std::string::npos) {
            comma = value.size();
        }
        int parsed = std::atoi(value.substr(start, comma - start).c_str());
        if (parsed > 0) {
            result.push_back(parsed);
        }
        start = comma + 1;
    }
    return result;
}

// Zpracování CLI argumentů do RunConfig.
bool parseArgs(int argc, char** argv, RunConfig& config)
{
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        auto valueOf = [&](const std::string& prefix) -> std::string {
            if (arg.rfind(prefix, 0) == 0) {
                return arg.substr(prefix.size());
            }
            return {};
        };

        if (arg == "--help" || arg == "-h") {
            return false;
        }

        if (auto value = valueOf("--renderer="); !value.empty()) {
            config.renderer = value;
            continue;
        }
        if (arg == "--renderer" && i + 1 < argc) {
            config.renderer = argv[++i];
            continue;
        }
        if (auto value = valueOf("--res="); !value.empty()) {
            parseResolution(value, config.width, config.height);
            continue;
        }
        if (auto value = valueOf("--n="); !value.empty()) {
            config.cubeSideLength = std::atoi(value.c_str());
            continue;
        }
        if (auto value = valueOf("-n="); !value.empty()) {
            config.cubeSideLength = std::atoi(value.c_str());
            continue;
        }
        if (arg == "--n" && i + 1 < argc) {
            config.cubeSideLength = std::atoi(argv[++i]);
            continue;
        }
        if (arg == "-n" && i + 1 < argc) {
            config.cubeSideLength = std::atoi(argv[++i]);
            continue;
        }
        if (auto value = valueOf("--n-list="); !value.empty()) {
            config.cubeSideLengthList = parseList(value);
            config.benchmark = true;
            continue;
        }
        if (auto value = valueOf("--duration="); !value.empty()) {
            config.durationSeconds = std::atof(value.c_str());
            config.benchmark = true;
            continue;
        }
        if (auto value = valueOf("--warmup="); !value.empty()) {
            config.warmupSeconds = std::atof(value.c_str());
            config.benchmark = true;
            continue;
        }
        if (auto value = valueOf("--seed="); !value.empty()) {
            config.seed = static_cast<unsigned int>(std::strtoul(value.c_str(), nullptr, 10));
            continue;
        }
        if (auto value = valueOf("--vsync="); !value.empty()) {
            config.vsync = parseBool(value, config.vsync);
            config.vsyncSet = true;
            continue;
        }
        if (auto value = valueOf("--mode="); !value.empty()) {
            if (value == "static") {
                config.mode = WorkloadMode::Static;
                config.benchmark = true;
            } else if (value == "dynamic") {
                config.mode = WorkloadMode::Dynamic;
                config.benchmark = true;
            }
            continue;
        }
        if (auto value = valueOf("--wire-cube="); !value.empty()) {
            config.wireCubeOnly = parseBool(value, config.wireCubeOnly);
            continue;
        }
        if (arg == "--wire-cube") {
            config.wireCubeOnly = true;
            continue;
        }
        if (auto value = valueOf("--output-dir="); !value.empty()) {
            config.outputDir = value;
            config.benchmark = true;
            continue;
        }
        if (auto value = valueOf("--gpu-timing="); !value.empty()) {
            config.gpuTiming = parseBool(value, config.gpuTiming);
            continue;
        }
        if (arg == "--benchmark") {
            config.benchmark = true;
            continue;
        }
        if (arg == "--no-benchmark") {
            config.noBenchmark = true;
            continue;
        }
    }
    if (config.noBenchmark) {
        config.benchmark = false;
    }
    return true;
}

// Nápověda
void printUsage()
{
    std::cout
        << "Usage: OpenGL_test [options]\n"
        << "  --renderer=cpu|gl_legacy|gl_adv\n"
        << "  --benchmark (run benchmark mode)\n"
        << "  --no-benchmark (run interactive loop, no metrics)\n"
        << "  --mode=static|dynamic\n"
        << "  --n=SIDE or --n-list=3,5,7 (side length; total cubes = n^3)\n"
        << "  -n SIDE (short form)\n"
        << "  --duration=SECONDS\n"
        << "  --warmup=SECONDS\n"
        << "  --seed=INT\n"
        << "  --vsync=0|1\n"
        << "  --res=WIDTHxHEIGHT\n"
        << "  --wire-cube=0|1 (render single wireframe cube)\n"
        << "  --gpu-timing=0|1 (glFinish-based estimate)\n"
        << "  --output-dir=PATH\n";
}

// Volba rendereru podle argumentu (CPU / legacy OpenGL / shader).
std::unique_ptr<IRenderer> makeRenderer(const std::string& rendererType, GLFWwindow* window)
{
    if (rendererType == kRendererCpu) {
        return std::make_unique<RendererCPU>();
    }
    if (rendererType == kRendererLegacy) {
        return std::make_unique<RendererGL2Immediate>();
    }
    return std::make_unique<RendererGLShader>();
}

// Textový popis rendereru pro title okna/benchmark.
std::string rendererDescription(const std::string& rendererType)
{
    if (rendererType == kRendererCpu) {
        return "rendered by CPU";
    }
    if (rendererType == kRendererLegacy) {
        return "rendered by GPU via OpenGL2 (legacy)";
    }
    return "rendered by GPU via OpenGL (shaders)";
}

// Timestamp pro pojmenování výstupů benchmarku.
std::string currentTimestamp()
{
    auto now = std::chrono::system_clock::now();
    std::time_t time = std::chrono::system_clock::to_time_t(now);
    std::tm localTime{};
#ifdef _WIN32
    localtime_s(&localTime, &time);
#else
    localtime_r(&time, &localTime);
#endif
    std::ostringstream oss;
    oss << std::put_time(&localTime, "%Y%m%d_%H%M%S");
    return oss.str();
}
}

// Callback kolečka myši -> zoom kamery.
static void scrollCallback(GLFWwindow* window, double /*xoffset*/, double yoffset)
{
    // App pointer uložený ve window user pointer
    if (auto* app = static_cast<App*>(glfwGetWindowUserPointer(window))) {
        app->onScroll(yoffset);
    }
}

// Callback změny velikosti okna -> vyžádání překreslení.
static void framebufferSizeCallback(GLFWwindow* window, int /*width*/, int /*height*/)
{
    if (auto* app = static_cast<App*>(glfwGetWindowUserPointer(window))) {
        app->requestRedraw();
    }
}

// Callback pro refresh okna -> vyžádání překreslení.
static void windowRefreshCallback(GLFWwindow* window)
{
    if (auto* app = static_cast<App*>(glfwGetWindowUserPointer(window))) {
        app->requestRedraw();
    }
}

// Vstupní bod: inicializace GLFW, volba rendereru, spuštění App.
int main(int argc, char** argv)
{
    RunConfig config{};
    if (!parseArgs(argc, argv, config)) {
        printUsage();
        return 0;
    }
    if (config.benchmark && !config.vsyncSet) {
        config.vsync = false;
    }

    if (!glfwInit()) {
        std::cerr << "GLFW init failed\n";
        return 1;
    }

    // OpenGL 2.1 kvůli GLSL 1.20 shaderům a kompatibilitě
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 2);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);

    const char* title = PREFIX;
    std::string windowTitle = std::string(title) + rendererDescription(config.renderer);

    GLFWwindow* window = glfwCreateWindow(config.width, config.height, windowTitle.c_str(), nullptr, nullptr);
    if (!window) {
        std::cerr << "glfwCreateWindow failed\n";
        glfwTerminate();
        return 1;
    }

    glfwMakeContextCurrent(window);
    if (config.benchmark && !config.vsync) {
        glfwSwapInterval(0);
    } else {
        glfwSwapInterval(config.vsync ? 1 : 0);
    }

    glEnable(GL_DEPTH_TEST);

    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);

    // volba rendereru
    std::unique_ptr<IRenderer> renderer = makeRenderer(config.renderer, window);
    if (!renderer) {
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }

    AppConfig appConfig{};
    appConfig.cubeSideLength = config.cubeSideLength;
    appConfig.seed = config.seed;
    appConfig.mode = config.mode;
    appConfig.interactive = !config.benchmark;
    appConfig.autoRotateCamera = config.noBenchmark;
    appConfig.wireCubeOnly = config.wireCubeOnly;
    // volání app třídy (správa scény + render cyklus)
    App app(std::move(renderer), appConfig);

    glfwSetWindowUserPointer(window, &app);
    glfwSetScrollCallback(window, scrollCallback);
    glfwSetFramebufferSizeCallback(window, framebufferSizeCallback);
    glfwSetWindowRefreshCallback(window, windowRefreshCallback);

    // Interaktivní smyčka (bez benchmarku).
    if (!config.benchmark) {
        while (!glfwWindowShouldClose(window)) {
            FrameTimings timings = app.updateAndRender(window);

            if (timings.rendered) {
                glfwSwapBuffers(window);
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
            glfwPollEvents();
        }
        glfwDestroyWindow(window);
        glfwTerminate();
        return 0;
    }

    // Příprava benchmarku (seznam velikostí).
    if (config.cubeSideLengthList.empty()) {
        config.cubeSideLengthList.push_back(config.cubeSideLength);
    }

    std::string gpuName = "unknown";
    std::string glVersion = "unknown";
    const auto deviceGpu = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    const auto deviceGl = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    gpuName = deviceGpu ? deviceGpu : "unknown";
    glVersion = deviceGl ? deviceGl : "unknown";

    const std::string outputDir = config.outputDir;
    if (!createDirectories(outputDir)) {
        std::cerr << "Failed to create output directory: " << outputDir << "\n";
        return 1;
    }

    const std::string timestamp = currentTimestamp();
    const std::string buildLabel =
#ifdef NDEBUG
        "Release"
#else
        "Debug"
#endif
        ;

    // Spuštění jedné benchmark iterace.
    auto runBenchmark = [&](int cubeSideLength, const std::string& timingPass, bool enableGpuTiming) {
        AppConfig runConfig = appConfig;
        runConfig.cubeSideLength = cubeSideLength;
        app.configure(runConfig);

        const bool gpuTimingEnabled = enableGpuTiming && config.gpuTiming;

        auto warmupStart = std::chrono::steady_clock::now();
        // Zahřívací fáze.
        while (!glfwWindowShouldClose(window)) {
            auto warmupElapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - warmupStart).count();
            if (warmupElapsed >= config.warmupSeconds) {
                break;
            }
            app.updateAndRender(window);
            glfwSwapBuffers(window);
            glfwPollEvents();
        }

        std::vector<double> frameMs;
        std::vector<double> updateMs;
        std::vector<double> renderBuildMs;
        std::vector<double> presentMs;
        std::vector<double> gpuMs;
        std::vector<int> renderedFlags;
        frameMs.reserve(1024);

        const auto cpuStart = getProcessCpuTimeSeconds();
        auto start = std::chrono::steady_clock::now();

        // Měřicí fáze.
        while (!glfwWindowShouldClose(window)) {
            auto frameStart = std::chrono::steady_clock::now();
            FrameTimings timings = app.updateAndRender(window);

            double gpuTimeMs = -1.0;
            if (gpuTimingEnabled && timings.rendered) {
                auto gpuStart = std::chrono::steady_clock::now();
                glFinish();
                auto gpuEnd = std::chrono::steady_clock::now();
                gpuTimeMs = toMilliseconds(gpuEnd - gpuStart);
            }

            double presentMsValue = 0.0;
            if (timings.rendered) {
                auto presentStart = std::chrono::steady_clock::now();
                glfwSwapBuffers(window);
                auto presentEnd = std::chrono::steady_clock::now();
                presentMsValue = toMilliseconds(presentEnd - presentStart);
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
            glfwPollEvents();
            auto frameEnd = std::chrono::steady_clock::now();

            frameMs.push_back(toMilliseconds(frameEnd - frameStart));
            updateMs.push_back(timings.updateMs);
            renderBuildMs.push_back(timings.renderBuildMs);
            presentMs.push_back(presentMsValue);
            renderedFlags.push_back(timings.rendered ? 1 : 0);
            if (gpuTimingEnabled) {
                gpuMs.push_back(timings.rendered ? gpuTimeMs : -1.0);
            }

            auto elapsed = std::chrono::duration<double>(frameEnd - start).count();
            if (elapsed >= config.durationSeconds) {
                break;
            }
        }

        const auto cpuEnd = getProcessCpuTimeSeconds();
        const auto wallEnd = std::chrono::steady_clock::now();
        const auto wallSeconds = std::chrono::duration<double>(wallEnd - start).count();
        const double cpuCoresUsed = wallSeconds > 0.0 ? (cpuEnd - cpuStart) / wallSeconds : 0.0;

        SampleStats frameStats = computeStats(frameMs);
        SampleStats updateStats = computeStats(updateMs);
        SampleStats renderStats = computeStats(renderBuildMs);
        SampleStats presentStats = computeStats(presentMs);
        SampleStats gpuStats = computeStats(gpuMs);

        const std::string modeLabel = workModeToString(config.mode);
        std::ostringstream baseName;
        baseName << config.renderer << "_" << modeLabel << "_n" << cubeSideLength << "_" << timingPass << "_" << timestamp;
        const std::string jsonPath = joinPath(outputDir, baseName.str() + ".json");
        const std::string csvPath = joinPath(outputDir, baseName.str() + "_frames.csv");

        std::ofstream jsonOut(jsonPath);
        if (!jsonOut.is_open()) {
            std::cerr << "Failed to open JSON output: " << jsonPath << "\n";
        }
        std::ofstream csvOut(csvPath);
        if (!csvOut.is_open()) {
            std::cerr << "Failed to open CSV output: " << csvPath << "\n";
        }

        std::ostream& jsonStream = jsonOut.is_open() ? jsonOut : std::cout;
        jsonStream << "{";
        jsonStream << "\"timestamp\":\"" << timestamp << "\",";
        jsonStream << "\"renderer\":\"" << config.renderer << "\",";
        jsonStream << "\"renderer_label\":\"" << rendererDescription(config.renderer) << "\",";
        jsonStream << "\"mode\":\"" << modeLabel << "\",";
        jsonStream << "\"wire_cube\":" << (config.wireCubeOnly ? "true" : "false") << ",";
        jsonStream << "\"vsync\":" << (config.vsync ? "true" : "false") << ",";
        jsonStream << "\"resolution\":[" << config.width << "," << config.height << "],";
        jsonStream << "\"duration_s\":" << config.durationSeconds << ",";
        jsonStream << "\"warmup_s\":" << config.warmupSeconds << ",";
        jsonStream << "\"seed\":" << config.seed << ",";
        jsonStream << "\"gpu_timing\":" << (gpuTimingEnabled ? "true" : "false") << ",";
        jsonStream << "\"timing_pass\":\"" << timingPass << "\",";
        jsonStream << "\"build\":\"" << buildLabel << "\",";
        jsonStream << "\"platform\":{";
        jsonStream << "\"os_name\":\"" << getOsName() << "\",";
        jsonStream << "\"os_version\":\"" << getOsVersion() << "\",";
        jsonStream << "\"cpu_arch\":\"" << getCpuArch() << "\",";
        jsonStream << "\"gpu_name\":\"" << gpuName << "\",";
        jsonStream << "\"gl_version\":\"" << glVersion << "\"";
        jsonStream << "},";
        jsonStream << "\"n\":" << cubeSideLength << ",";
        jsonStream << "\"cube_count\":" << (cubeSideLength * cubeSideLength * cubeSideLength) << ",";
        jsonStream << "\"cpu_cores_used\":" << cpuCoresUsed << ",";
        jsonStream << "\"summary\":{";
        jsonStream << "\"frame_ms\":{\"median\":" << frameStats.median << ",\"p95\":" << frameStats.p95
                   << ",\"p99\":" << frameStats.p99 << ",\"min\":" << frameStats.min
                   << ",\"max\":" << frameStats.max << "},";
        jsonStream << "\"update_ms\":{\"median\":" << updateStats.median << ",\"p95\":" << updateStats.p95
                   << ",\"p99\":" << updateStats.p99 << ",\"min\":" << updateStats.min
                   << ",\"max\":" << updateStats.max << "},";
        jsonStream << "\"render_build_ms\":{\"median\":" << renderStats.median << ",\"p95\":" << renderStats.p95
                   << ",\"p99\":" << renderStats.p99 << ",\"min\":" << renderStats.min
                   << ",\"max\":" << renderStats.max << "},";
        jsonStream << "\"present_ms\":{\"median\":" << presentStats.median << ",\"p95\":" << presentStats.p95
                   << ",\"p99\":" << presentStats.p99 << ",\"min\":" << presentStats.min
                   << ",\"max\":" << presentStats.max << "}";
        if (gpuTimingEnabled) {
            jsonStream << ",\"gpu_ms\":{\"median\":" << gpuStats.median << ",\"p95\":" << gpuStats.p95
                       << ",\"p99\":" << gpuStats.p99 << ",\"min\":" << gpuStats.min
                       << ",\"max\":" << gpuStats.max << "}";
        }
        jsonStream << "}";
        jsonStream << "}";
        if (jsonOut.is_open()) {
            jsonOut.close();
        }

        std::ostream& csvStream = csvOut.is_open() ? csvOut : std::cout;
        csvStream << "frame,dt_ms,update_ms,render_ms,present_ms,rendered";
        if (gpuTimingEnabled) {
            csvStream << ",gpu_ms";
        }
        csvStream << "\n";
        for (size_t i = 0; i < frameMs.size(); ++i) {
            csvStream << (i + 1) << "," << frameMs[i] << "," << updateMs[i] << ","
                      << renderBuildMs[i] << "," << presentMs[i] << ","
                      << renderedFlags[i];
            if (gpuTimingEnabled) {
                csvStream << "," << gpuMs[i];
            }
            csvStream << "\n";
        }
        if (csvOut.is_open()) {
            csvOut.close();
        }
    };

    for (size_t i = 0; i < config.cubeSideLengthList.size(); ++i) {
        runBenchmark(config.cubeSideLengthList[i], "cpu", false);
        if (config.gpuTiming) {
            runBenchmark(config.cubeSideLengthList[i], "gpu", true);
        }
    }

    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
