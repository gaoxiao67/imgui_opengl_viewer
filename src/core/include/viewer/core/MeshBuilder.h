#pragma once

#include "viewer/core/Scene.h"

#include <vector>

namespace viewer::core {

struct MeshBuildOptions {
    float strokeMiterLimit = 2.0F;
    bool includeAxes = true;
    float axesLength = 0.0F;
    int layerIndex = -1;
};

class MeshBuilder {
public:
    using Options = MeshBuildOptions;

    [[nodiscard]] static SceneMesh build(const SceneData& scene,
                                         MeshBuildStats* stats = nullptr,
                                         Options options = Options{});
    [[nodiscard]] static SceneMesh build(const std::vector<SceneData>& scenes,
                                         MeshBuildStats* stats = nullptr,
                                         Options options = Options{});
};

}  // namespace viewer::core
