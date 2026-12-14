#include "viewer/core/MeshBuilder.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <vector>

namespace viewer::core {
namespace {

constexpr float kEpsilon = 1.0e-7F;

[[nodiscard]] bool nearlyEqual(Vec2 a, Vec2 b) {
    return std::abs(a.x - b.x) <= kEpsilon && std::abs(a.y - b.y) <= kEpsilon;
}

[[nodiscard]] bool pointInTriangle(Vec2 p, Vec2 a, Vec2 b, Vec2 c) {
    const float ab = cross(b - a, p - a);
    const float bc = cross(c - b, p - b);
    const float ca = cross(a - c, p - c);
    const bool hasNegative = ab < -kEpsilon || bc < -kEpsilon || ca < -kEpsilon;
    const bool hasPositive = ab > kEpsilon || bc > kEpsilon || ca > kEpsilon;
    return !(hasNegative && hasPositive);
}

void appendTriangle(SceneMesh& mesh, std::uint32_t a, std::uint32_t b, std::uint32_t c) {
    mesh.indices.push_back(a);
    mesh.indices.push_back(b);
    mesh.indices.push_back(c);
}

void appendDirectionArrow(SceneMesh& mesh, Vec2 center, Vec2 edge, float depth, Color color) {
    constexpr float halfLengthPixels = 4.0F;
    constexpr Vec2 corners[] = {{1.0F, 0.0F}, {-1.0F, 0.75F}, {-1.0F, -0.75F}};
    const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
    for (Vec2 corner : corners) {
        mesh.vertices.push_back({{center.x, center.y, depth},
                                 color,
                                 corner,
                                 halfLengthPixels,
                                 1.0F,
                                 {edge.x, edge.y, 0.0F}});
    }
    appendTriangle(mesh, base, base + 1, base + 2);
}

void finishBatch(SceneMesh& mesh,
                 std::size_t firstIndex,
                 const Rect& bounds,
                 bool usesStroke,
                 MeshBuildStats* stats,
                 DrawPrimitive primitive,
                 SvgElementType elementType,
                 float sourceStrokeWidth = 1.0F,
                 int layerIndex = -1,
                 bool isAxis = false,
                 std::uint32_t elementIndex = 0,
                 std::uint32_t contourIndex = 0,
                 std::uint32_t pathIndex = std::numeric_limits<std::uint32_t>::max()) {
    if (mesh.indices.size() == firstIndex || !bounds.valid()) {
        return;
    }

    DrawBatch batch;
    batch.firstIndex = static_cast<std::uint32_t>(firstIndex);
    batch.indexCount = static_cast<std::uint32_t>(mesh.indices.size() - firstIndex);
    batch.bounds =
        bounds.expanded(usesStroke ? std::max(1.0F, sourceStrokeWidth * 0.5F) : 0.0F);
    batch.usesStroke = usesStroke;
    batch.primitive = primitive;
    batch.elementType = elementType;
    batch.sourceStrokeWidth = sourceStrokeWidth;
    batch.layerIndex = layerIndex;
    batch.elementIndex = elementIndex;
    batch.contourIndex = contourIndex;
    batch.pathIndex = pathIndex;
    batch.isAxis = isAxis;
    mesh.batches.push_back(batch);
    mesh.bounds.include(batch.bounds);
    if (stats != nullptr) {
        ++stats->emittedBatches;
    }
}

void appendAxes(SceneMesh& mesh, float requestedLength) {
    const float length = requestedLength > 0.0F ? requestedLength : 1.0F;
    const std::size_t firstIndex = mesh.indices.size();
    Rect bounds;
    const float thickness = std::max(length * 0.004F, 0.01F);
    const auto appendBar = [&mesh, &bounds, thickness](Vec3 start,
                                                       Vec3 end,
                                                       Vec3 side1,
                                                       Vec3 side2,
                                                       Color color) {
        side1 = side1 * thickness;
        side2 = side2 * thickness;
        const std::uint32_t base = static_cast<std::uint32_t>(mesh.vertices.size());
        const Vec3 corners[8] = {
            start - side1 - side2, start + side1 - side2,
            start + side1 + side2, start - side1 + side2,
            end - side1 - side2,   end + side1 - side2,
            end + side1 + side2,   end - side1 + side2,
        };
        for (Vec3 corner : corners) {
            mesh.vertices.push_back({corner, color});
            bounds.include(Vec2{corner.x, corner.y});
        }
        constexpr std::uint32_t faces[] = {
            0, 1, 2, 0, 2, 3, 4, 6, 5, 4, 7, 6,
            0, 4, 5, 0, 5, 1, 1, 5, 6, 1, 6, 2,
            2, 6, 7, 2, 7, 3, 3, 7, 4, 3, 4, 0,
        };
        for (std::uint32_t index : faces) {
            mesh.indices.push_back(base + index);
        }
    };
    appendBar({0.0F, 0.0F, 0.0F},
              {length, 0.0F, 0.0F},
              {0.0F, 1.0F, 0.0F},
              {0.0F, 0.0F, 1.0F},
              Color::rgba(239, 88, 88));
    appendBar({0.0F, 0.0F, 0.0F},
              {0.0F, length, 0.0F},
              {1.0F, 0.0F, 0.0F},
              {0.0F, 0.0F, 1.0F},
              Color::rgba(92, 205, 122));
    appendBar({0.0F, 0.0F, 0.0F},
              {0.0F, 0.0F, length},
              {1.0F, 0.0F, 0.0F},
              {0.0F, 1.0F, 0.0F},
              Color::rgba(89, 155, 255));
    DrawBatch axisBatch;
    axisBatch.firstIndex = static_cast<std::uint32_t>(firstIndex);
    axisBatch.indexCount =
        static_cast<std::uint32_t>(mesh.indices.size() - firstIndex);
    axisBatch.bounds = bounds;
    axisBatch.primitive = DrawPrimitive::Triangles;
    axisBatch.isAxis = true;
    mesh.batches.push_back(axisBatch);
}

void appendFilledContour(SceneMesh& mesh,
                         const Contour& contour,
                         Color color,
                         float depth,
                         Rect& batchBounds,
                         MeshBuildStats* stats) {
    std::vector<Vec2> polygon = contour.points;
    if (polygon.size() > 2 && nearlyEqual(polygon.front(), polygon.back())) {
        polygon.pop_back();
    }
    if (polygon.size() < 3) {
        if (stats != nullptr) {
            ++stats->skippedContours;
        }
        return;
    }

    float signedArea = 0.0F;
    for (std::size_t i = 0; i < polygon.size(); ++i) {
        signedArea += cross(polygon[i], polygon[(i + 1) % polygon.size()]);
    }
    if (std::abs(signedArea) <= kEpsilon) {
        if (stats != nullptr) {
            ++stats->skippedContours;
        }
        return;
    }

    const std::uint32_t base = static_cast<std::uint32_t>(mesh.vertices.size());
    for (Vec2 point : polygon) {
        mesh.vertices.push_back({{point.x, point.y, depth}, color});
        batchBounds.include(point);
    }

    std::vector<std::uint32_t> remaining(polygon.size());
    std::iota(remaining.begin(), remaining.end(), 0U);
    if (signedArea < 0.0F) {
        std::reverse(remaining.begin(), remaining.end());
    }

    std::size_t guard = remaining.size() * remaining.size();
    while (remaining.size() > 3 && guard-- > 0) {
        bool foundEar = false;
        for (std::size_t i = 0; i < remaining.size(); ++i) {
            const std::uint32_t previous =
                remaining[(i + remaining.size() - 1) % remaining.size()];
            const std::uint32_t current = remaining[i];
            const std::uint32_t next = remaining[(i + 1) % remaining.size()];
            const Vec2 a = polygon[previous];
            const Vec2 b = polygon[current];
            const Vec2 c = polygon[next];

            if (cross(b - a, c - b) <= kEpsilon) {
                continue;
            }

            bool containsPoint = false;
            for (std::uint32_t candidate : remaining) {
                if (candidate == previous || candidate == current || candidate == next) {
                    continue;
                }
                if (pointInTriangle(polygon[candidate], a, b, c)) {
                    containsPoint = true;
                    break;
                }
            }
            if (containsPoint) {
                continue;
            }

            appendTriangle(mesh, base + previous, base + current, base + next);
            remaining.erase(remaining.begin() + static_cast<std::ptrdiff_t>(i));
            foundEar = true;
            break;
        }

        if (!foundEar) {
            break;
        }
    }

    if (remaining.size() == 3) {
        appendTriangle(mesh,
                       base + remaining[0],
                       base + remaining[1],
                       base + remaining[2]);
    } else if (remaining.size() > 3) {
        // Degenerate/self-intersecting paths can stall an ear-clipping pass.
        // A fan keeps them visible and deterministic instead of dropping them.
        for (std::size_t i = 1; i + 1 < remaining.size(); ++i) {
            appendTriangle(mesh,
                           base + remaining[0],
                           base + remaining[i],
                           base + remaining[i + 1]);
        }
    }

    Color outlineColor = color;
    outlineColor.a = 255;
    float perimeter = 0.0F;
    std::size_t edgeCount = 0;
    for (std::size_t i = 0; i < polygon.size(); ++i) {
        const Vec2 a = polygon[i];
        const Vec2 b = polygon[(i + 1) % polygon.size()];
        const float edgeLength = core::length(b - a);
        if (edgeLength <= kEpsilon) {
            continue;
        }
        perimeter += edgeLength;
        ++edgeCount;
        const std::uint32_t outlineBase =
            static_cast<std::uint32_t>(mesh.vertices.size());
        const Vec3 lineDirection{b.x - a.x, b.y - a.y, 0.0F};
        mesh.vertices.push_back({{a.x, a.y, depth},
                                 outlineColor,
                                 {},
                                 0.0F,
                                 1.0F,
                                 lineDirection,
                                 1.0F,
                                 0.5F});
        mesh.vertices.push_back({{a.x, a.y, depth},
                                 outlineColor,
                                 {},
                                 0.0F,
                                 1.0F,
                                 lineDirection,
                                 -1.0F,
                                 0.5F});
        mesh.vertices.push_back({{b.x, b.y, depth},
                                 outlineColor,
                                 {},
                                 0.0F,
                                 1.0F,
                                 lineDirection,
                                 1.0F,
                                 0.5F});
        mesh.vertices.push_back({{b.x, b.y, depth},
                                 outlineColor,
                                 {},
                                 0.0F,
                                 1.0F,
                                 lineDirection,
                                 -1.0F,
                                 0.5F});
        appendTriangle(mesh, outlineBase, outlineBase + 1, outlineBase + 2);
        appendTriangle(mesh, outlineBase + 1, outlineBase + 3, outlineBase + 2);
    }

    constexpr float markerHalfSizePixels = 1.25F;
    constexpr Vec2 markerCorners[4] = {
        {-1.0F, -1.0F},
        {1.0F, -1.0F},
        {1.0F, 1.0F},
        {-1.0F, 1.0F},
    };
    for (Vec2 point : polygon) {
        const std::uint32_t markerBase = static_cast<std::uint32_t>(mesh.vertices.size());
        Color markerColor = color;
        markerColor.a = 255;
        for (Vec2 corner : markerCorners) {
            mesh.vertices.push_back(
                {{point.x, point.y, depth}, markerColor, corner, markerHalfSizePixels, 2.0F});
        }
        appendTriangle(mesh, markerBase, markerBase + 1, markerBase + 2);
        appendTriangle(mesh, markerBase, markerBase + 2, markerBase + 3);
    }

    // Sample the perimeter instead of marking every edge of a flattened curve.
    // Use the original contour, not the order normalized for triangulation.
    const std::size_t arrowCount = std::min<std::size_t>(edgeCount, 4);
    if (arrowCount == 0) {
        return;
    }
    const float spacing = perimeter / static_cast<float>(arrowCount);
    float edgeStart = 0.0F;
    std::size_t nextArrow = 0;
    for (std::size_t i = 0; i < polygon.size() && nextArrow < arrowCount; ++i) {
        const Vec2 a = polygon[i];
        const Vec2 edge = polygon[(i + 1) % polygon.size()] - a;
        const float edgeLength = core::length(edge);
        if (edgeLength <= kEpsilon) {
            continue;
        }
        const float edgeEnd = edgeStart + edgeLength;
        while (nextArrow < arrowCount) {
            const float distance = (static_cast<float>(nextArrow) + 0.5F) * spacing;
            if (distance >= edgeEnd) {
                break;
            }
            const float t = (distance - edgeStart) / edgeLength;
            appendDirectionArrow(mesh, a + edge * t, edge, depth, outlineColor);
            ++nextArrow;
        }
        edgeStart = edgeEnd;
    }
}

void appendSpatialTriangles(SceneMesh& mesh,
                            const SceneData& scene,
                            MeshBuildStats* stats,
                            const MeshBuildOptions& options) {
    if (scene.triangles.empty()) {
        return;
    }

    const Color fillColor = Color::rgba(220, 228, 238);
    const std::size_t fillFirstIndex = mesh.indices.size();
    Rect batchBounds;
    for (const SpatialTriangle& triangle : scene.triangles) {
        const std::uint32_t triangleBase =
            static_cast<std::uint32_t>(mesh.vertices.size());
        mesh.vertices.push_back({triangle.a, fillColor});
        mesh.vertices.push_back({triangle.b, fillColor});
        mesh.vertices.push_back({triangle.c, fillColor});
        appendTriangle(mesh, triangleBase, triangleBase + 1, triangleBase + 2);
        batchBounds.include(Vec2{triangle.a.x, triangle.a.y});
        batchBounds.include(Vec2{triangle.b.x, triangle.b.y});
        batchBounds.include(Vec2{triangle.c.x, triangle.c.y});
    }
    finishBatch(mesh,
                fillFirstIndex,
                batchBounds,
                false,
                stats,
                DrawPrimitive::Triangles,
                SvgElementType::Unknown,
                1.0F,
                options.layerIndex);

}

void appendMesh(SceneMesh& destination, const SceneMesh& source) {
    if (source.indices.empty()) {
        return;
    }

    const std::size_t vertexOffset = destination.vertices.size();
    const std::uint32_t indexOffset = static_cast<std::uint32_t>(destination.indices.size());
    destination.vertices.insert(
        destination.vertices.end(), source.vertices.begin(), source.vertices.end());
    destination.indices.reserve(destination.indices.size() + source.indices.size());
    for (std::uint32_t index : source.indices) {
        destination.indices.push_back(
            static_cast<std::uint32_t>(index + static_cast<std::uint32_t>(vertexOffset)));
    }
    for (DrawBatch batch : source.batches) {
        batch.firstIndex += indexOffset;
        destination.batches.push_back(batch);
    }
    destination.bounds.include(source.bounds);
    if (source.hasDepthRange()) {
        destination.minDepth = std::min(destination.minDepth, source.minDepth);
        destination.maxDepth = std::max(destination.maxDepth, source.maxDepth);
    }
}

}  // namespace

SceneMesh MeshBuilder::build(const SceneData& scene, MeshBuildStats* stats, Options options) {
    SceneMesh mesh;
    if (stats != nullptr) {
        *stats = {};
        stats->sourceShapes = scene.shapes.size();
        stats->sourceTriangles = scene.triangles.size();
    }

    for (std::size_t shapeIndex = 0; shapeIndex < scene.shapes.size(); ++shapeIndex) {
        const Shape& shape = scene.shapes[shapeIndex];
        if (shape.fill.enabled) {
            for (std::size_t contourIndex = 0; contourIndex < shape.contours.size();
                 ++contourIndex) {
                const std::size_t firstIndex = mesh.indices.size();
                Rect batchBounds;
                appendFilledContour(
                    mesh,
                    shape.contours[contourIndex],
                    shape.fill.color,
                    scene.depth,
                    batchBounds,
                    stats);
                finishBatch(mesh,
                            firstIndex,
                            batchBounds,
                            false,
                            stats,
                            DrawPrimitive::Triangles,
                            shape.type,
                            1.0F,
                            options.layerIndex,
                            false,
                            static_cast<std::uint32_t>(shapeIndex),
                            static_cast<std::uint32_t>(contourIndex),
                            static_cast<std::uint32_t>(shapeIndex));
            }
        }

    }

    appendSpatialTriangles(mesh, scene, stats, options);

    if (mesh.bounds.valid()) {
        mesh.bounds.include(scene.bounds);
    }
    if (!mesh.indices.empty()) {
        for (const Vertex& vertex : mesh.vertices) {
            mesh.minDepth = std::min(mesh.minDepth, vertex.position.z);
            mesh.maxDepth = std::max(mesh.maxDepth, vertex.position.z);
        }
    }
    if (options.includeAxes) {
        const float automaticLength =
            std::max({1.0F, scene.bounds.width() * 0.24F, scene.bounds.height() * 0.24F,
                      std::abs(scene.depth) * 0.45F});
        appendAxes(mesh, options.axesLength > 0.0F ? options.axesLength : automaticLength);
    }
    return mesh;
}

SceneMesh MeshBuilder::build(const std::vector<SceneData>& scenes,
                             MeshBuildStats* stats,
                             Options options) {
    SceneMesh combined;
    MeshBuildStats totals;
    Options layerOptions = options;
    layerOptions.includeAxes = false;
    for (std::size_t sceneIndex = 0; sceneIndex < scenes.size(); ++sceneIndex) {
        const SceneData& scene = scenes[sceneIndex];
        MeshBuildStats layerStats;
        layerOptions.layerIndex = static_cast<int>(sceneIndex);
        SceneMesh layer = build(scene, &layerStats, layerOptions);
        totals.sourceShapes += layerStats.sourceShapes;
        totals.sourceTriangles += layerStats.sourceTriangles;
        totals.skippedContours += layerStats.skippedContours;
        appendMesh(combined, layer);
    }
    if (options.includeAxes) {
        const float automaticLength =
            combined.hasDepthRange()
                ? std::max({1.0F, combined.bounds.width() * 0.24F,
                            combined.bounds.height() * 0.24F,
                            (combined.maxDepth - combined.minDepth) * 0.45F})
                : std::max({1.0F, combined.bounds.width() * 0.24F,
                            combined.bounds.height() * 0.24F});
        appendAxes(combined, options.axesLength > 0.0F ? options.axesLength : automaticLength);
    }
    totals.emittedBatches = combined.batches.size();
    if (stats != nullptr) {
        *stats = totals;
    }
    return combined;
}

}  // namespace viewer::core
