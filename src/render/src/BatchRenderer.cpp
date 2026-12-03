#include "viewer/render/BatchRenderer.h"

#include <GL/glew.h>

#include <algorithm>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace viewer::render {
namespace {

[[nodiscard]] std::string readTextFile(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        throw std::runtime_error("Unable to open shader: " + path.string());
    }
    std::ostringstream contents;
    contents << stream.rdbuf();
    return contents.str();
}

[[nodiscard]] std::uint32_t compileShader(std::uint32_t type,
                                          const std::string& source,
                                          const std::string& label) {
    const std::uint32_t shader = glCreateShader(type);
    const char* sourcePointer = source.c_str();
    glShaderSource(shader, 1, &sourcePointer, nullptr);
    glCompileShader(shader);

    int success = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (success == GL_FALSE) {
        int logLength = 0;
        glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &logLength);
        std::string log(static_cast<std::size_t>(std::max(logLength, 1)), '\0');
        glGetShaderInfoLog(shader, logLength, nullptr, log.data());
        glDeleteShader(shader);
        throw std::runtime_error("Shader compilation failed (" + label + "): " + log);
    }
    return shader;
}

[[nodiscard]] std::uint32_t createProgram(const std::filesystem::path& shaderDirectory) {
    const std::uint32_t vertex =
        compileShader(GL_VERTEX_SHADER,
                      readTextFile(shaderDirectory / "batch2d.vert"),
                      "batch2d.vert");
    const std::uint32_t fragment =
        compileShader(GL_FRAGMENT_SHADER,
                      readTextFile(shaderDirectory / "batch2d.frag"),
                      "batch2d.frag");
    const std::uint32_t program = glCreateProgram();
    glAttachShader(program, vertex);
    glAttachShader(program, fragment);
    glLinkProgram(program);
    glDeleteShader(vertex);
    glDeleteShader(fragment);

    int success = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &success);
    if (success == GL_FALSE) {
        int logLength = 0;
        glGetProgramiv(program, GL_INFO_LOG_LENGTH, &logLength);
        std::string log(static_cast<std::size_t>(std::max(logLength, 1)), '\0');
        glGetProgramInfoLog(program, logLength, nullptr, log.data());
        glDeleteProgram(program);
        throw std::runtime_error("Shader link failed: " + log);
    }
    return program;
}

}  // namespace

BatchRenderer::~BatchRenderer() {
    shutdown();
}

void BatchRenderer::initialize(const std::filesystem::path& shaderDirectory) {
    shutdown();
    program_ = createProgram(shaderDirectory);
    projectionLocation_ = glGetUniformLocation(program_, "uViewProjection");
    colorOverrideLocation_ = glGetUniformLocation(program_, "uColorOverride");
    useColorOverrideLocation_ = glGetUniformLocation(program_, "uUseColorOverride");
    flattenDepthLocation_ = glGetUniformLocation(program_, "uFlattenDepth");
    viewportSizeLocation_ = glGetUniformLocation(program_, "uViewportPixels");

    glGenVertexArrays(1, &vertexArray_);
    glGenBuffers(1, &vertexBuffer_);
    glGenBuffers(1, &indexBuffer_);
    glBindVertexArray(vertexArray_);
    glBindBuffer(GL_ARRAY_BUFFER, vertexBuffer_);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indexBuffer_);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0,
                          3,
                          GL_FLOAT,
                          GL_FALSE,
                          static_cast<int>(sizeof(core::Vertex)),
                          reinterpret_cast<const void*>(offsetof(core::Vertex, position)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1,
                          4,
                          GL_UNSIGNED_BYTE,
                          GL_TRUE,
                          static_cast<int>(sizeof(core::Vertex)),
                          reinterpret_cast<const void*>(offsetof(core::Vertex, color)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2,
                          2,
                          GL_FLOAT,
                          GL_FALSE,
                          static_cast<int>(sizeof(core::Vertex)),
                          reinterpret_cast<const void*>(offsetof(core::Vertex, markerOffset)));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3,
                          1,
                          GL_FLOAT,
                          GL_FALSE,
                          static_cast<int>(sizeof(core::Vertex)),
                          reinterpret_cast<const void*>(
                              offsetof(core::Vertex, markerHalfSizePixels)));
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4,
                          1,
                          GL_FLOAT,
                          GL_FALSE,
                          static_cast<int>(sizeof(core::Vertex)),
                          reinterpret_cast<const void*>(offsetof(core::Vertex, emphasis)));
    glEnableVertexAttribArray(5);
    glVertexAttribPointer(5,
                          3,
                          GL_FLOAT,
                          GL_FALSE,
                          static_cast<int>(sizeof(core::Vertex)),
                          reinterpret_cast<const void*>(offsetof(core::Vertex, lineDirection)));
    glEnableVertexAttribArray(6);
    glVertexAttribPointer(6,
                          1,
                          GL_FLOAT,
                          GL_FALSE,
                          static_cast<int>(sizeof(core::Vertex)),
                          reinterpret_cast<const void*>(offsetof(core::Vertex, lineSide)));
    glEnableVertexAttribArray(7);
    glVertexAttribPointer(7,
                          1,
                          GL_FLOAT,
                          GL_FALSE,
                          static_cast<int>(sizeof(core::Vertex)),
                          reinterpret_cast<const void*>(
                              offsetof(core::Vertex, lineHalfWidthPixels)));

    glBindVertexArray(0);
}

