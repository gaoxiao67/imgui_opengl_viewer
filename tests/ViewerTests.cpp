#include "ArkeProtocol.h"
#include "viewer/core/Camera2D.h"
#include "viewer/core/LayerMetadata.h"
#include "viewer/core/MeshBuilder.h"
#include "viewer/core/PathText.h"
#include "viewer/core/ViewCamera.h"
#include "viewer/platform/UserSettings.h"
#include "viewer/svg/SvgParser.h"
#include "viewer/txt/TriangleTextParser.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

namespace {

void check(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void testSvgParsingAndMeshBuilding() {
    const std::string svg = R"SVG(
        <svg xmlns="http://www.w3.org/2000/svg" width="200" height="120" viewBox="0 0 200 120">
          <g fill="#336699" stroke="#ffffff" stroke-width="2" transform="translate(10 5)">
            <rect x="0" y="0" width="40" height="30"/>
            <polyline points="0,0 20,20 40,0"/>
            <circle cx="80" cy="20" r="15"/>
            <path d="M 0 80 L 20 80 L 40 80" fill="black" stroke="none"/>
            <path d="M 20 50 C 40 10, 70 100, 100 50 L 120 70 Q 140 90, 160 60"/>
            <polygon points="10,100 40,70 70,100"/>
          </g>
        </svg>
    )SVG";

    viewer::svg::SvgParser parser;
    viewer::core::SceneData scene = parser.parseString(svg, "test.svg");
    check(scene.shapes.size() == 2,
          "Rect, polyline and circle should be excluded while parsing.");
    check(scene.shapes[0].type == viewer::core::SvgElementType::Path,
          "Path element type was not preserved.");
    check(scene.shapes[1].type == viewer::core::SvgElementType::Polygon,
          "Polygon element type was not preserved.");
    check(scene.bounds.valid(), "Scene bounds were not generated.");

    viewer::core::MeshBuildStats stats;
    viewer::core::SceneMesh mesh = viewer::core::MeshBuilder::build(scene, &stats);
    check(!mesh.vertices.empty(), "Mesh has no vertices.");
    check(!mesh.indices.empty(), "Mesh has no triangles.");
    for (const viewer::core::DrawBatch& batch : mesh.batches) {
        check(batch.primitive == viewer::core::DrawPrimitive::Triangles,
              "Only triangle batches should be emitted.");
        check(batch.indexCount % 3 == 0, "Triangle batch index count is invalid.");
    }
    check(mesh.batches.size() == 3,
          "Polygon outline and markers must stay inside their original fill batches.");
    const auto marker = std::find_if(
        mesh.vertices.begin(), mesh.vertices.end(), [](const viewer::core::Vertex& vertex) {
            return vertex.markerHalfSizePixels > 0.0F;
        });
    check(marker != mesh.vertices.end(),
          "Fill vertices did not generate merged point markers.");
    const auto outline = std::find_if(
        mesh.vertices.begin(), mesh.vertices.end(), [](const viewer::core::Vertex& vertex) {
            return vertex.emphasis > 0.0F && vertex.emphasis < 2.0F;
        });
    check(outline != mesh.vertices.end(),
          "Polygon outline geometry was not merged into the fill batch.");
    check(stats.sourceShapes == 2, "Mesh source shape count is wrong.");
    check(mesh.bounds.valid(), "Mesh bounds were not generated.");
}

void testOpenSvgStroke() {
    using namespace viewer::core;
    const SceneData scene = viewer::svg::SvgParser{}.parseString(R"SVG(
        <svg xmlns="http://www.w3.org/2000/svg">
          <path d="M 10 10 C 10 40, 50 40, 50 10" fill="none" stroke="black"/>
          <path d="M 0 0 L 10 0" stroke="black"/>
          <path d="M 0 0 L 10 0" fill="none" stroke="black" stroke-width="0"/>
        </svg>
    )SVG", "open.svg");
    check(scene.shapes.size() == 2, "Only visible strokes should produce shapes.");
    const SceneMesh mesh = MeshBuilder::build(scene, nullptr, {.includeAxes = false});
    check(mesh.batches.size() == 2, "Each visible stroke needs its own path batch.");
    for (std::size_t i = 0; i < mesh.batches.size(); ++i) {
        const DrawBatch& batch = mesh.batches[i];
        const Contour& contour = scene.shapes[i].contours.front();
        check(!contour.closed && batch.usesStroke && batch.pathIndex == i &&
                  batch.primitive == DrawPrimitive::Triangles &&
                  batch.indexCount == (contour.points.size() - 1) * 6,
              "Open strokes must use two triangles per segment without a closing edge.");
    }
    check(std::all_of(mesh.vertices.begin(), mesh.vertices.end(), [](const Vertex& vertex) {
              return vertex.lineHalfWidthPixels == 0.5F;
          }), "Stroke width must remain one screen pixel.");
}

void testPolygonDirectionArrows() {
    using namespace viewer::core;
    const SceneData scene = viewer::svg::SvgParser{}.parseString(R"SVG(
        <svg xmlns="http://www.w3.org/2000/svg">
          <path d="M 10 10 L 50 10 L 50 50 L 10 50 Z"/>
          <path d="M 10 10 L 10 50 L 50 50 L 50 10 Z"/>
        </svg>
    )SVG", "winding.svg");
    check(scene.shapes.size() == 2, "Both windings must survive SVG parsing.");
    const SceneMesh mesh = MeshBuilder::build(scene, nullptr, {.includeAxes = false});
    check(mesh.batches.size() == 2, "Direction arrows must not add draw batches.");

    for (std::size_t path = 0; path < mesh.batches.size(); ++path) {
        const DrawBatch& batch = mesh.batches[path];
        check(batch.pathIndex == path, "Arrows must stay in their parent path batch.");
        const auto& points = scene.shapes[path].contours.front().points;
        const float winding = cross(points[1] - points[0], points[2] - points[0]);
        check(path == 0 ? winding < 0.0F : winding > 0.0F,
              "Clockwise/counterclockwise SVG paths must match the +Z top view.");
        std::size_t arrowCount = 0;
        const std::size_t end = std::size_t{batch.firstIndex} + batch.indexCount;
        for (std::size_t index = batch.firstIndex; index < end; index += 3) {
            const Vertex& tip = mesh.vertices[mesh.indices[index]];
            const Vec2 direction{tip.lineDirection.x, tip.lineDirection.y};
            if (tip.markerHalfSizePixels <= 0.0F || length(direction) == 0.0F) {
                continue;
            }
            check(arrowCount < 4, "Arrow density must stay bounded per contour.");
            const Vec2 start = points[arrowCount];
            const Vec2 finish = points[(arrowCount + 1) % 4];
            const Vec2 center{tip.position.x, tip.position.y};
            check(length(direction - (finish - start)) < 1.0e-5F,
                  "Arrow must follow the original winding, including the closing edge.");
            check(length(center - (start + finish) * 0.5F) < 1.0e-5F,
                  "An equal-sided square should have one arrow at each edge midpoint.");
            const Vertex& left = mesh.vertices[mesh.indices[index + 1]];
            const Vertex& right = mesh.vertices[mesh.indices[index + 2]];
            check(tip.markerOffset.x > 0.0F && left.markerOffset.x < 0.0F &&
                      right.markerOffset.x < 0.0F && left.markerOffset.y > 0.0F &&
                      right.markerOffset.y < 0.0F,
                  "Arrowhead must point along its projected edge.");
            ++arrowCount;
        }
        check(arrowCount == 4, "Both square windings should emit four arrowheads.");
    }
}

void testSvgViewportToWorld() {
    using namespace viewer::core;
    const SceneData scene = viewer::svg::SvgParser{}.parseString(R"SVG(
        <svg width="200" height="100" viewBox="10 20 100 50" transform="translate(2 3)">
          <g transform="translate(4 6)">
            <path d="M 10 20 L 40 20 L 10 35 Z"/>
            <polygon points="10,20 40,20 10,35"/>
          </g>
        </svg>
    )SVG", "viewport.svg");
    check(scene.shapes.size() == 2, "Expected a path and a polygon.");
    constexpr Vec2 expected[] = {{12.0F, -18.0F}, {72.0F, -18.0F}, {12.0F, -48.0F}};
    for (const Shape& shape : scene.shapes) {
        const auto& points = shape.contours.front().points;
        check(points.size() >= 3, "The contour lost a vertex.");
        for (std::size_t i = 0; i < 3; ++i) {
            check(length(points[i] - expected[i]) < 1.0e-5F,
                  "Flip SVG Y once after the SVG viewport and element transforms.");
        }
    }
    check(length(scene.bounds.min - Vec2{12.0F, -48.0F}) < 1.0e-5F &&
              length(scene.bounds.max - Vec2{72.0F, -18.0F}) < 1.0e-5F,
          "Scene bounds must use the reflected world coordinates.");
}

void testViewBoxAndArc() {
    const std::string svg = R"SVG(
        <svg xmlns="http://www.w3.org/2000/svg" width="300" height="300" viewBox="100 50 100 100">
          <path d="M 120 100 A 30 30 0 0 1 180 100" fill="black"/>
        </svg>
    )SVG";
    viewer::svg::SvgParser parser({0.1F, 12});
    viewer::core::SceneData scene = parser.parseString(svg, "arc.svg");
    check(scene.shapes.size() == 1, "Arc path was not parsed.");
    check(!scene.shapes.front().contours.empty() &&
              scene.shapes.front().contours.front().points.size() > 4,
          "Arc was not flattened.");
    check(scene.bounds.min.x >= 50.0F && scene.bounds.max.x <= 250.0F,
          "ViewBox transform produced unexpected coordinates.");
}

