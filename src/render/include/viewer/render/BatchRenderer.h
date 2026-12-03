#pragma once

#include "viewer/core/Scene.h"
#include "viewer/core/ViewCamera.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

namespace viewer::render {

struct RenderStats {
    std::size_t totalBatches = 0;
    std::size_t visibleBatches = 0;
    std::size_t drawCalls = 0;
};

class BatchRenderer {
public:
    BatchRenderer() = default;
    ~BatchRenderer();

    BatchRenderer(const BatchRenderer&) = delete;
    BatchRenderer& operator=(const BatchRenderer&) = delete;

    void initialize(const std::filesystem::path& shaderDirectory);
    void shutdown();

    void upload(const core::SceneMesh& mesh);
    [[nodiscard]] RenderStats draw(const core::ViewCamera& camera,
                                   int viewportX,
                                   int viewportY,
                                   int viewportWidth,
                                   int viewportHeight,
                                   core::Color clearColor,
                                   std::span<const core::LayerAppearance> layerAppearances);

    [[nodiscard]] bool hasGeometry() const;

private:
    std::uint32_t program_ = 0;
    std::uint32_t vertexArray_ = 0;
    std::uint32_t vertexBuffer_ = 0;
    std::uint32_t indexBuffer_ = 0;
    int projectionLocation_ = -1;
    int colorOverrideLocation_ = -1;
    int useColorOverrideLocation_ = -1;
    int flattenDepthLocation_ = -1;
    int viewportSizeLocation_ = -1;
    std::size_t indexCount_ = 0;
    std::size_t batchCount_ = 0;
    std::vector<core::DrawBatch> batches_;
};

}  // namespace viewer::render
