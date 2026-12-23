#pragma once

#include "viewer/core/MeshBuilder.h"
#include "viewer/core/Scene.h"
#include "viewer/core/ViewCamera.h"
#include "viewer/render/BatchRenderer.h"
#include "viewer/svg/SvgParser.h"
#include "viewer/txt/TriangleTextParser.h"
#include "viewer/ui/ViewerUi.h"
#include "viewer/platform/UserSettings.h"

#include <filesystem>
#include <string>
#include <vector>

struct GLFWwindow;

namespace viewer::app {

class Application {
public:
    Application() = default;
    ~Application();

    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;

    int run(int argc, char** argv);

private:
    void initialize();
    void shutdown();
    void mainLoop();
    void loadFile(const std::filesystem::path& path);
    void loadFiles(const std::vector<std::filesystem::path>& paths, bool append);
    void importFiles();
    void openArke();
    void importArkeSelection();
    void importSelectedFiles(const std::vector<std::filesystem::path>& paths);
    [[nodiscard]] core::SceneData parseSceneFile(const std::filesystem::path& path);
    void deleteFiles(const std::vector<std::string>& sourcePaths);
    void updateLayerDepth(std::size_t layerIndex, float depth);
    void commitLayerDepthOrder();
    void createWindow();
    void uploadScene();
    void renderScene(int pixelX, int pixelY, int pixelWidth, int pixelHeight);
    [[nodiscard]] std::filesystem::path assetPath(std::string_view relative) const;
    [[nodiscard]] std::vector<std::filesystem::path> sampleAssetPaths() const;
    [[nodiscard]] ui::ViewerViewStats makeViewStats() const;

    static void onFileDrop(GLFWwindow* window, int count, const char** paths);

    GLFWwindow* window_ = nullptr;
    svg::SvgParser parser_;
    txt::TriangleTextParser triangleParser_;
    ui::ViewerUi ui_;
    render::BatchRenderer renderer_;
    core::ViewCamera camera_;
    std::vector<core::SceneData> scenes_;
    std::vector<core::LayerAppearance> layerAppearances_;
    core::SceneMesh mesh_;
    core::MeshBuildStats meshStats_;
    render::RenderStats renderStats_;
    platform::UserSettingsStore settingsStore_;
    std::vector<std::filesystem::path> loadedPaths_;
    core::Rect sceneBounds_;
    float minDepth_ = 0.0F;
    float maxDepth_ = 0.0F;
    bool hasDepthMetadata_ = false;
    bool hasMouseWorldPosition_ = false;
    core::Vec2 mouseWorldPosition_{};
    std::string status_ = "Import SVG files to begin.";
    std::filesystem::path lastSvgDirectory_;
    std::vector<std::filesystem::path> droppedPaths_;
    std::vector<std::filesystem::path> pendingInitialPaths_;
    double parseMilliseconds_ = 0.0;
    double meshMilliseconds_ = 0.0;
    bool imguiInitialized_ = false;
    int msaaSamples_ = 0;
    bool viewportDirty_ = true;
    bool darkTheme_ = false;
};

}  // namespace viewer::app