void BatchRenderer::shutdown() {
    if (indexBuffer_ != 0) {
        glDeleteBuffers(1, &indexBuffer_);
    }
    if (vertexBuffer_ != 0) {
        glDeleteBuffers(1, &vertexBuffer_);
    }
    if (vertexArray_ != 0) {
        glDeleteVertexArrays(1, &vertexArray_);
    }
    if (program_ != 0) {
        glDeleteProgram(program_);
    }
    program_ = 0;
    vertexArray_ = 0;
    vertexBuffer_ = 0;
    indexBuffer_ = 0;
    projectionLocation_ = -1;
    colorOverrideLocation_ = -1;
    useColorOverrideLocation_ = -1;
    flattenDepthLocation_ = -1;
    viewportSizeLocation_ = -1;
    indexCount_ = 0;
    batchCount_ = 0;
    batches_.clear();
}

void BatchRenderer::upload(const core::SceneMesh& mesh) {
    batches_ = mesh.batches;
    batchCount_ = batches_.size();
    indexCount_ = mesh.indices.size();

    glBindVertexArray(vertexArray_);
    glBindBuffer(GL_ARRAY_BUFFER, vertexBuffer_);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(mesh.vertices.size() * sizeof(core::Vertex)),
                 mesh.vertices.empty() ? nullptr : mesh.vertices.data(),
                 GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indexBuffer_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(mesh.indices.size() * sizeof(std::uint32_t)),
                 mesh.indices.empty() ? nullptr : mesh.indices.data(),
                 GL_STATIC_DRAW);
    glBindVertexArray(0);
}

