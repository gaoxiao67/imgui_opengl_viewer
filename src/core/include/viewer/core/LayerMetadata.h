#pragma once

#include <filesystem>
#include <optional>

namespace viewer::core {

// Reads the numeric suffix after "depth-" in a file name.
// Example: layer_128-depth-60.20.svg -> 60.20
[[nodiscard]] std::optional<float> depthFromFilename(const std::filesystem::path& path);

}  // namespace viewer::core
