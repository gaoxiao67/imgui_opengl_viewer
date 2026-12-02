#pragma once

#include "viewer/core/Scene.h"

#include <filesystem>
#include <string>
#include <string_view>

namespace viewer::svg {

struct SvgParserOptions {
    float curveTolerance = 0.2F;
    int maxCurveDepth = 10;
};

class SvgParser {
public:
    using Options = SvgParserOptions;

    explicit SvgParser(Options options = {});

    [[nodiscard]] core::SceneData parseFile(const std::filesystem::path& file) const;
    [[nodiscard]] core::SceneData parseString(std::string_view xml,
                                              std::string sourceName = "<memory>") const;

private:
    Options options_;
};

}  // namespace viewer::svg