void testCameraFitting() {
    viewer::core::Camera2D camera;
    camera.setViewport(800.0F, 600.0F);
    camera.fit({{0.0F, 0.0F}, {400.0F, 200.0F}});
    check(camera.zoom() > 1.0F, "Camera did not fit the scene.");
    const viewer::core::Rect visible = camera.visibleBounds();
    check(visible.intersects({{0.0F, 0.0F}, {400.0F, 200.0F}}),
          "Camera visible bounds do not include the scene.");
}

void testDepthMetadataAndLayerStack() {
    const auto depth =
        viewer::core::depthFromFilename("D:/layers/layer_128-depth-60.20.svg");
    check(depth.has_value() && std::abs(*depth - 60.20F) < 1.0e-5F,
          "Depth value was not read from the SVG file name.");
    check(!viewer::core::depthFromFilename("example.svg").has_value(),
          "A file without depth metadata returned a depth.");

    viewer::svg::SvgParser parser;
    viewer::core::SceneData lower = parser.parseString(
        R"(<svg width="100" height="100"><polygon points="5,5 95,5 50,95" fill="red"/></svg>)");
    viewer::core::SceneData upper = parser.parseString(
        R"(<svg width="100" height="100"><path d="M 5 5 L 95 5 L 50 95 Z" fill="blue"/></svg>)");
    lower.depth = 0.0F;
    lower.depthFromFilename = true;
    upper.depth = 60.20F;
    upper.depthFromFilename = true;

    viewer::core::MeshBuildStats stats;
    viewer::core::SceneMesh mesh =
        viewer::core::MeshBuilder::build({lower, upper}, &stats);
    check(stats.sourceShapes == 2, "Combined scene shape count is wrong.");
    check(mesh.hasDepthRange(), "Combined scene has no depth range.");
    check(std::abs(mesh.minDepth - 0.0F) < 1.0e-5F, "Minimum layer depth is wrong.");
    check(std::abs(mesh.maxDepth - 60.20F) < 1.0e-5F, "Maximum layer depth is wrong.");
    bool foundFirstLayerBatch = false;
    bool foundSecondLayerBatch = false;
    for (const viewer::core::DrawBatch& batch : mesh.batches) {
        foundFirstLayerBatch = foundFirstLayerBatch || batch.layerIndex == 0;
        foundSecondLayerBatch = foundSecondLayerBatch || batch.layerIndex == 1;
    }
    check(foundFirstLayerBatch && foundSecondLayerBatch,
          "Draw batches are not associated with their source SVG files.");

    bool foundUpperLayer = false;
    for (const viewer::core::Vertex& vertex : mesh.vertices) {
        foundUpperLayer = foundUpperLayer || std::abs(vertex.position.z - 60.20F) < 1.0e-5F;
    }
    check(foundUpperLayer, "Layer height was not written to mesh vertices.");

    const auto axisBatch = std::find_if(
        mesh.batches.begin(), mesh.batches.end(), [](const viewer::core::DrawBatch& batch) {
            return batch.isAxis;
        });
    check(axisBatch != mesh.batches.end(), "3D coordinate axes were not generated.");
    check(axisBatch->primitive == viewer::core::DrawPrimitive::Triangles,
          "Coordinate axes must be rendered as triangle geometry.");
    check(axisBatch->indexCount % 3 == 0,
          "Coordinate axis index count must contain whole triangles.");
}

