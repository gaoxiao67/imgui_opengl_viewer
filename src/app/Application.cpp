#include "Application.h"

#include "viewer/core/PathText.h"
#include "viewer/platform/ArkeIntegration.h"
#include "viewer/platform/FileDialog.h"

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <GL/glew.h>
#include <GLFW/glfw3.h>
#if defined(_WIN32)
#define GLFW_EXPOSE_NATIVE_WIN32
#endif
#include <GLFW/glfw3native.h>

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <limits>
#include <map>
#include <numeric>
#include <random>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace viewer::app {
namespace {

void glfwErrorCallback(int code, const char* description) {
    std::fprintf(stderr, "GLFW error %d: %s\n", code, description);
}

[[nodiscard]] double elapsedMilliseconds(std::chrono::steady_clock::time_point start) {
    const auto elapsed = std::chrono::steady_clock::now() - start;
    return std::chrono::duration<double, std::milli>(elapsed).count();
}

[[nodiscard]] core::Color randomLayerColor() {
    static std::mt19937 generator(std::random_device{}());
    std::uniform_real_distribution<float> hueDistribution(0.0F, 1.0F);
    std::uniform_real_distribution<float> saturationDistribution(0.55F, 0.9F);
    std::uniform_real_distribution<float> valueDistribution(0.68F, 1.0F);

    const float h = hueDistribution(generator) * 6.0F;
    const float s = saturationDistribution(generator);
    const float v = valueDistribution(generator);
    const int sector = static_cast<int>(h) % 6;
    const float fraction = h - std::floor(h);
    const float p = v * (1.0F - s);
    const float q = v * (1.0F - s * fraction);
    const float t = v * (1.0F - s * (1.0F - fraction));

    float r = 0.0F;
    float g = 0.0F;
    float b = 0.0F;
    switch (sector) {
        case 0:
            r = v;
            g = t;
            b = p;
            break;
        case 1:
            r = q;
            g = v;
            b = p;
            break;
        case 2:
            r = p;
            g = v;
            b = t;
            break;
        case 3:
            r = p;
            g = q;
            b = v;
            break;
        case 4:
            r = t;
            g = p;
            b = v;
            break;
        default:
            r = v;
            g = p;
            b = q;
            break;
    }
    const auto channel = [](float value) {
        return static_cast<std::uint8_t>(std::clamp(value, 0.0F, 1.0F) * 255.0F);
    };
    return core::Color::rgba(channel(r), channel(g), channel(b));
}

}  // namespace

Application::~Application() {
    shutdown();
}

int Application::run(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        pendingInitialPaths_.emplace_back(argv[i]);
    }
    initialize();
    mainLoop();
    shutdown();
    return 0;
}

void Application::initialize() {
    glfwSetErrorCallback(glfwErrorCallback);
    if (glfwInit() != GLFW_TRUE) {
        throw std::runtime_error("GLFW initialization failed.");
    }

    createWindow();
    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK) {
        throw std::runtime_error("Failed to load OpenGL 3.3 functions.");
    }
    glGetError();  // GLEW may leave GL_INVALID_ENUM on core profiles.
    glEnable(GL_MULTISAMPLE);
    glGetIntegerv(GL_SAMPLES, &msaaSamples_);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    ImGui::StyleColorsLight();
    ImGui::GetStyle().WindowRounding = 0.0F;
    ImGui::GetStyle().FrameRounding = 4.0F;
    ImGui::GetStyle().WindowPadding = ImVec2(12.0F, 10.0F);

    if (!ImGui_ImplGlfw_InitForOpenGL(window_, true)) {
        throw std::runtime_error("ImGui GLFW backend initialization failed.");
    }
    if (!ImGui_ImplOpenGL3_Init("#version 330 core")) {
        throw std::runtime_error("ImGui OpenGL backend initialization failed.");
    }
    imguiInitialized_ = true;

    renderer_.initialize(assetPath("shaders"));

    lastSvgDirectory_ = settingsStore_.load().lastSvgDirectory;
    if (lastSvgDirectory_.empty() ||
        !std::filesystem::is_directory(lastSvgDirectory_)) {
        const char* userProfile = std::getenv("USERPROFILE");
        const std::filesystem::path documents =
            userProfile != nullptr ? std::filesystem::path(userProfile) / "Documents"
                                   : std::filesystem::path{};
        lastSvgDirectory_ = std::filesystem::is_directory(documents)
                                ? documents
                                : std::filesystem::current_path();
    }

    if (!pendingInitialPaths_.empty()) {
        loadFiles(pendingInitialPaths_, false);
        pendingInitialPaths_.clear();
    }
}

