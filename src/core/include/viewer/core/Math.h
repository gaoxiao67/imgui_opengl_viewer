#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace viewer::core {

struct Vec2 {
    float x = 0.0F;
    float y = 0.0F;

    [[nodiscard]] static constexpr Vec2 zero() { return {}; }
};

struct Vec3 {
    float x = 0.0F;
    float y = 0.0F;
    float z = 0.0F;
};

[[nodiscard]] constexpr Vec2 operator+(Vec2 a, Vec2 b) { return {a.x + b.x, a.y + b.y}; }
[[nodiscard]] constexpr Vec2 operator-(Vec2 a, Vec2 b) { return {a.x - b.x, a.y - b.y}; }
[[nodiscard]] constexpr Vec2 operator-(Vec2 a) { return {-a.x, -a.y}; }
[[nodiscard]] constexpr Vec2 operator*(Vec2 a, float s) { return {a.x * s, a.y * s}; }
[[nodiscard]] constexpr Vec2 operator*(float s, Vec2 a) { return a * s; }
[[nodiscard]] constexpr Vec2 operator/(Vec2 a, float s) { return {a.x / s, a.y / s}; }
constexpr Vec2& operator+=(Vec2& a, Vec2 b) {
    a.x += b.x;
    a.y += b.y;
    return a;
}

[[nodiscard]] constexpr float dot(Vec2 a, Vec2 b) { return a.x * b.x + a.y * b.y; }
[[nodiscard]] constexpr float cross(Vec2 a, Vec2 b) { return a.x * b.y - a.y * b.x; }
[[nodiscard]] inline float length(Vec2 v) { return std::sqrt(dot(v, v)); }
[[nodiscard]] inline Vec2 normalized(Vec2 v) {
    const float magnitude = length(v);
    return magnitude > 1.0e-8F ? v / magnitude : Vec2{};
}

[[nodiscard]] constexpr Vec3 operator+(Vec3 a, Vec3 b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
[[nodiscard]] constexpr Vec3 operator-(Vec3 a, Vec3 b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
[[nodiscard]] constexpr Vec3 operator*(Vec3 v, float s) {
    return {v.x * s, v.y * s, v.z * s};
}
[[nodiscard]] constexpr Vec3 operator*(float s, Vec3 v) { return v * s; }
[[nodiscard]] constexpr Vec3 operator/(Vec3 v, float s) {
    return {v.x / s, v.y / s, v.z / s};
}
constexpr Vec3& operator+=(Vec3& a, Vec3 b) {
    a.x += b.x;
    a.y += b.y;
    a.z += b.z;
    return a;
}
[[nodiscard]] constexpr float dot(Vec3 a, Vec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
[[nodiscard]] constexpr Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
[[nodiscard]] inline float length(Vec3 v) { return std::sqrt(dot(v, v)); }
[[nodiscard]] inline Vec3 normalized(Vec3 v) {
    const float magnitude = length(v);
    return magnitude > 1.0e-8F ? v / magnitude : Vec3{};
}

struct Mat4 {
    std::array<float, 16> values{};

    [[nodiscard]] static constexpr Mat4 identity() {
        return {{1.0F, 0.0F, 0.0F, 0.0F,
                 0.0F, 1.0F, 0.0F, 0.0F,
                 0.0F, 0.0F, 1.0F, 0.0F,
                 0.0F, 0.0F, 0.0F, 1.0F}};
    }

    [[nodiscard]] Mat4 operator*(const Mat4& rhs) const {
        Mat4 result;
        for (int column = 0; column < 4; ++column) {
            for (int row = 0; row < 4; ++row) {
                float value = 0.0F;
                for (int k = 0; k < 4; ++k) {
                    value += values[k * 4 + row] * rhs.values[column * 4 + k];
                }
                result.values[column * 4 + row] = value;
            }
        }
        return result;
    }
};

struct Color {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
    std::uint8_t a = 255;

    [[nodiscard]] static constexpr Color rgba(std::uint8_t red,
                                               std::uint8_t green,
                                               std::uint8_t blue,
                                               std::uint8_t alpha = 255) {
        return {red, green, blue, alpha};
    }
};

struct Rect {
    Vec2 min{std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
    Vec2 max{std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest()};

    [[nodiscard]] bool valid() const { return min.x <= max.x && min.y <= max.y; }
    [[nodiscard]] float width() const { return valid() ? max.x - min.x : 0.0F; }
    [[nodiscard]] float height() const { return valid() ? max.y - min.y : 0.0F; }
    [[nodiscard]] Vec2 center() const { return (min + max) * 0.5F; }
    [[nodiscard]] Rect expanded(float amount) const {
        return {{min.x - amount, min.y - amount}, {max.x + amount, max.y + amount}};
    }
    [[nodiscard]] bool intersects(const Rect& other) const {
        return valid() && other.valid() && min.x <= other.max.x && max.x >= other.min.x &&
               min.y <= other.max.y && max.y >= other.min.y;
    }

    void include(Vec2 point) {
        min.x = std::min(min.x, point.x);
        min.y = std::min(min.y, point.y);
        max.x = std::max(max.x, point.x);
        max.y = std::max(max.y, point.y);
    }

    void include(const Rect& other) {
        if (!other.valid()) {
            return;
        }
        include(other.min);
        include(other.max);
    }
};

struct Affine2D {
    float m00 = 1.0F;
    float m01 = 0.0F;
    float m02 = 0.0F;
    float m10 = 0.0F;
    float m11 = 1.0F;
    float m12 = 0.0F;

    [[nodiscard]] Vec2 apply(Vec2 p) const {
        return {m00 * p.x + m01 * p.y + m02, m10 * p.x + m11 * p.y + m12};
    }

    // Returns a transform that applies rhs first, followed by this transform.
    [[nodiscard]] Affine2D operator*(const Affine2D& rhs) const {
        return {
            m00 * rhs.m00 + m01 * rhs.m10,
            m00 * rhs.m01 + m01 * rhs.m11,
            m00 * rhs.m02 + m01 * rhs.m12 + m02,
            m10 * rhs.m00 + m11 * rhs.m10,
            m10 * rhs.m01 + m11 * rhs.m11,
            m10 * rhs.m02 + m11 * rhs.m12 + m12,
        };
    }

    [[nodiscard]] static constexpr Affine2D identity() { return {}; }
    [[nodiscard]] static constexpr Affine2D translation(Vec2 offset) {
        return {1.0F, 0.0F, offset.x, 0.0F, 1.0F, offset.y};
    }
    [[nodiscard]] static constexpr Affine2D scaling(Vec2 scale) {
        return {scale.x, 0.0F, 0.0F, 0.0F, scale.y, 0.0F};
    }
    [[nodiscard]] static Affine2D rotation(float radians) {
        const float c = std::cos(radians);
        const float s = std::sin(radians);
        return {c, -s, 0.0F, s, c, 0.0F};
    }
};

}  // namespace viewer::core