void testViewModeCamera() {
    viewer::core::ViewCamera camera;
    camera.setViewport(800.0F, 600.0F);
    camera.fit({{0.0F, 0.0F}, {400.0F, 200.0F}}, 0.0F, 60.2F);
    check(!camera.is3D(), "Camera did not start in 2D mode.");
    const viewer::core::Vec2 centerPosition = camera.screenToWorld2D({400.0F, 300.0F});
    check(std::abs(centerPosition.x - 200.0F) < 1.0e-3F &&
              std::abs(centerPosition.y - 100.0F) < 1.0e-3F,
          "2D mouse-to-world conversion is incorrect.");
    const viewer::core::Vec2 topLeftPosition = camera.screenToWorld2D({0.0F, 0.0F});
    check(topLeftPosition.y > centerPosition.y,
          "2D projection should use positive Y upward.");
    const viewer::core::Mat4 orthographic = camera.viewProjectionMatrix();
    check(orthographic.values[2] == 0.0F && orthographic.values[5] > 0.0F,
          "2D projection must flatten Z and preserve positive Y upward.");

    camera.toggleMode();
    check(camera.is3D(), "Camera did not switch to 3D mode.");
    camera.orbitPixels({40.0F, -20.0F});
    camera.panPixels({8.0F, 4.0F});
    camera.zoomWheel(1.0F);
    const viewer::core::Mat4 matrix = camera.viewProjectionMatrix();
    for (float value : matrix.values) {
        check(std::isfinite(value), "3D camera produced a non-finite matrix.");
    }
}