void Application::createWindow() {
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_DEPTH_BITS, 24);
#if defined(__APPLE__)
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
#endif
    glfwWindowHint(GLFW_SAMPLES, 8);

    window_ = glfwCreateWindow(1440, 900, "SVG Viewer - ImGui + OpenGL", nullptr, nullptr);
    if (window_ == nullptr) {
        throw std::runtime_error("Unable to create the OpenGL window.");
    }
    glfwMakeContextCurrent(window_);
    glfwSwapInterval(1);
    glfwSetWindowUserPointer(window_, this);
    glfwSetDropCallback(window_, &Application::onFileDrop);
}

void Application::mainLoop() {
    auto previousFrame = std::chrono::steady_clock::now();
    while (glfwWindowShouldClose(window_) == 0) {
        glfwPollEvents();
        if (glfwGetWindowAttrib(window_, GLFW_ICONIFIED) != 0) {
            glfwWaitEventsTimeout(0.1);
            continue;
        }

        const auto frameStart = std::chrono::steady_clock::now();
        const float deltaSeconds = static_cast<float>(
            std::chrono::duration<double>(frameStart - previousFrame).count());
        previousFrame = frameStart;

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        ui::UiActions actions;
        ui_.draw(makeViewStats(), actions, deltaSeconds);

        if (actions.importRequested) {
            importFiles();
        }
        if (actions.openArkeRequested) {
            openArke();
        }
        if (actions.importArkeSelectionRequested) {
            importArkeSelection();
        }
        if (actions.sampleRequested) {
            loadFiles(sampleAssetPaths(), true);
        }
        if (actions.loadRequested) {
            loadFile(core::pathFromUtf8(actions.path));
        }
        if (actions.reloadRequested && !loadedPaths_.empty()) {
            loadFiles(loadedPaths_, false);
        }
        if (!droppedPaths_.empty()) {
            std::vector<std::filesystem::path> paths = std::move(droppedPaths_);
            droppedPaths_.clear();
            loadFiles(paths, true);
        }
        if (actions.darkTheme != darkTheme_) {
            darkTheme_ = actions.darkTheme;
            viewportDirty_ = true;
        }
        if (actions.toggleViewModeRequested) {
            camera_.toggleMode();
            viewportDirty_ = true;
        }
        if (actions.deleteSelectedFiles) {
            deleteFiles(actions.filesToDelete);
        }
        if (actions.setSelectedFilesVisibility) {
            for (std::size_t i = 0; i < scenes_.size() && i < layerAppearances_.size(); ++i) {
                if (std::find(actions.filesToSetVisibility.begin(),
                              actions.filesToSetVisibility.end(),
                              scenes_[i].source) != actions.filesToSetVisibility.end()) {
                    layerAppearances_[i].visible = actions.selectedFilesVisible;
                }
            }
        }
        bool commitDepthOrder = false;
        for (const ui::LayerControlUpdate& update : actions.layerUpdates) {
            if (update.depthChanged) {
                updateLayerDepth(update.layerIndex, update.depth);
            }
            if (update.layerIndex < layerAppearances_.size()) {
                core::LayerAppearance& appearance = layerAppearances_[update.layerIndex];
                appearance.visible = update.visible;
                appearance.overrideFill = update.overrideFill;
                appearance.overrideStroke = update.overrideStroke;
                appearance.fillColor = update.fillColor;
                appearance.strokeColor = update.strokeColor;
            }
            commitDepthOrder = commitDepthOrder || update.depthCommitted;
        }
        for (const ui::PathVisibilityUpdate& update : actions.pathVisibilityUpdates) {
            if (update.layerIndex >= layerAppearances_.size()) {
                continue;
            }
            std::vector<bool>& visibility =
                layerAppearances_[update.layerIndex].pathVisibility;
            if (update.pathIndex < visibility.size()) {
                visibility[update.pathIndex] = update.visible;
            }
        }
        if (commitDepthOrder) {
            commitLayerDepthOrder();
        }
        if (actions.resetViewRequested) {
            const core::Rect& fitBounds = mesh_.bounds.valid() ? mesh_.bounds : sceneBounds_;
            camera_.fit(fitBounds, minDepth_, maxDepth_);
            viewportDirty_ = true;
        }
        if (actions.orbitPixels.x != 0.0F || actions.orbitPixels.y != 0.0F) {
            camera_.orbitPixels(actions.orbitPixels);
            viewportDirty_ = true;
        }
        if (actions.panPixels.x != 0.0F || actions.panPixels.y != 0.0F) {
            camera_.panPixels(actions.panPixels);
            viewportDirty_ = true;
        }
        if (actions.wheelDelta != 0.0F) {
            camera_.zoomWheel(actions.wheelDelta);
            viewportDirty_ = true;
        }

        const ImGuiIO& io = ImGui::GetIO();
        hasMouseWorldPosition_ = false;
        if (!camera_.is3D() && actions.hasMousePosition) {
            const core::Vec2 mousePixels{
                actions.mouseViewportPosition.x * io.DisplayFramebufferScale.x,
                actions.mouseViewportPosition.y * io.DisplayFramebufferScale.y,
            };
            mouseWorldPosition_ = camera_.screenToWorld2D(mousePixels);
            hasMouseWorldPosition_ = true;
        }
        const int pixelX = std::max(
            0,
            static_cast<int>(actions.viewportPixelPosition.x * io.DisplayFramebufferScale.x));
        const int pixelTop = std::max(
            0,
            static_cast<int>(actions.viewportPixelPosition.y * io.DisplayFramebufferScale.y));
        const int pixelWidth = std::max(
            1,
            static_cast<int>(actions.viewportPixelSize.x * io.DisplayFramebufferScale.x));
        const int pixelHeight = std::max(
            1,
            static_cast<int>(actions.viewportPixelSize.y * io.DisplayFramebufferScale.y));
        camera_.setViewport(static_cast<float>(pixelWidth),
                            static_cast<float>(pixelHeight));

        ImGui::Render();
        int displayWidth = 0;
        int displayHeight = 0;
        glfwGetFramebufferSize(window_, &displayWidth, &displayHeight);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, displayWidth, displayHeight);
        glDisable(GL_SCISSOR_TEST);
        if (darkTheme_) {
            glClearColor(0.055F, 0.065F, 0.08F, 1.0F);
        } else {
            glClearColor(0.91F, 0.93F, 0.95F, 1.0F);
        }
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        const int pixelY = std::max(0, displayHeight - pixelTop - pixelHeight);
        renderScene(pixelX, pixelY, pixelWidth, pixelHeight);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window_);
    }
}

