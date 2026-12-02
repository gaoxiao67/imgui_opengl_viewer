#pragma once

#include "viewer/core/Math.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace viewer::core {

enum class ViewMode {
    Orthographic2D,
    Perspective3D,
};

class ViewCamera {
public:
    void setViewport(float width, float height) {
        viewportWidth_ = std::max(width, 1.0F);
        viewportHeight_ = std::max(height, 1.0F);
        if (pendingFit_) {
            applyFit();
        }
    }

    void fit(const Rect& bounds, float minDepth = 0.0F, float maxDepth = 0.0F) {
        if (!bounds.valid()) {
            bounds_.min = {0.0F, 0.0F};
            bounds_.max = {1.0F, 1.0F};
        } else {
            bounds_ = bounds;
        }
        minDepth_ = std::min(minDepth, maxDepth);
        maxDepth_ = std::max(minDepth, maxDepth);
        pendingFit_ = true;
        applyFit();
    }

    void setMode(ViewMode mode) {
        mode_ = mode;
        if (pendingFit_) {
            applyFit();
        }
    }

    void toggleMode() {
        setMode(mode_ == ViewMode::Orthographic2D ? ViewMode::Perspective3D
                                                  : ViewMode::Orthographic2D);
    }

    [[nodiscard]] ViewMode mode() const { return mode_; }
    [[nodiscard]] bool is3D() const { return mode_ == ViewMode::Perspective3D; }
    [[nodiscard]] float zoomFactor() const {
        return mode_ == ViewMode::Orthographic2D ? orthoZoom_ : distance_;
    }

    void panPixels(Vec2 deltaPixels) {
        if (!is3D()) {
            center_.x -= deltaPixels.x / orthoZoom_;
            center_.y += deltaPixels.y / orthoZoom_;
            return;
        }

        const Basis basis = cameraBasis();
        const float unitsPerPixel =
            2.0F * distance_ * std::tan(fovYRadians_ * 0.5F) / viewportHeight_;
        center_ += basis.right * (-deltaPixels.x * unitsPerPixel);
        center_ += basis.up * (deltaPixels.y * unitsPerPixel);
    }

    void orbitPixels(Vec2 deltaPixels) {
        yaw_ -= deltaPixels.x * 0.008F;
        const float minPitch = 5.0F * std::numbers::pi_v<float> / 180.0F;
        const float maxPitch = 85.0F * std::numbers::pi_v<float> / 180.0F;
        pitch_ = std::clamp(pitch_ + deltaPixels.y * 0.008F, minPitch, maxPitch);
    }

    void zoomWheel(float wheelDelta) {
        if (wheelDelta == 0.0F) {
            return;
        }
        if (is3D()) {
            distance_ =
                std::clamp(distance_ * std::pow(0.86F, wheelDelta), radius_ * 0.05F, radius_ * 50.0F);
        } else {
            orthoZoom_ =
                std::clamp(orthoZoom_ * std::pow(1.15F, wheelDelta), 1.0e-5F, 1.0e7F);
        }
    }

    [[nodiscard]] Vec2 viewCenter() const { return {center_.x, center_.y}; }
    [[nodiscard]] float viewDepth() const { return center_.z; }
    [[nodiscard]] float viewportWidth() const { return viewportWidth_; }
    [[nodiscard]] float viewportHeight() const { return viewportHeight_; }

    [[nodiscard]] Rect visibleBounds() const {
        if (is3D()) {
            return bounds_.expanded(std::max(bounds_.width(), bounds_.height()) * 2.0F + radius_);
        }
        const Vec2 halfSize{viewportWidth_ / (2.0F * orthoZoom_),
                            viewportHeight_ / (2.0F * orthoZoom_)};
        return {{center_.x - halfSize.x, center_.y - halfSize.y},
                {center_.x + halfSize.x, center_.y + halfSize.y}};
    }

    [[nodiscard]] Vec2 screenToWorld2D(Vec2 topLeftPixels) const {
        const float x =
            center_.x + (topLeftPixels.x / viewportWidth_ - 0.5F) * viewportWidth_ / orthoZoom_;
        const float y =
            center_.y - (topLeftPixels.y / viewportHeight_ - 0.5F) * viewportHeight_ / orthoZoom_;
        return {x, y};
    }

    [[nodiscard]] Mat4 viewProjectionMatrix() const {
        if (!is3D()) {
            return orthographicMatrix();
        }
        return perspectiveMatrix() * lookAtMatrix();
    }

private:
    struct Basis {
        Vec3 right;
        Vec3 up;
        Vec3 forward;
        Vec3 eye;
    };

