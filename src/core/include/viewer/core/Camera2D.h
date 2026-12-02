#pragma once

#include "viewer/core/Math.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace viewer::core {

class Camera2D {
public:
    void setViewport(float width, float height) {
        viewportWidth_ = std::max(width, 1.0F);
        viewportHeight_ = std::max(height, 1.0F);
    }

    void fit(const Rect& bounds, float padding = 0.08F) {
        if (!bounds.valid()) {
            center_ = {};
            zoom_ = 1.0F;
            return;
        }

        center_ = bounds.center();
        const float usableWidth = viewportWidth_ * std::max(0.05F, 1.0F - padding * 2.0F);
        const float usableHeight = viewportHeight_ * std::max(0.05F, 1.0F - padding * 2.0F);
        const float xScale = bounds.width() > 1.0e-5F ? usableWidth / bounds.width() : 1.0e6F;
        const float yScale = bounds.height() > 1.0e-5F ? usableHeight / bounds.height() : 1.0e6F;
        zoom_ = std::min(xScale, yScale);
        if (!std::isfinite(zoom_) || zoom_ <= 0.0F) {
            zoom_ = 1.0F;
        }
    }

    void panPixels(Vec2 deltaPixels) {
        center_.x -= deltaPixels.x / zoom_;
        center_.y -= deltaPixels.y / zoom_;
    }

    void zoomAtViewportCenter(float wheelDelta) {
        if (wheelDelta == 0.0F) {
            return;
        }
        zoom_ = std::clamp(zoom_ * std::pow(1.15F, wheelDelta), 1.0e-5F, 1.0e6F);
    }

    [[nodiscard]] Vec2 viewCenter() const { return center_; }
    [[nodiscard]] float zoom() const { return zoom_; }
    [[nodiscard]] float viewportWidth() const { return viewportWidth_; }
    [[nodiscard]] float viewportHeight() const { return viewportHeight_; }

    [[nodiscard]] Rect visibleBounds() const {
        const Vec2 halfSize{viewportWidth_ / (2.0F * zoom_), viewportHeight_ / (2.0F * zoom_)};
        return {center_ - halfSize, center_ + halfSize};
    }

    // Column-major projection suitable for glUniformMatrix4fv.
    [[nodiscard]] std::array<float, 16> projectionMatrix() const {
        const float sx = 2.0F * zoom_ / viewportWidth_;
        const float sy = -2.0F * zoom_ / viewportHeight_;
        return {
            sx,    0.0F, 0.0F, 0.0F,
            0.0F,  sy,   0.0F, 0.0F,
            0.0F,  0.0F, 1.0F, 0.0F,
            -center_.x * sx, -center_.y * sy, 0.0F, 1.0F,
        };
    }

private:
    Vec2 center_{};
    float zoom_ = 1.0F;
    float viewportWidth_ = 1.0F;
    float viewportHeight_ = 1.0F;
};

}  // namespace viewer::core