void Application::loadFile(const std::filesystem::path& path) {
    loadFiles({path}, true);
}

void Application::importFiles() {
    void* nativeWindow = nullptr;
#if defined(_WIN32)
    nativeWindow = glfwGetWin32Window(window_);
#endif
    try {
        const std::vector<std::filesystem::path> paths =
            platform::pickSceneFiles(nativeWindow, lastSvgDirectory_);
        if (paths.empty()) {
            status_ = "SVG file selection cancelled.";
            return;
        }
        importSelectedFiles(paths);
    } catch (const std::exception& error) {
        status_ = std::string("Unable to open the SVG file dialog: ") + error.what();
    }
}

void Application::openArke() {
    try {
        std::error_code error;
        const auto directory = std::filesystem::is_directory(lastSvgDirectory_, error)
            ? lastSvgDirectory_
            : std::filesystem::current_path();
        platform::openDirectoryInArke(directory);
        status_ = "Opening in Arke: " + core::pathToUtf8(directory);
    } catch (const std::exception& error) {
        status_ = std::string("Unable to open Arke: ") + error.what();
    }
}

void Application::importArkeSelection() {
    try {
        const auto paths = platform::selectedArkeSceneFiles();
        if (paths.empty()) {
            status_ = "No SVG or TXT files selected in Arke's active pane.";
            return;
        }
        importSelectedFiles(paths);
    } catch (const std::exception& error) {
        status_ = std::string("Unable to import from Arke: ") + error.what();
    }
}

