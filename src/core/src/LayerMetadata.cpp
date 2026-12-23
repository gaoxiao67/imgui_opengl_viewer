#include "viewer/core/LayerMetadata.h"
#include "viewer/core/PathText.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <string>

namespace viewer::core {

std::optional<float> depthFromFilename(const std::filesystem::path& path) {
    std::string name = pathToUtf8(path.filename());
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });

    constexpr std::string_view marker = "depth-";
    const std::size_t markerPosition = name.rfind(marker);
    if (markerPosition == std::string::npos) {
        return std::nullopt;
    }

    const char* begin = name.c_str() + markerPosition + marker.size();
    char* end = nullptr;
    const float value = std::strtof(begin, &end);
    if (end == begin || !std::isfinite(value)) {
        return std::nullopt;
    }
    return value;
}

}  // namespace viewer::core
