#pragma once

#include <filesystem>
#include <vector>

namespace viewer::platform {

// Opens a multi-select scene file picker. ownerWindow is a native window handle.
[[nodiscard]] std::vector<std::filesystem::path> pickSceneFiles(
    void* ownerWindow,
    const std::filesystem::path& initialDirectory);

}  // namespace viewer::platform