void Application::importSelectedFiles(const std::vector<std::filesystem::path>& paths) {
    lastSvgDirectory_ = paths.front().parent_path();
    settingsStore_.save({lastSvgDirectory_});
    loadFiles(paths, true);
}

void Application::deleteFiles(const std::vector<std::string>& sourcePaths) {
    if (sourcePaths.empty() || scenes_.empty()) {
        return;
    }

    std::vector<core::SceneData> remainingScenes;
    std::vector<std::filesystem::path> remainingPaths;
    std::vector<core::LayerAppearance> remainingAppearances;
    remainingScenes.reserve(scenes_.size());
    remainingPaths.reserve(scenes_.size());
    remainingAppearances.reserve(scenes_.size());
    std::size_t removedCount = 0;
    for (std::size_t i = 0; i < scenes_.size(); ++i) {
        const bool remove =
            std::find(sourcePaths.begin(), sourcePaths.end(), scenes_[i].source) !=
            sourcePaths.end();
        if (remove) {
            ++removedCount;
            continue;
        }
        remainingScenes.push_back(std::move(scenes_[i]));
        remainingPaths.push_back(std::move(loadedPaths_[i]));
        remainingAppearances.push_back(std::move(layerAppearances_[i]));
    }
    if (removedCount == 0) {
        status_ = "No selected files were found.";
        return;
    }

    scenes_ = std::move(remainingScenes);
    loadedPaths_ = std::move(remainingPaths);
    layerAppearances_ = std::move(remainingAppearances);
    if (scenes_.empty()) {
        mesh_ = {};
        meshStats_ = {};
        sceneBounds_ = {};
        minDepth_ = 0.0F;
        maxDepth_ = 0.0F;
        hasDepthMetadata_ = false;
        uploadScene();
        ui_.setSourcePath("");
        status_ = "Removed " + std::to_string(removedCount) + " file(s).";
        glfwSetWindowTitle(window_, "SVG Viewer");
        return;
    }

    sceneBounds_ = {};
    minDepth_ = std::numeric_limits<float>::max();
    maxDepth_ = std::numeric_limits<float>::lowest();
    hasDepthMetadata_ = false;
    for (const core::SceneData& scene : scenes_) {
        sceneBounds_.include(scene.bounds);
        minDepth_ = std::min(minDepth_, scene.minZ);
        maxDepth_ = std::max(maxDepth_, scene.maxZ);
        hasDepthMetadata_ = hasDepthMetadata_ || scene.depthFromFilename ||
                            scene.sourceType == core::SceneSourceType::TriangleText;
    }

    mesh_ = core::MeshBuilder::build(scenes_, &meshStats_);
    uploadScene();
    camera_.fit(sceneBounds_, minDepth_, maxDepth_);
    ui_.setSourcePath(loadedPaths_.size() == 1
                          ? core::pathToUtf8(loadedPaths_.front())
                          : core::pathToUtf8(loadedPaths_.front().parent_path()));
    const std::string title =
        scenes_.size() == 1 ? core::pathToUtf8(loadedPaths_.front().filename())
                            : std::to_string(scenes_.size()) + " scene files";
    glfwSetWindowTitle(window_, ("SVG Viewer - " + title).c_str());
    status_ = "Removed " + std::to_string(removedCount) + " file(s).";
}

