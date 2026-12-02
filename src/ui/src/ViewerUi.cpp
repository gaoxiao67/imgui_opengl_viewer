#include "viewer/ui/ViewerUi.h"

#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string_view>

namespace viewer::ui {
namespace {

void copyToBuffer(std::array<char, 1024>& buffer, std::string_view text) {
    const std::size_t count = std::min(text.size(), buffer.size() - 1);
    std::memcpy(buffer.data(), text.data(), count);
    buffer[count] = '\0';
}

void drawMetric(const char* label, const char* value) {
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TextDisabled("%s", label);
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(value);
}

[[nodiscard]] ImVec4 toImVec4(core::Color color) {
    return {static_cast<float>(color.r) / 255.0F,
            static_cast<float>(color.g) / 255.0F,
            static_cast<float>(color.b) / 255.0F,
            static_cast<float>(color.a) / 255.0F};
}

[[nodiscard]] core::Color toColor(const float values[3]) {
    const auto channel = [](float value) {
        return static_cast<std::uint8_t>(
            std::clamp(value, 0.0F, 1.0F) * 255.0F);
    };
    return core::Color::rgba(channel(values[0]), channel(values[1]), channel(values[2]));
}

}  // namespace

ViewerUi::ViewerUi() {
    copyToBuffer(pathBuffer_, "");
}

void ViewerUi::applyTheme() {
    if (theme_ == appliedTheme_) {
        return;
    }

    if (theme_ == UiTheme::Dark) {
        ImGui::StyleColorsDark();
        ImGuiStyle& style = ImGui::GetStyle();
        style.Colors[ImGuiCol_WindowBg] = ImVec4(0.065F, 0.075F, 0.09F, 1.0F);
        style.Colors[ImGuiCol_ChildBg] = ImVec4(0.075F, 0.085F, 0.105F, 1.0F);
        style.Colors[ImGuiCol_FrameBg] = ImVec4(0.12F, 0.14F, 0.17F, 1.0F);
        style.Colors[ImGuiCol_Button] = ImVec4(0.14F, 0.22F, 0.29F, 1.0F);
        style.Colors[ImGuiCol_ButtonHovered] = ImVec4(0.18F, 0.34F, 0.45F, 1.0F);
        style.Colors[ImGuiCol_ButtonActive] = ImVec4(0.20F, 0.42F, 0.56F, 1.0F);
    } else {
        ImGui::StyleColorsLight();
        ImGuiStyle& style = ImGui::GetStyle();
        style.Colors[ImGuiCol_WindowBg] = ImVec4(0.94F, 0.95F, 0.96F, 1.0F);
        style.Colors[ImGuiCol_ChildBg] = ImVec4(0.98F, 0.98F, 0.99F, 1.0F);
        style.Colors[ImGuiCol_FrameBg] = ImVec4(0.88F, 0.90F, 0.92F, 1.0F);
        style.Colors[ImGuiCol_Button] = ImVec4(0.80F, 0.86F, 0.91F, 1.0F);
        style.Colors[ImGuiCol_ButtonHovered] = ImVec4(0.70F, 0.80F, 0.90F, 1.0F);
        style.Colors[ImGuiCol_ButtonActive] = ImVec4(0.60F, 0.74F, 0.87F, 1.0F);
    }
    ImGui::GetStyle().WindowRounding = 0.0F;
    ImGui::GetStyle().FrameRounding = 4.0F;
    appliedTheme_ = theme_;
}

void ViewerUi::setSourcePath(std::string_view path) {
    copyToBuffer(pathBuffer_, path);
}

void ViewerUi::draw(const ViewerViewStats& stats,
                    UiActions& actions,
                    float deltaSeconds) {
    actions = {};
    applyTheme();
    actions.darkTheme = theme_ == UiTheme::Dark;
    framesPerSecond_ = framesPerSecond_ * 0.92F + (1.0F / std::max(deltaSeconds, 1.0e-4F)) * 0.08F;

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0F);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0F);
    constexpr ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_NoBackground;
    ImGui::Begin("SVG Viewer Shell", nullptr, flags);
    ImGui::PopStyleVar(2);

    ImGui::BeginChild("##Sidebar", ImVec2(315.0F, 0.0F), false);
    ImGui::Dummy(ImVec2(0.0F, 6.0F));
    ImGui::TextColored(ImVec4(0.42F, 0.78F, 0.95F, 1.0F), "VECTOR VIEWER");
    const char* themeButtonText = theme_ == UiTheme::Dark ? "Light theme" : "Dark theme";
    const float themeButtonWidth = ImGui::CalcTextSize(themeButtonText).x +
                                   ImGui::GetStyle().FramePadding.x * 2.0F;
    ImGui::SameLine(ImGui::GetWindowWidth() - themeButtonWidth - 12.0F);
    if (ImGui::SmallButton(themeButtonText)) {
        theme_ = theme_ == UiTheme::Dark ? UiTheme::Light : UiTheme::Dark;
        applyTheme();
        actions.darkTheme = theme_ == UiTheme::Dark;
    }
    ImGui::TextDisabled("ImGui / C++ / OpenGL");
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::TextUnformatted("SVG source");
    ImGui::SetNextItemWidth(-1.0F);
    ImGui::InputText("##SvgPath", pathBuffer_.data(), pathBuffer_.size());
    const float buttonWidth = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) *
                              0.5F;
    if (ImGui::Button("Load path", ImVec2(buttonWidth, 0.0F))) {
        actions.loadRequested = true;
        actions.path = pathBuffer_.data();
    }
    ImGui::SameLine();
    if (ImGui::Button("Reload", ImVec2(buttonWidth, 0.0F))) {
        actions.reloadRequested = true;
    }
    if (ImGui::Button("Import SVG files...", ImVec2(-1.0F, 0.0F))) {
        actions.importRequested = true;
    }
    if (ImGui::Button(stats.is3D ? "Switch to 2D projection" : "Switch to 3D view",
                      ImVec2(-1.0F, 0.0F))) {
        actions.toggleViewModeRequested = true;
    }
    if (stats.is3D) {
        ImGui::TextDisabled("Axes");
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.94F, 0.35F, 0.35F, 1.0F), "X");
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.36F, 0.80F, 0.48F, 1.0F), "Y");
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.35F, 0.61F, 1.0F, 1.0F), "Z");
    }
    if (ImGui::Button("Load included sample", ImVec2(-1.0F, 0.0F))) {
        actions.sampleRequested = true;
    }
    if (ImGui::Button("Fit view", ImVec2(-1.0F, 0.0F))) {
        actions.resetViewRequested = true;
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::TextUnformatted("Scene");
    if (ImGui::BeginTable("##SceneStats", 2, ImGuiTableFlags_SizingStretchProp)) {
        char buffer[96]{};
        std::snprintf(buffer, sizeof(buffer), "%zu", stats.shapeCount);
        drawMetric("Elements", buffer);
        std::snprintf(buffer, sizeof(buffer), "%zu", stats.layerCount);
        drawMetric("Layers", buffer);
        std::snprintf(buffer, sizeof(buffer), "%zu", stats.vertexCount);
        drawMetric("Vertices", buffer);
        std::snprintf(buffer, sizeof(buffer), "%zu", stats.triangleCount);
        drawMetric("Triangles", buffer);
        std::snprintf(buffer, sizeof(buffer), "%zu", stats.batchCount);
        drawMetric("Batches", buffer);
        std::snprintf(buffer, sizeof(buffer), "%zu", stats.visibleBatches);
        drawMetric("Visible", buffer);
        std::snprintf(buffer, sizeof(buffer), "%zu", stats.drawCalls);
        drawMetric("Draw calls", buffer);
        std::snprintf(buffer, sizeof(buffer), "%.1f", stats.zoom);
        drawMetric(stats.is3D ? "Distance" : "Zoom", buffer);
        std::snprintf(buffer, sizeof(buffer), "%dx", stats.msaaSamples);
        drawMetric("MSAA", buffer);
        ImGui::EndTable();
    }

    if (stats.bounds.valid()) {
        ImGui::Spacing();
        ImGui::TextDisabled("Bounds  %.1f x %.1f", stats.bounds.width(), stats.bounds.height());
    }
    if (stats.hasDepthRange) {
        ImGui::TextDisabled("Height  %.2f .. %.2f", stats.minDepth, stats.maxDepth);
    }
    if (!stats.layers.empty()) {
        ImGui::Spacing();
        ImGui::TextUnformatted("File display controls");
        if (hasSelectedLayer_ && selectedLayerIndex_ >= stats.layers.size()) {
            hasSelectedLayer_ = false;
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Delete selected") && hasSelectedLayer_) {
            actions.deleteSelectedLayer = true;
            actions.selectedLayerIndex = selectedLayerIndex_;
            hasSelectedLayer_ = false;
        }
        ImGui::BeginChild("##LayerList", ImVec2(0.0F, 238.0F), true);
        for (std::size_t layerIndex = 0; layerIndex < stats.layers.size(); ++layerIndex) {
            const LayerInfo& layer = stats.layers[layerIndex];
            ImGui::PushID(static_cast<int>(layerIndex));
            bool visible = layer.visible;
            float depth = layer.depth;
            const ImVec4 layerColor = toImVec4(layer.fillColor);
            float colorValues[3] = {layerColor.x, layerColor.y, layerColor.z};
            const bool selected =
                hasSelectedLayer_ && selectedLayerIndex_ == layerIndex;

            ImGui::Checkbox("##Visible", &visible);
            ImGui::SameLine();
            if (ImGui::Selectable(layer.name.c_str(), selected)) {
                hasSelectedLayer_ = true;
                selectedLayerIndex_ = layerIndex;
            }

            ImGui::SetNextItemWidth(96.0F);
            const bool depthChanged = ImGui::DragFloat(
                "##Z", &depth, 0.1F, -1.0e6F, 1.0e6F, "Z %.3f");
            const bool depthCommitted = ImGui::IsItemDeactivatedAfterEdit();
            ImGui::SameLine(112.0F);

            constexpr ImGuiColorEditFlags colorFlags =
                ImGuiColorEditFlags_NoInputs;
            const bool colorChanged =
                ImGui::ColorEdit3("Color", colorValues, colorFlags);
            if (colorChanged || visible != layer.visible || depthChanged ||
                depthCommitted) {
                const core::Color color = toColor(colorValues);
                LayerControlUpdate update;
                update.layerIndex = layerIndex;
                update.visible = visible;
                update.overrideFill = true;
                update.overrideStroke = true;
                update.fillColor = core::Color::rgba(color.r, color.g, color.b, 128);
                update.strokeColor = core::Color::rgba(color.r, color.g, color.b, 255);
                update.depth = depth;
                update.depthChanged = depthChanged;
                update.depthCommitted = depthCommitted;
                actions.layerUpdates.push_back(update);
            }
            ImGui::Separator();
            ImGui::PopID();
        }
        ImGui::EndChild();
        if (hasSelectedLayer_ && ImGui::IsKeyPressed(ImGuiKey_Delete, false)) {
            actions.deleteSelectedLayer = true;
            actions.selectedLayerIndex = selectedLayerIndex_;
            hasSelectedLayer_ = false;
        }
    }
    if (!stats.elements.empty()) {
        ImGui::Spacing();
        ImGui::TextUnformatted("SVG elements");
        for (const ElementCount& element : stats.elements) {
            ImGui::BulletText("%s: %zu", element.name.c_str(), element.count);
        }
    }
    ImGui::Spacing();
    ImGui::TextDisabled("Parse  %.2f ms", stats.parseMilliseconds);
    ImGui::TextDisabled("Mesh   %.2f ms", stats.meshMilliseconds);
    ImGui::TextDisabled("UI     %.0f FPS", framesPerSecond_);

    if (!stats.status.empty()) {
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::PushTextWrapPos(0.0F);
        ImGui::TextWrapped("%s", stats.status.c_str());
        ImGui::PopTextWrapPos();
    }
    if (!stats.warnings.empty()) {
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextColored(theme_ == UiTheme::Dark ? ImVec4(1.0F, 0.72F, 0.28F, 1.0F)
                                                   : ImVec4(0.62F, 0.34F, 0.02F, 1.0F),
                           "Parser notes");
        for (std::size_t i = 0; i < std::min<std::size_t>(stats.warnings.size(), 4); ++i) {
            ImGui::PushTextWrapPos(0.0F);
            ImGui::BulletText("%s", stats.warnings[i].c_str());
            ImGui::PopTextWrapPos();
        }
    }
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextDisabled(stats.is3D
                            ? "Left drag: orbit   Right drag: pan\nWheel: zoom   Drop SVG files to load"
                            : "Middle drag: pan   Wheel: zoom\nDrop SVG files to load");
    ImGui::EndChild();

    ImGui::SameLine();
    ImGui::BeginChild("##ViewportPanel",
                      ImVec2(0.0F, 0.0F),
                      false,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                          ImGuiWindowFlags_NoBackground);
    const ImVec2 available = ImGui::GetContentRegionAvail();
    actions.viewportPixelPosition = {ImGui::GetCursorScreenPos().x,
                                     ImGui::GetCursorScreenPos().y};
    actions.viewportPixelSize = {available.x, available.y};
    if (available.x > 1.0F && available.y > 1.0F) {
        ImGui::InvisibleButton("##SceneCanvas",
                               available,
                               ImGuiButtonFlags_MouseButtonLeft |
                                   ImGuiButtonFlags_MouseButtonRight |
                                   ImGuiButtonFlags_MouseButtonMiddle);
        const ImVec2 imageMin = ImGui::GetItemRectMin();
        actions.viewportHovered = ImGui::IsItemHovered();
        if (actions.viewportHovered) {
            const ImGuiIO& io = ImGui::GetIO();
            actions.wheelDelta = io.MouseWheel;
            if (!stats.is3D) {
                actions.hasMousePosition = true;
                actions.mouseViewportPosition = {io.MousePos.x - imageMin.x,
                                                 io.MousePos.y - imageMin.y};
                if (ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) {
                    actions.panPixels = {io.MouseDelta.x, io.MouseDelta.y};
                }
            } else {
                if (ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
                    actions.orbitPixels = {io.MouseDelta.x, io.MouseDelta.y};
                }
                if (ImGui::IsMouseDragging(ImGuiMouseButton_Right) ||
                    ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) {
                    actions.panPixels = {io.MouseDelta.x, io.MouseDelta.y};
                }
            }
        }

        const char* overlayText =
            stats.sourcePath.empty() ? "No SVG loaded" : stats.sourcePath.c_str();
        ImGui::GetWindowDrawList()->AddText(ImVec2(imageMin.x + 16.0F, imageMin.y + 14.0F),
                                           IM_COL32(150, 164, 181, 220),
                                           overlayText);
        char modeText[160]{};
        std::snprintf(modeText,
                      sizeof(modeText),
                      "%s   |   %zu layer%s",
                      stats.is3D ? "3D perspective" : "2D orthographic +Z",
                      stats.layerCount,
                      stats.layerCount == 1 ? "" : "s");
        ImGui::GetWindowDrawList()->AddText(ImVec2(imageMin.x + 16.0F, imageMin.y + 34.0F),
                                           IM_COL32(118, 185, 222, 235),
                                           modeText);
        if (stats.is3D) {
            const ImVec2 imageMax = ImGui::GetItemRectMax();
            const float legendX = imageMax.x - 88.0F;
            const float legendY = imageMax.y - 28.0F;
            ImGui::GetWindowDrawList()->AddText(
                ImVec2(legendX, legendY), IM_COL32(239, 88, 88, 255), "X");
            ImGui::GetWindowDrawList()->AddText(
                ImVec2(legendX + 26.0F, legendY), IM_COL32(92, 205, 122, 255), "Y");
            ImGui::GetWindowDrawList()->AddText(
                ImVec2(legendX + 52.0F, legendY), IM_COL32(89, 155, 255, 255), "Z");
        } else if (actions.viewportHovered && stats.hasMouseWorldPosition) {
            const ImVec2 imageMax = ImGui::GetItemRectMax();
            char mouseText[128]{};
            std::snprintf(mouseText,
                          sizeof(mouseText),
                          "X %.3f   Y %.3f",
                          stats.mouseWorldPosition.x,
                          stats.mouseWorldPosition.y);
            const ImVec2 textPosition{imageMin.x + 16.0F, imageMax.y - 30.0F};
            const ImVec2 textSize = ImGui::CalcTextSize(mouseText);
            ImGui::GetWindowDrawList()->AddRectFilled(
                ImVec2(textPosition.x - 6.0F, textPosition.y - 4.0F),
                ImVec2(textPosition.x + textSize.x + 6.0F,
                       textPosition.y + textSize.y + 4.0F),
                IM_COL32(0, 0, 0, 150),
                4.0F);
            ImGui::GetWindowDrawList()->AddText(
                textPosition, IM_COL32(220, 235, 246, 255), mouseText);
        }
    }
    ImGui::EndChild();
    ImGui::End();
}

}  // namespace viewer::ui
