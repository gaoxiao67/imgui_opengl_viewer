#pragma once

#include <filesystem>
#include <vector>

namespace viewer::platform {

void openDirectoryInArke(const std::filesystem::path& directory);
[[nodiscard]] std::vector<std::filesystem::path> selectedArkeSceneFiles();

}  // namespace viewer::platform