void Application::updateLayerDepth(std::size_t layerIndex, float depth) {
    if (layerIndex >= scenes_.size()) {
        return;
    }
    if (scenes_[layerIndex].sourceType != core::SceneSourceType::Svg) {
        return;
    }

    scenes_[layerIndex].depth = depth;
    scenes_[layerIndex].depthFromFilename = true;
    scenes_[layerIndex].minZ = depth;
    scenes_[layerIndex].maxZ = depth;
    hasDepthMetadata_ = true;

    for (const core::DrawBatch& batch : mesh_.batches) {
        if (batch.layerIndex != static_cast<int>(layerIndex)) {
            continue;
        }
        const std::size_t endIndex = batch.firstIndex + batch.indexCount;
        for (std::size_t i = batch.firstIndex; i < endIndex; ++i) {
            const std::uint32_t vertexIndex = mesh_.indices[i];
            mesh_.vertices[vertexIndex].position.z = depth;
        }
    }

    minDepth_ = std::numeric_limits<float>::max();
    maxDepth_ = std::numeric_limits<float>::lowest();
    for (const core::SceneData& scene : scenes_) {
        minDepth_ = std::min(minDepth_, scene.minZ);
        maxDepth_ = std::max(maxDepth_, scene.maxZ);
    }
    mesh_.minDepth = minDepth_;
    mesh_.maxDepth = maxDepth_;
    renderer_.upload(mesh_);
    renderStats_ = {};
    viewportDirty_ = true;
}

void Application::commitLayerDepthOrder() {
    if (scenes_.size() < 2) {
        mesh_.minDepth = minDepth_;
        mesh_.maxDepth = maxDepth_;
        return;
    }

    std::vector<std::size_t> order(scenes_.size());
    std::iota(order.begin(), order.end(), 0U);
    std::sort(order.begin(), order.end(), [this](std::size_t left, std::size_t right) {
        if (scenes_[left].depth != scenes_[right].depth) {
            return scenes_[left].depth < scenes_[right].depth;
        }
        return loadedPaths_[left].filename() < loadedPaths_[right].filename();
    });

    std::vector<core::SceneData> orderedScenes;
    std::vector<std::filesystem::path> orderedPaths;
    std::vector<core::LayerAppearance> orderedAppearances;
    orderedScenes.reserve(order.size());
    orderedPaths.reserve(order.size());
    orderedAppearances.reserve(order.size());
    for (std::size_t index : order) {
        orderedScenes.push_back(std::move(scenes_[index]));
        orderedPaths.push_back(std::move(loadedPaths_[index]));
        orderedAppearances.push_back(std::move(layerAppearances_[index]));
    }

    scenes_ = std::move(orderedScenes);
    loadedPaths_ = std::move(orderedPaths);
    layerAppearances_ = std::move(orderedAppearances);
    sceneBounds_ = {};
    minDepth_ = std::numeric_limits<float>::max();
    maxDepth_ = std::numeric_limits<float>::lowest();
    hasDepthMetadata_ = false;
    for (const core::SceneData& scene : scenes_) {
        sceneBounds_.include(scene.bounds);
        minDepth_ = std::min(minDepth_, scene.minZ);
        maxDepth_ = std::max(maxDepth_, scene.maxZ);
        hasDepthMetadata_ = hasDepthMetadata_ || scene.depthFromFilename ||
                            scene.sourceType == core::SceneSourceType::TriangleText;
    }

    mesh_ = core::MeshBuilder::build(scenes_, &meshStats_);
    uploadScene();
    camera_.fit(sceneBounds_, minDepth_, maxDepth_);
    status_ = "Layer Z values updated.";
}

core::SceneData Application::parseSceneFile(const std::filesystem::path& path) {
    std::string extension = core::pathToUtf8(path.extension());
    std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    if (extension == ".svg") {
        return parser_.parseFile(path);
    }
    if (extension == ".txt") {
        return triangleParser_.parseFile(path);
    }
    throw std::runtime_error("Unsupported scene file type: " + core::pathToUtf8(path));
}

