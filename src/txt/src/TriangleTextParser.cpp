#include "viewer/txt/TriangleTextParser.h"
#include "viewer/core/PathText.h"

#include <cmath>
#include <fstream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace viewer::txt {
namespace {

void parseTriangleLine(core::SceneData& scene,
                       std::string line,
                       std::size_t lineNumber) {
    if (lineNumber == 1 && line.starts_with("\xEF\xBB\xBF")) {
        line.erase(0, 3);
    }
    const std::size_t comment = line.find('#');
    if (comment != std::string::npos) {
        line.erase(comment);
    }
    std::istringstream stream(line);
    std::vector<float> values;
    float value = 0.0F;
    while (stream >> value) {
        values.push_back(value);
    }
    if (values.empty()) {
        return;
    }
    if (values.size() != 9) {
        throw std::runtime_error("Triangle TXT line " + std::to_string(lineNumber) +
                                 " must contain 9 coordinates.");
    }
    for (float coordinate : values) {
        if (!std::isfinite(coordinate)) {
            throw std::runtime_error("Triangle TXT line " + std::to_string(lineNumber) +
                                     " contains a non-finite coordinate.");
        }
    }

    const core::SpatialTriangle triangle{
        {values[0], values[1], values[2]},
        {values[3], values[4], values[5]},
        {values[6], values[7], values[8]},
    };
    scene.triangles.push_back(triangle);
    scene.bounds.include(core::Vec2{triangle.a.x, triangle.a.y});
    scene.bounds.include(core::Vec2{triangle.b.x, triangle.b.y});
    scene.bounds.include(core::Vec2{triangle.c.x, triangle.c.y});
    scene.minZ =
        std::min({scene.minZ, triangle.a.z, triangle.b.z, triangle.c.z});
    scene.maxZ =
        std::max({scene.maxZ, triangle.a.z, triangle.b.z, triangle.c.z});
}

core::SceneData parse(std::istream& input, std::string sourceName) {
    core::SceneData scene;
    scene.source = std::move(sourceName);
    scene.sourceType = core::SceneSourceType::TriangleText;
    scene.minZ = std::numeric_limits<float>::max();
    scene.maxZ = std::numeric_limits<float>::lowest();

    std::string line;
    std::size_t lineNumber = 0;
    while (std::getline(input, line)) {
        ++lineNumber;
        parseTriangleLine(scene, std::move(line), lineNumber);
    }
    if (scene.triangles.empty()) {
        throw std::runtime_error("Triangle TXT contains no triangles: " + scene.source);
    }
    return scene;
}

}  // namespace

core::SceneData TriangleTextParser::parseFile(const std::filesystem::path& file) const {
    const std::string source = core::pathToUtf8(file);
    std::ifstream stream(file, std::ios::binary);
    if (!stream) {
        throw std::runtime_error("Unable to open triangle TXT file: " + source);
    }
    return parse(stream, source);
}

core::SceneData TriangleTextParser::parseString(std::string_view text,
                                                std::string sourceName) const {
    std::istringstream stream{std::string(text)};
    return parse(stream, std::move(sourceName));
}

}  // namespace viewer::txt
