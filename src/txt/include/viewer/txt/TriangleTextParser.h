#pragma once

#include "viewer/core/Scene.h"

#include <filesystem>
#include <string>
#include <string_view>

namespace viewer::txt {

class TriangleTextParser {
public:
    [[nodiscard]] core::SceneData parseFile(const std::filesystem::path& file) const;
    [[nodiscard]] core::SceneData parseString(std::string_view text,
                                              std::string sourceName = "<memory>") const;
};

}  // namespace viewer::txt