void Application::loadFiles(const std::vector<std::filesystem::path>& paths, bool append) {
    if (paths.empty()) {
        return;
    }

    struct ParsedLayer {
        core::SceneData scene;
        std::filesystem::path path;
    };
    struct WorkingLayer {
        core::SceneData scene;
        std::filesystem::path path;
        core::LayerAppearance appearance;
    };

    const auto makeAppearance = [](std::size_t shapeCount) {
        core::LayerAppearance appearance;
        appearance.overrideFill = true;
        appearance.overrideStroke = true;
        const core::Color randomColor = randomLayerColor();
        appearance.fillColor =
            core::Color::rgba(randomColor.r, randomColor.g, randomColor.b, 128);
        appearance.strokeColor =
            core::Color::rgba(randomColor.r, randomColor.g, randomColor.b, 255);
        appearance.pathVisibility.assign(shapeCount, true);
        return appearance;
    };

    const auto parseStart = std::chrono::steady_clock::now();
    std::vector<ParsedLayer> parsedLayers;
    std::vector<std::filesystem::path> normalizedPaths =
        append ? loadedPaths_ : std::vector<std::filesystem::path>{};
    std::vector<std::string> errors;
    for (const std::filesystem::path& requestedPath : paths) {
        try {
            const std::filesystem::path normalized =
                std::filesystem::absolute(requestedPath).lexically_normal();
            if (std::find(normalizedPaths.begin(), normalizedPaths.end(), normalized) !=
                normalizedPaths.end()) {
                continue;
            }
            core::SceneData scene = parseSceneFile(normalized);
            parsedLayers.push_back({std::move(scene), normalized});
            normalizedPaths.push_back(normalized);
        } catch (const std::exception& error) {
            errors.emplace_back(error.what());
        }
    }
    parseMilliseconds_ = elapsedMilliseconds(parseStart);

    if (parsedLayers.empty()) {
        status_ = errors.empty() ? (append ? "Selected SVG files are already loaded."
                                           : "No SVG files selected.")
                                 : std::string("Load failed: ") + errors.front();
        std::fprintf(stderr, "%s\n", status_.c_str());
        return;
    }

    const std::size_t addedLayerCount = parsedLayers.size();
    std::vector<WorkingLayer> workingLayers;
    workingLayers.reserve((append ? scenes_.size() : 0) + parsedLayers.size());
    if (append) {
        for (std::size_t i = 0; i < scenes_.size(); ++i) {
            workingLayers.push_back({std::move(scenes_[i]),
                                     std::move(loadedPaths_[i]),
                                     std::move(layerAppearances_[i])});
        }
    }
    for (ParsedLayer& layer : parsedLayers) {
        const std::size_t shapeCount = layer.scene.shapes.size();
        workingLayers.push_back(
            {std::move(layer.scene), std::move(layer.path), makeAppearance(shapeCount)});
    }

    std::sort(workingLayers.begin(),
              workingLayers.end(),
              [](const WorkingLayer& left, const WorkingLayer& right) {
                  if (left.scene.depth != right.scene.depth) {
                      return left.scene.depth < right.scene.depth;
                  }
                  return left.path.filename() < right.path.filename();
              });

    std::vector<core::SceneData> loadedScenes;
    std::vector<std::filesystem::path> acceptedPaths;
    std::vector<core::LayerAppearance> appearances;
    loadedScenes.reserve(workingLayers.size());
    acceptedPaths.reserve(workingLayers.size());
    appearances.reserve(workingLayers.size());
    core::Rect combinedBounds;
    float minDepth = std::numeric_limits<float>::max();
    float maxDepth = std::numeric_limits<float>::lowest();
    bool hasDepthMetadata = false;
    for (WorkingLayer& layer : workingLayers) {
        combinedBounds.include(layer.scene.bounds);
        minDepth = std::min(minDepth, layer.scene.minZ);
        maxDepth = std::max(maxDepth, layer.scene.maxZ);
        hasDepthMetadata = hasDepthMetadata || layer.scene.depthFromFilename ||
                           layer.scene.sourceType == core::SceneSourceType::TriangleText;
        loadedScenes.push_back(std::move(layer.scene));
        acceptedPaths.push_back(std::move(layer.path));
        appearances.push_back(std::move(layer.appearance));
    }

    const auto meshStart = std::chrono::steady_clock::now();
    core::MeshBuildStats builtStats;
    core::SceneMesh built = core::MeshBuilder::build(loadedScenes, &builtStats);
    meshMilliseconds_ = elapsedMilliseconds(meshStart);

    scenes_ = std::move(loadedScenes);
    layerAppearances_ = std::move(appearances);
    loadedPaths_ = std::move(acceptedPaths);
    meshStats_ = builtStats;
    sceneBounds_ = combinedBounds;
    minDepth_ = minDepth;
    maxDepth_ = maxDepth;
    hasDepthMetadata_ = hasDepthMetadata;
    mesh_ = std::move(built);
    uploadScene();
    camera_.fit(sceneBounds_, minDepth_, maxDepth_);
    viewportDirty_ = true;
    ui_.setSourcePath(core::pathToUtf8(loadedPaths_.front()));

    std::ostringstream status;
    status << (append ? "Added " : "Loaded ") << addedLayerCount << " SVG layer"
           << (addedLayerCount == 1 ? "" : "s");
    if (append) {
        status << "  |  total " << scenes_.size();
    }
    if (hasDepthMetadata_) {
        status << "  |  height " << minDepth_ << " .. " << maxDepth_;
    } else {
        status << "  |  no depth-* value in file names";
    }
    if (!errors.empty()) {
        status << "  |  " << errors.size() << " file(s) failed";
    }
    status_ = status.str();

    const std::string title =
        scenes_.size() == 1 ? core::pathToUtf8(loadedPaths_.front().filename())
                            : std::to_string(scenes_.size()) + " SVG layers";
    glfwSetWindowTitle(window_, ("SVG Viewer - " + title).c_str());
}

