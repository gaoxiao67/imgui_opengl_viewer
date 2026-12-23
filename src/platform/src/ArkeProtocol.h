#pragma once

#include <filesystem>
#include <string_view>
#include <vector>

namespace viewer::platform::detail {

[[nodiscard]] std::vector<std::filesystem::path> parseArkeSelection(std::string_view reply);

}  // namespace viewer::platform::detail