void testBundledLayerSamples() {
    const std::filesystem::path layerDirectory(VIEWER_ASSET_DIR);
    const std::vector<std::filesystem::path> paths = {
        layerDirectory / "samples/layers/layer_001-depth-0.00.svg",
        layerDirectory / "samples/layers/layer_002-depth-30.00.svg",
        layerDirectory / "samples/layers/layer_003-depth-60.20.svg",
    };
    viewer::svg::SvgParser parser;
    std::vector<viewer::core::SceneData> scenes;
    for (const auto& path : paths) {
        viewer::core::SceneData scene = parser.parseFile(path);
        check(scene.depthFromFilename, "Bundled layer height metadata was not detected.");
        scenes.push_back(std::move(scene));
    }
    check(std::abs(scenes[1].depth - 30.0F) < 1.0e-5F, "Second sample depth is wrong.");
    check(std::abs(scenes[2].depth - 60.2F) < 1.0e-5F, "Third sample depth is wrong.");
    viewer::core::SceneMesh mesh = viewer::core::MeshBuilder::build(scenes);
    check(mesh.hasDepthRange() && mesh.maxDepth <= 60.2F,
          "Bundled filled layers have an invalid combined height range.");
}

void testPersistentLastDirectory() {
    viewer::platform::UserSettingsStore store;
    const std::filesystem::path expected =
        std::filesystem::path(std::getenv("APPDATA")) / u8"图层目录";
    store.save({expected});
    const viewer::platform::UserSettings loaded = store.load();
    check(loaded.lastSvgDirectory == expected,
          "Last SVG directory was not persisted and restored.");
}

void testArkeSelection() {
    using viewer::platform::detail::parseArkeSelection;
    const auto paths = parseArkeSelection(R"JSON({
      "v":1,"windows":[
        {"active":false,"tabs":[{"active":true,"panes":[{"active":true,"selection":["/old.svg"]}]}]},
        {"active":true,"tabs":[
          {"active":false,"panes":[{"active":true,"selection":["/inactive.svg"]}]},
          {"active":true,"panes":[
            {"active":false,"selection":["/other.svg"]},
            {"active":true,"selection":[
              "D:/\u56fe\u5c42/a.SVG","D:/\u56fe\u5c42/b.txt",
              "/ignored.jpg","relative.svg","sftp://host/remote.svg"
            ]}
          ]}
        ]}
      ]
    })JSON");
