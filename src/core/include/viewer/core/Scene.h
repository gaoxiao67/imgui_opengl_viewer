#pragma once

#include "viewer/core/Math.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace viewer::core {

enum class FillRule : std::uint8_t {
    NonZero,
    EvenOdd,
};

enum class SceneSourceType : std::uint8_t {
    Svg,
    TriangleText,
};

enum class SvgElementType : std::uint8_t {
    Unknown,
    Path,
    Rect,
    Circle,
    Ellipse,
    Line,
    Polyline,
    Polygon,
};

[[nodiscard]] constexpr std::string_view svgElementTypeName(SvgElementType type) {
    switch (type) {
        case SvgElementType::Path:
            return "path";
        case SvgElementType::Rect:
            return "rect";
        case SvgElementType::Circle:
            return "circle";
        case SvgElementType::Ellipse:
            return "ellipse";
        case SvgElementType::Line:
            return "line";
        case SvgElementType::Polyline:
            return "polyline";
        case SvgElementType::Polygon:
            return "polygon";
        case SvgElementType::Unknown:
            return "unknown";
    }
    return "unknown";
}

[[nodiscard]] constexpr SvgElementType svgElementTypeFromName(std::string_view name) {
    if (name == "path") {
        return SvgElementType::Path;
    }
    if (name == "rect") {
        return SvgElementType::Rect;
    }
    if (name == "circle") {
        return SvgElementType::Circle;
    }
    if (name == "ellipse") {
        return SvgElementType::Ellipse;
    }
    if (name == "line") {
        return SvgElementType::Line;
    }
    if (name == "polyline") {
        return SvgElementType::Polyline;
    }
    if (name == "polygon") {
        return SvgElementType::Polygon;
    }
    return SvgElementType::Unknown;
}

struct Paint {
    bool enabled = false;
    Color color = Color::rgba(0, 0, 0);
};

struct Stroke {
    bool enabled = false;
    Color color = Color::rgba(0, 0, 0);
    float width = 1.0F;
};

struct Contour {
    std::vector<Vec2> points;
    bool closed = false;
};

struct Shape {
    std::vector<Contour> contours;
    Paint fill;
    Stroke stroke;
    FillRule fillRule = FillRule::NonZero;
    SvgElementType type = SvgElementType::Unknown;
    std::string element;
};

struct SpatialTriangle {
    Vec3 a;
    Vec3 b;
    Vec3 c;
};

struct SceneData {
    std::string source;
    SceneSourceType sourceType = SceneSourceType::Svg;
    float depth = 0.0F;
    bool depthFromFilename = false;
    float minZ = 0.0F;
    float maxZ = 0.0F;
    Rect bounds;
    std::vector<Shape> shapes;
    std::vector<SpatialTriangle> triangles;
    std::vector<std::string> warnings;
};

struct LayerAppearance {
    bool visible = true;
    bool overrideFill = false;
    bool overrideStroke = false;
    Color fillColor = Color::rgba(220, 228, 238);
    Color strokeColor = Color::rgba(80, 170, 230);
    std::vector<bool> pathVisibility;
};

// OpenGL-ready, backend-independent scene mesh. All shapes live in the same
// vertex/index arrays and are split only into draw ranges by paint state.
struct Vertex {
    Vec3 position;
    Color color;
    // Offsets are in the projected edge's tangent/normal frame when
    // lineDirection is set, or in screen X/Y for a plain point marker.
    Vec2 markerOffset{};
    float markerHalfSizePixels = 0.0F;
    float emphasis = 0.0F;
    Vec3 lineDirection{};
    float lineSide = 0.0F;
    float lineHalfWidthPixels = 0.0F;
};

enum class DrawPrimitive : std::uint8_t {
    Triangles,
};

struct DrawBatch {
    std::uint32_t firstIndex = 0;
    std::uint32_t indexCount = 0;
    Rect bounds;
    bool usesStroke = false;
    DrawPrimitive primitive = DrawPrimitive::Triangles;
    SvgElementType elementType = SvgElementType::Unknown;
    float sourceStrokeWidth = 1.0F;
    int layerIndex = -1;
    std::uint32_t elementIndex = 0;
    std::uint32_t contourIndex = 0;
    std::uint32_t pathIndex = std::numeric_limits<std::uint32_t>::max();
    bool isAxis = false;
};

struct SceneMesh {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<DrawBatch> batches;
    Rect bounds;
    float minDepth = std::numeric_limits<float>::max();
    float maxDepth = std::numeric_limits<float>::lowest();

    [[nodiscard]] bool hasDepthRange() const { return minDepth <= maxDepth; }
};

struct MeshBuildStats {
    std::size_t sourceShapes = 0;
    std::size_t sourceTriangles = 0;
    std::size_t emittedBatches = 0;
    std::size_t skippedContours = 0;
};

}  // namespace viewer::core