    void applyFit() {
        if (viewportWidth_ <= 1.0F || viewportHeight_ <= 1.0F) {
            pendingFit_ = true;
            return;
        }

        center_ = {bounds_.center().x, bounds_.center().y, (minDepth_ + maxDepth_) * 0.5F};
        const float usableWidth = viewportWidth_ * 0.84F;
        const float usableHeight = viewportHeight_ * 0.84F;
        const float xScale =
            bounds_.width() > 1.0e-5F ? usableWidth / bounds_.width() : 1.0e6F;
        const float yScale =
            bounds_.height() > 1.0e-5F ? usableHeight / bounds_.height() : 1.0e6F;
        orthoZoom_ = std::min(xScale, yScale);
        if (!std::isfinite(orthoZoom_) || orthoZoom_ <= 0.0F) {
            orthoZoom_ = 1.0F;
        }

        radius_ = std::max({0.5F, bounds_.width() * 0.5F, bounds_.height() * 0.5F,
                            (maxDepth_ - minDepth_) * 0.5F});
        distance_ = radius_ * 1.45F / std::tan(fovYRadians_ * 0.5F);
        distance_ = std::max(distance_, 0.01F);
        pendingFit_ = false;
    }

    [[nodiscard]] Basis cameraBasis() const {
        const Vec3 target = center_;
        const Vec3 orbitOffset{
            std::cos(pitch_) * std::cos(yaw_),
            std::cos(pitch_) * std::sin(yaw_),
            std::sin(pitch_),
        };
        const Vec3 eye = target + orbitOffset * distance_;
        const Vec3 forward = normalized(target - eye);
        Vec3 right = normalized(cross(forward, {0.0F, 0.0F, 1.0F}));
        if (length(right) < 1.0e-5F) {
            right = {1.0F, 0.0F, 0.0F};
        }
        const Vec3 up = normalized(cross(right, forward));
        return {right, up, forward, eye};
    }

    [[nodiscard]] Mat4 orthographicMatrix() const {
        const float sx = 2.0F * orthoZoom_ / viewportWidth_;
        const float sy = 2.0F * orthoZoom_ / viewportHeight_;
        return {{sx, 0.0F, 0.0F, 0.0F,
                 0.0F, sy, 0.0F, 0.0F,
                 0.0F, 0.0F, 0.0F, 0.0F,
                 -center_.x * sx, -center_.y * sy, 0.0F, 1.0F}};
    }

    [[nodiscard]] Mat4 lookAtMatrix() const {
        const Basis camera = cameraBasis();
        return {{camera.right.x, camera.up.x, -camera.forward.x, 0.0F,
                 camera.right.y, camera.up.y, -camera.forward.y, 0.0F,
                 camera.right.z, camera.up.z, -camera.forward.z, 0.0F,
                 -dot(camera.right, camera.eye),
                 -dot(camera.up, camera.eye),
                 dot(camera.forward, camera.eye),
                 1.0F}};
    }

    [[nodiscard]] Mat4 perspectiveMatrix() const {
        // Keep the near/far range tight around the viewed scene. A very small
        // near plane destroys most depth precision when layers are close.
        const float nearPlane =
            std::max({distance_ - radius_ * 3.0F, radius_ * 0.005F, 0.001F});
        const float farPlane =
            std::max(distance_ + radius_ * 4.0F, nearPlane + radius_ * 8.0F);
        const float aspect = viewportWidth_ / viewportHeight_;
        const float f = 1.0F / std::tan(fovYRadians_ * 0.5F);
        return {{f / aspect, 0.0F, 0.0F, 0.0F,
                 0.0F, f, 0.0F, 0.0F,
                 0.0F, 0.0F, (farPlane + nearPlane) / (nearPlane - farPlane), -1.0F,
                 0.0F, 0.0F, (2.0F * farPlane * nearPlane) / (nearPlane - farPlane), 0.0F}};
    }

    ViewMode mode_ = ViewMode::Orthographic2D;
    Rect bounds_{{0.0F, 0.0F}, {1.0F, 1.0F}};
    Vec3 center_{};
    float minDepth_ = 0.0F;
    float maxDepth_ = 0.0F;
    float orthoZoom_ = 1.0F;
    float radius_ = 1.0F;
    float distance_ = 10.0F;
    float yaw_ = -45.0F * std::numbers::pi_v<float> / 180.0F;
    float pitch_ = 35.0F * std::numbers::pi_v<float> / 180.0F;
    float fovYRadians_ = 45.0F * std::numbers::pi_v<float> / 180.0F;
    float viewportWidth_ = 1.0F;
    float viewportHeight_ = 1.0F;
    bool pendingFit_ = true;
};

}  // namespace viewer::core