void Application::uploadScene() {
    renderer_.upload(mesh_);
    renderStats_ = {};
    viewportDirty_ = true;
}

void Application::renderScene(int pixelX, int pixelY, int pixelWidth, int pixelHeight) {
    const core::Color background =
        darkTheme_ ? core::Color::rgba(18, 22, 28) : core::Color::rgba(241, 244, 247);
    renderStats_ = renderer_.draw(camera_,
                                  pixelX,
                                  pixelY,
                                  pixelWidth,
                                  pixelHeight,
                                  background,
                                  std::span<const core::LayerAppearance>(layerAppearances_));
}

std::filesystem::path Application::assetPath(std::string_view relative) const {
    const std::filesystem::path configured(VIEWER_ASSET_DIR);
    const std::filesystem::path configuredPath = configured / relative;
    if (std::filesystem::exists(configuredPath)) {
        return configuredPath;
    }
    return std::filesystem::current_path() / "assets" / relative;
}

std::vector<std::filesystem::path> Application::sampleAssetPaths() const {
    return {
        assetPath("samples/layers/layer_001-depth-0.00.svg"),
        assetPath("samples/layers/layer_002-depth-30.00.svg"),
        assetPath("samples/layers/layer_003-depth-60.20.svg"),
    };
}

ui::ViewerViewStats Application::makeViewStats() const {
    ui::ViewerViewStats stats;
    if (loadedPaths_.size() == 1) {
        stats.sourcePath = core::pathToUtf8(loadedPaths_.front());
    } else if (!loadedPaths_.empty()) {
        stats.sourcePath = std::to_string(loadedPaths_.size()) + " SVG layers  |  " +
                           core::pathToUtf8(loadedPaths_.front().parent_path());
    }
    stats.status = status_;
    std::map<std::string, std::size_t> elementCounts;
    for (std::size_t sceneIndex = 0; sceneIndex < scenes_.size(); ++sceneIndex) {
        const core::SceneData& scene = scenes_[sceneIndex];
        stats.warnings.insert(
            stats.warnings.end(), scene.warnings.begin(), scene.warnings.end());
        const core::LayerAppearance appearance =
            sceneIndex < layerAppearances_.size() ? layerAppearances_[sceneIndex]
                                                  : core::LayerAppearance{};
        ui::LayerInfo layer;
        layer.sourcePath = scene.source;
        layer.name = core::pathToUtf8(loadedPaths_[sceneIndex].filename());
        layer.depth = scene.depth;
        layer.hasDepth = scene.depthFromFilename;
        layer.editableDepth = scene.sourceType == core::SceneSourceType::Svg;
        layer.visible = appearance.visible;
        layer.overrideFill = appearance.overrideFill;
        layer.overrideStroke = appearance.overrideStroke;
        layer.fillColor = appearance.fillColor;
        layer.strokeColor = appearance.strokeColor;
        stats.layers.push_back(std::move(layer));
        ui::LayerInfo& layerInfo = stats.layers.back();
        std::uint32_t pathNumber = 0;
        for (std::size_t shapeIndex = 0; shapeIndex < scene.shapes.size(); ++shapeIndex) {
            const core::Shape& shape = scene.shapes[shapeIndex];
            ++elementCounts[std::string(core::svgElementTypeName(shape.type))];
            if (shape.type == core::SvgElementType::Path) {
                const bool pathVisible =
                    shapeIndex >= appearance.pathVisibility.size() ||
                    appearance.pathVisibility[shapeIndex];
                layerInfo.paths.push_back(
                    {static_cast<std::uint32_t>(shapeIndex),
                     "path #" + std::to_string(++pathNumber),
                     pathVisible});
            }
        }
        if (!scene.triangles.empty()) {
            elementCounts["triangle"] += scene.triangles.size();
        }
    }
    for (const auto& [name, count] : elementCounts) {
        stats.elements.push_back({name, count});
    }
    stats.bounds = sceneBounds_;
    stats.shapeCount = meshStats_.sourceShapes + meshStats_.sourceTriangles;
    stats.layerCount = scenes_.size();
    stats.vertexCount = mesh_.vertices.size();
    stats.triangleCount = mesh_.indices.size() / 3;
    stats.batchCount = mesh_.batches.size();
    stats.visibleBatches = renderStats_.visibleBatches;
    stats.drawCalls = renderStats_.drawCalls;
    stats.parseMilliseconds = parseMilliseconds_;
    stats.meshMilliseconds = meshMilliseconds_;
    stats.zoom = camera_.zoomFactor();
    stats.minDepth = minDepth_;
    stats.maxDepth = maxDepth_;
    stats.hasDepthRange = hasDepthMetadata_;
    stats.is3D = camera_.is3D();
    stats.darkTheme = darkTheme_;
    stats.msaaSamples = msaaSamples_;
    stats.hasMouseWorldPosition = hasMouseWorldPosition_;
    stats.mouseWorldPosition = mouseWorldPosition_;
    return stats;
}

void Application::onFileDrop(GLFWwindow* window, int count, const char** paths) {
    if (window == nullptr || count <= 0 || paths == nullptr) {
        return;
    }
    auto* application = static_cast<Application*>(glfwGetWindowUserPointer(window));
    if (application != nullptr) {
        application->droppedPaths_.clear();
        for (int i = 0; i < count; ++i) {
            if (paths[i] != nullptr) {
                application->droppedPaths_.push_back(core::pathFromUtf8(paths[i]));
            }
        }
    }
}

void Application::shutdown() {
    if (imguiInitialized_) {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();
        imguiInitialized_ = false;
    }
    if (window_ != nullptr) {
        renderer_.shutdown();
        glfwDestroyWindow(window_);
        window_ = nullptr;
        glfwTerminate();
    }
    if (!lastSvgDirectory_.empty()) {
        settingsStore_.save({lastSvgDirectory_});
    }
}

}  // namespace viewer::app
