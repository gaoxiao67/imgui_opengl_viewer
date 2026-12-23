#pragma once

#include "viewer/core/Math.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace viewer::ui {

enum class UiTheme {
    Dark,
    Light,
};

struct LayerInfo {
    std::string sourcePath;
    std::string name;
    float depth = 0.0F;
    bool hasDepth = false;
    bool editableDepth = true;
    bool visible = true;
    bool overrideFill = false;
    bool overrideStroke = false;
    core::Color fillColor = core::Color::rgba(220, 228, 238);
    core::Color strokeColor = core::Color::rgba(80, 170, 230);
    struct PathControl {
        std::uint32_t pathIndex = 0;
        std::string label;
        bool visible = true;
    };
    std::vector<PathControl> paths;
};

struct LayerControlUpdate {
    std::size_t layerIndex = 0;
    bool visible = true;
    bool overrideFill = false;
    bool overrideStroke = false;
    core::Color fillColor = core::Color::rgba(220, 228, 238);
    core::Color strokeColor = core::Color::rgba(80, 170, 230);
    float depth = 0.0F;
    bool depthChanged = false;
    bool depthCommitted = false;
};

struct ElementCount {
    std::string name;
    std::size_t count = 0;
};

struct PathVisibilityUpdate {
    std::size_t layerIndex = 0;
    std::uint32_t pathIndex = 0;
    bool visible = true;
};

struct ViewerViewStats {
    std::string sourcePath;
    std::string status;
    std::vector<std::string> warnings;
    std::vector<LayerInfo> layers;
    std::vector<ElementCount> elements;
    core::Rect bounds;
    std::size_t shapeCount = 0;
    std::size_t vertexCount = 0;
    std::size_t triangleCount = 0;
    std::size_t batchCount = 0;
    std::size_t layerCount = 0;
    std::size_t visibleBatches = 0;
    std::size_t drawCalls = 0;
    double parseMilliseconds = 0.0;
    double meshMilliseconds = 0.0;
    float zoom = 1.0F;
    float minDepth = 0.0F;
    float maxDepth = 0.0F;
    bool hasDepthRange = false;
    bool is3D = false;
    bool darkTheme = true;
    int msaaSamples = 0;
    bool hasMouseWorldPosition = false;
    core::Vec2 mouseWorldPosition{};
};

struct UiActions {
    bool importRequested = false;
    bool openArkeRequested = false;
    bool importArkeSelectionRequested = false;
    bool loadRequested = false;
    bool reloadRequested = false;
    bool sampleRequested = false;
    bool resetViewRequested = false;
    bool toggleViewModeRequested = false;
    bool darkTheme = true;
    std::string path;
    std::vector<LayerControlUpdate> layerUpdates;
    std::vector<PathVisibilityUpdate> pathVisibilityUpdates;
    std::vector<std::string> filesToDelete;
    bool deleteSelectedFiles = false;
    std::vector<std::string> filesToSetVisibility;
    bool setSelectedFilesVisibility = false;
    bool selectedFilesVisible = true;
    bool hasMousePosition = false;
    core::Vec2 mouseViewportPosition{};
    core::Vec2 panPixels{};
    core::Vec2 orbitPixels{};
    float wheelDelta = 0.0F;
    core::Vec2 viewportPixelPosition{};
    core::Vec2 viewportPixelSize{};
    bool viewportHovered = false;
};

class ViewerUi {
public:
    ViewerUi();

    void draw(const ViewerViewStats& stats,
              UiActions& actions,
              float deltaSeconds);

    void setSourcePath(std::string_view path);
    [[nodiscard]] UiTheme theme() const { return theme_; }

private:
    void applyTheme();

    std::array<char, 1024> pathBuffer_{};
    float framesPerSecond_ = 0.0F;
    UiTheme theme_ = UiTheme::Light;
    UiTheme appliedTheme_ = UiTheme::Dark;
    float sidebarWidth_ = 360.0F;
    std::vector<std::string> selectedFileSources_;
    std::string colorEditorSource_;
    bool hasFileSelectionAnchor_ = false;
    std::string fileSelectionAnchor_;
};

}  // namespace viewer::ui