RenderStats BatchRenderer::draw(const core::ViewCamera& camera,
                                int viewportX,
                                int viewportY,
                                int viewportWidth,
                                int viewportHeight,
                                core::Color clearColor,
                                std::span<const core::LayerAppearance> layerAppearances) {
    RenderStats stats;
    stats.totalBatches = batchCount_;

    glEnable(GL_SCISSOR_TEST);
    glScissor(viewportX, viewportY, viewportWidth, viewportHeight);
    glViewport(viewportX, viewportY, viewportWidth, viewportHeight);
    if (camera.is3D()) {
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
    } else {
        glDisable(GL_DEPTH_TEST);
    }
    glDisable(GL_CULL_FACE);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glClearColor(static_cast<float>(clearColor.r) / 255.0F,
                 static_cast<float>(clearColor.g) / 255.0F,
                 static_cast<float>(clearColor.b) / 255.0F,
                 static_cast<float>(clearColor.a) / 255.0F);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    if (indexCount_ == 0 || program_ == 0) {
        glDepthMask(GL_TRUE);
        glDisable(GL_SCISSOR_TEST);
        return stats;
    }

    const core::Mat4 projection = camera.viewProjectionMatrix();
    glUseProgram(program_);
    glUniformMatrix4fv(projectionLocation_, 1, GL_FALSE, projection.values.data());
    glUniform1i(flattenDepthLocation_, camera.is3D() ? 0 : 1);
    glUniform2f(viewportSizeLocation_,
                static_cast<float>(viewportWidth),
                static_cast<float>(viewportHeight));
    glBindVertexArray(vertexArray_);

    const core::Rect visible = camera.visibleBounds();
    for (const core::DrawBatch& batch : batches_) {
        const core::LayerAppearance* layerAppearance = nullptr;
        if (batch.layerIndex >= 0 &&
            static_cast<std::size_t>(batch.layerIndex) < layerAppearances.size()) {
            layerAppearance = &layerAppearances[static_cast<std::size_t>(batch.layerIndex)];
            if (!layerAppearance->visible) {
                continue;
            }
            if (batch.pathIndex < layerAppearance->pathVisibility.size() &&
                !layerAppearance->pathVisibility[batch.pathIndex]) {
                continue;
            }
        }
        if (batch.isAxis && !camera.is3D()) {
            continue;
        }
        if (camera.is3D()
                ? batch.indexCount == 0
                : (!batch.bounds.intersects(visible) || batch.indexCount == 0)) {
            continue;
        }

        if (batch.isAxis) {
            glDisable(GL_DEPTH_TEST);
        }

        const bool transparentFill =
            camera.is3D() && batch.primitive == core::DrawPrimitive::Triangles &&
            layerAppearance != nullptr && !batch.usesStroke;
        glDepthMask(transparentFill ? GL_FALSE : GL_TRUE);
        if (camera.is3D() && layerAppearance != nullptr) {
            const float depthBias =
                -1.0F - static_cast<float>(std::max(batch.layerIndex, 0));
            if (batch.primitive == core::DrawPrimitive::Triangles) {
                glEnable(GL_POLYGON_OFFSET_FILL);
                glPolygonOffset(-1.0F, depthBias);
            } else {
                glDisable(GL_POLYGON_OFFSET_FILL);
            }
        } else {
            glDisable(GL_POLYGON_OFFSET_FILL);
        }
        const bool overrideColor =
            layerAppearance != nullptr &&
            (batch.usesStroke ? layerAppearance->overrideStroke
                              : true);
        const core::Color overrideValue =
            batch.usesStroke ? (layerAppearance != nullptr ? layerAppearance->strokeColor
                                                           : core::Color::rgba(0, 0, 0))
                             : (layerAppearance != nullptr ? layerAppearance->fillColor
                                                           : core::Color::rgba(0, 0, 0));
        core::Color renderedColor = overrideValue;
        if (overrideColor) {
            std::uint32_t hash =
                static_cast<std::uint32_t>(std::max(batch.layerIndex, 0)) * 73856093U;
            hash ^= batch.elementIndex * 19349663U;
            hash ^= batch.contourIndex * 83492791U;
            const float variation = static_cast<float>(hash % 1000U) / 999.0F;
            const float brightness = 0.72F + variation * 0.38F;
            const auto shade = [brightness](std::uint8_t channel) {
                return static_cast<std::uint8_t>(
                    std::clamp(static_cast<float>(channel) * brightness, 0.0F, 255.0F));
            };
            renderedColor.r = shade(renderedColor.r);
            renderedColor.g = shade(renderedColor.g);
            renderedColor.b = shade(renderedColor.b);
            if (!batch.usesStroke) {
                renderedColor.a = static_cast<std::uint8_t>(48.0F + variation * 112.0F);
            }
        }
        glUniform1i(useColorOverrideLocation_, overrideColor ? 1 : 0);
        glUniform4f(colorOverrideLocation_,
                    static_cast<float>(renderedColor.r) / 255.0F,
                    static_cast<float>(renderedColor.g) / 255.0F,
                    static_cast<float>(renderedColor.b) / 255.0F,
                    static_cast<float>(renderedColor.a) / 255.0F);
        glDrawElements(GL_TRIANGLES,
                       static_cast<GLsizei>(batch.indexCount),
                       GL_UNSIGNED_INT,
                       reinterpret_cast<const void*>(
                           static_cast<std::uintptr_t>(batch.firstIndex) *
                           sizeof(std::uint32_t)));
        if (batch.isAxis) {
            glEnable(GL_DEPTH_TEST);
        }
        glDepthMask(GL_TRUE);
        glDisable(GL_POLYGON_OFFSET_FILL);
        ++stats.visibleBatches;
        ++stats.drawCalls;
    }

    glBindVertexArray(0);
    glUseProgram(0);
    glDisable(GL_SCISSOR_TEST);
    return stats;
}

bool BatchRenderer::hasGeometry() const {
    return indexCount_ > 0;
}

}  // namespace viewer::render