#if defined(_WIN32)
    check(paths.size() == 2 && paths[0] == std::filesystem::path(u8"D:/图层/a.SVG") &&
              paths[1] == std::filesystem::path(u8"D:/图层/b.txt"),
          "Only supported files in Arke's active pane should be imported, in selection order.");
#else
    check(paths.empty(), "Foreign or remote paths must not be accepted as local files.");
#endif
    check(parseArkeSelection(R"({"v":1,"windows":[]})").empty(),
          "No Arke windows should produce an empty selection.");
}

void testUnicodeSceneFiles() {
    const auto testDirectory = std::filesystem::path(std::getenv("APPDATA")) / u8"导入测试";
    std::filesystem::create_directories(testDirectory);
    const auto svgPath = testDirectory / u8"轮廓-depth-12.5.svg";
    const auto txtPath = testDirectory / u8"三角形.txt";
    {
        std::ofstream svg(svgPath);
        svg << R"(<svg><path d="M 0 0 L 10 0 L 0 10 Z"/></svg>)";
        std::ofstream txt(txtPath);
        txt << "0 0 1 10 0 2 0 10 3\n";
    }
    const auto svg = viewer::svg::SvgParser{}.parseFile(svgPath);
    check(svg.shapes.size() == 1 && svg.depth == 12.5F &&
              viewer::core::pathFromUtf8(svg.source) == svgPath,
          "SVG Unicode paths and filename depth must survive import.");
    const auto txt = viewer::txt::TriangleTextParser{}.parseFile(txtPath);
    check(txt.triangles.size() == 1 && viewer::core::pathFromUtf8(txt.source) == txtPath,
          "TXT Unicode paths must survive import.");
}

void testTriangleTextParsing() {
    viewer::txt::TriangleTextParser parser;
    viewer::core::SceneData scene = parser.parseString(
        "# triangle mesh\n"
        "0 0 5 10 0 15 0 10 20\n"
        "10 0 15 10 10 30 0 10 20\n",
        "mesh.txt");
    check(scene.sourceType == viewer::core::SceneSourceType::TriangleText,
          "Triangle TXT source type is wrong.");
    check(scene.triangles.size() == 2, "Triangle TXT line count is wrong.");
    check(std::abs(scene.minZ - 5.0F) < 1.0e-5F &&
              std::abs(scene.maxZ - 30.0F) < 1.0e-5F,
          "Triangle TXT Z range is wrong.");

    viewer::core::MeshBuildStats stats;
    viewer::core::SceneMesh mesh = viewer::core::MeshBuilder::build(scene, &stats);
    check(stats.sourceTriangles == 2, "Triangle mesh source count is wrong.");
    const auto triangleBatch = std::find_if(
        mesh.batches.begin(), mesh.batches.end(), [](const viewer::core::DrawBatch& batch) {
            return batch.primitive == viewer::core::DrawPrimitive::Triangles;
        });
    check(triangleBatch != mesh.batches.end(), "Triangle TXT did not generate triangles.");
    check(std::abs(mesh.minDepth - 5.0F) < 1.0e-5F &&
              std::abs(mesh.maxDepth - 30.0F) < 1.0e-5F,
          "Triangle mesh Z range is wrong.");
}

}  // namespace

int main() {
    try {
        testSvgParsingAndMeshBuilding();
        testOpenSvgStroke();
        testPolygonDirectionArrows();
        testSvgViewportToWorld();
        testViewBoxAndArc();
        testCameraFitting();
        testDepthMetadataAndLayerStack();
        testViewModeCamera();
        testBundledLayerSamples();
        testPersistentLastDirectory();
        testArkeSelection();
        testUnicodeSceneFiles();
        testTriangleTextParsing();
        std::cout << "All viewer tests passed.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Test failure: " << error.what() << '\n';
        return 1;
    }
}
