#include "viewer/svg/SvgParser.h"

#include "viewer/core/LayerMetadata.h"
#include "viewer/core/PathText.h"

#include <tinyxml2.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <memory>
#include <numbers>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace viewer::svg {
namespace {

using core::Affine2D;
using core::Color;
using core::Contour;
using core::FillRule;
using core::Paint;
using core::Rect;
using core::SceneData;
using core::Shape;
using core::Stroke;
using core::Vec2;

constexpr float kTiny = 1.0e-7F;

[[nodiscard]] std::string trim(std::string_view input) {
    std::size_t first = 0;
    while (first < input.size() &&
           std::isspace(static_cast<unsigned char>(input[first])) != 0) {
        ++first;
    }
    std::size_t last = input.size();
    while (last > first &&
           std::isspace(static_cast<unsigned char>(input[last - 1])) != 0) {
        --last;
    }
    return std::string(input.substr(first, last - first));
}

[[nodiscard]] std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    return value;
}

[[nodiscard]] const char* attribute(const tinyxml2::XMLElement& element, const char* name) {
    return element.Attribute(name);
}

[[nodiscard]] float numberOr(std::string_view text, float fallback) {
    const std::string value = trim(text);
    if (value.empty()) {
        return fallback;
    }
    char* end = nullptr;
    const float parsed = std::strtof(value.c_str(), &end);
    return end != value.c_str() && std::isfinite(parsed) ? parsed : fallback;
}

[[nodiscard]] float lengthOr(std::string_view text, float fallback) {
    const std::string value = lower(trim(text));
    if (value.empty() || value.ends_with('%')) {
        return fallback;
    }
    char* end = nullptr;
    const float parsed = std::strtof(value.c_str(), &end);
    if (end == value.c_str() || !std::isfinite(parsed)) {
        return fallback;
    }

    const std::string_view unit(end);
    if (unit == "mm") {
        return parsed * 3.779527559F;
    }
    if (unit == "cm") {
        return parsed * 37.79527559F;
    }
    if (unit == "in") {
        return parsed * 96.0F;
    }
    if (unit == "pt") {
        return parsed * 1.333333333F;
    }
    if (unit == "pc") {
        return parsed * 16.0F;
    }
    return parsed;
}

[[nodiscard]] float lengthOr(const char* text, float fallback) {
    return text != nullptr ? lengthOr(std::string_view(text), fallback) : fallback;
}

[[nodiscard]] std::vector<float> parseNumberList(std::string_view text) {
    std::vector<float> values;
    const std::string storage = trim(text);
    const char* cursor = storage.c_str();
    const char* end = cursor + storage.size();
    while (cursor < end) {
        while (cursor < end &&
               (std::isspace(static_cast<unsigned char>(*cursor)) != 0 || *cursor == ',')) {
            ++cursor;
        }
        if (cursor >= end) {
            break;
        }
        char* numberEnd = nullptr;
        const float value = std::strtof(cursor, &numberEnd);
        if (numberEnd == cursor) {
            break;
        }
        values.push_back(value);
        cursor = numberEnd;
    }
    return values;
}

[[nodiscard]] std::uint8_t byteFromHex(char high, char low) {
    const auto nibble = [](char ch) -> int {
        if (ch >= '0' && ch <= '9') {
            return ch - '0';
        }
        if (ch >= 'a' && ch <= 'f') {
            return 10 + ch - 'a';
        }
        if (ch >= 'A' && ch <= 'F') {
            return 10 + ch - 'A';
        }
        return 0;
    };
    return static_cast<std::uint8_t>(nibble(high) * 16 + nibble(low));
}

[[nodiscard]] std::optional<Color> parseColor(std::string value) {
    value = lower(trim(value));
    if (value.empty() || value == "none" || value == "transparent" ||
        value.starts_with("url(") || value == "currentcolor") {
        return std::nullopt;
    }

    static const std::map<std::string, Color> namedColors = {
        {"black", Color::rgba(0, 0, 0)},
        {"white", Color::rgba(255, 255, 255)},
        {"red", Color::rgba(255, 0, 0)},
        {"green", Color::rgba(0, 128, 0)},
        {"blue", Color::rgba(0, 0, 255)},
        {"yellow", Color::rgba(255, 255, 0)},
        {"gray", Color::rgba(128, 128, 128)},
        {"grey", Color::rgba(128, 128, 128)},
        {"orange", Color::rgba(255, 165, 0)},
        {"purple", Color::rgba(128, 0, 128)},
        {"teal", Color::rgba(0, 128, 128)},
        {"cyan", Color::rgba(0, 255, 255)},
        {"magenta", Color::rgba(255, 0, 255)},
        {"lime", Color::rgba(0, 255, 0)},
        {"navy", Color::rgba(0, 0, 128)},
        {"silver", Color::rgba(192, 192, 192)},
    };
    if (const auto it = namedColors.find(value); it != namedColors.end()) {
        return it->second;
    }

    if (value.starts_with('#')) {
        const std::string_view hex = std::string_view(value).substr(1);
        if (hex.size() == 3 || hex.size() == 4) {
            const auto expand = [](char ch) {
                return static_cast<std::uint8_t>(std::stoi(std::string(2, ch), nullptr, 16));
            };
            return Color::rgba(expand(hex[0]),
                               expand(hex[1]),
                               expand(hex[2]),
                               hex.size() == 4 ? expand(hex[3]) : 255);
        }
        if (hex.size() == 6 || hex.size() == 8) {
            return Color::rgba(byteFromHex(hex[0], hex[1]),
                               byteFromHex(hex[2], hex[3]),
                               byteFromHex(hex[4], hex[5]),
                               hex.size() == 8 ? byteFromHex(hex[6], hex[7]) : 255);
        }
        return std::nullopt;
    }

    if (value.starts_with("rgb(") || value.starts_with("rgba(")) {
        const std::size_t open = value.find('(');
        const std::size_t close = value.rfind(')');
        if (open == std::string::npos || close == std::string::npos || close <= open) {
            return std::nullopt;
        }
        const std::vector<float> channels =
            parseNumberList(std::string_view(value).substr(open + 1, close - open - 1));
        if (channels.size() < 3) {
            return std::nullopt;
        }
        const auto channel = [](float valueIn) {
            return static_cast<std::uint8_t>(std::clamp(valueIn, 0.0F, 255.0F));
        };
        const float alpha = channels.size() >= 4 ? std::clamp(channels[3], 0.0F, 1.0F) : 1.0F;
        return Color::rgba(channel(channels[0]),
                           channel(channels[1]),
                           channel(channels[2]),
                           static_cast<std::uint8_t>(alpha * 255.0F));
    }

    return std::nullopt;
}

[[nodiscard]] std::uint8_t scaledAlpha(std::uint8_t alpha, float factor) {
    return static_cast<std::uint8_t>(
        std::clamp(static_cast<float>(alpha) * std::clamp(factor, 0.0F, 1.0F), 0.0F, 255.0F));
}

struct Style {
    Paint fill{true, Color::rgba(0, 0, 0)};
    Stroke stroke{};
    FillRule fillRule = FillRule::NonZero;
};

[[nodiscard]] Style parseStyle(const tinyxml2::XMLElement& element, const Style& inherited) {
    Style result = inherited;
    std::map<std::string, std::string> properties;

    for (const char* key : {"fill", "stroke", "stroke-width", "fill-rule", "fill-opacity",
                            "stroke-opacity", "opacity"}) {
        if (const char* value = attribute(element, key); value != nullptr) {
            properties.emplace(key, value);
        }
    }

    if (const char* styleAttribute = attribute(element, "style"); styleAttribute != nullptr) {
        std::string_view remaining(styleAttribute);
        while (!remaining.empty()) {
            const std::size_t separator = remaining.find(';');
            const std::string_view declaration = remaining.substr(0, separator);
            const std::size_t colon = declaration.find(':');
            if (colon != std::string_view::npos) {
                properties[lower(trim(declaration.substr(0, colon)))] =
                    trim(declaration.substr(colon + 1));
            }
            if (separator == std::string_view::npos) {
                break;
            }
            remaining.remove_prefix(separator + 1);
        }
    }

    float fillOpacity = 1.0F;
    float strokeOpacity = 1.0F;
    float opacity = 1.0F;
    if (const auto it = properties.find("fill"); it != properties.end()) {
        if (const auto color = parseColor(it->second)) {
            result.fill = {true, *color};
        } else {
            result.fill.enabled = false;
        }
    }
    if (const auto it = properties.find("stroke"); it != properties.end()) {
        if (const auto color = parseColor(it->second)) {
            result.stroke.enabled = true;
            result.stroke.color = *color;
        } else {
            result.stroke.enabled = false;
        }
    }
    if (const auto it = properties.find("stroke-width"); it != properties.end()) {
        result.stroke.width = std::max(0.0F, lengthOr(it->second, result.stroke.width));
    }
    if (const auto it = properties.find("fill-rule"); it != properties.end()) {
        result.fillRule =
            lower(trim(it->second)) == "evenodd" ? FillRule::EvenOdd : FillRule::NonZero;
    }
    if (const auto it = properties.find("fill-opacity"); it != properties.end()) {
        fillOpacity = std::clamp(numberOr(it->second, 1.0F), 0.0F, 1.0F);
    }
    if (const auto it = properties.find("stroke-opacity"); it != properties.end()) {
        strokeOpacity = std::clamp(numberOr(it->second, 1.0F), 0.0F, 1.0F);
    }
    if (const auto it = properties.find("opacity"); it != properties.end()) {
        opacity = std::clamp(numberOr(it->second, 1.0F), 0.0F, 1.0F);
    }

    result.fill.color.a = scaledAlpha(result.fill.color.a, fillOpacity * opacity);
    result.stroke.color.a = scaledAlpha(result.stroke.color.a, strokeOpacity * opacity);
    return result;
}

[[nodiscard]] Affine2D parseTransform(std::string_view text) {
    Affine2D result = Affine2D::identity();
    std::size_t cursor = 0;
    while (cursor < text.size()) {
        while (cursor < text.size() &&
               (std::isspace(static_cast<unsigned char>(text[cursor])) != 0 ||
                text[cursor] == ',')) {
            ++cursor;
        }
        const std::size_t nameStart = cursor;
        while (cursor < text.size() &&
               std::isalpha(static_cast<unsigned char>(text[cursor])) != 0) {
            ++cursor;
        }
        if (cursor == nameStart) {
            break;
        }
        const std::string name = lower(std::string(text.substr(nameStart, cursor - nameStart)));
        while (cursor < text.size() &&
               std::isspace(static_cast<unsigned char>(text[cursor])) != 0) {
            ++cursor;
        }
        if (cursor >= text.size() || text[cursor] != '(') {
            break;
        }
        const std::size_t open = ++cursor;
        while (cursor < text.size() && text[cursor] != ')') {
            ++cursor;
        }
        if (cursor > text.size()) {
            break;
        }
        const std::vector<float> values =
            parseNumberList(text.substr(open, cursor - open));
        if (cursor < text.size()) {
            ++cursor;
        }

        Affine2D operation = Affine2D::identity();
        if (name == "matrix" && values.size() >= 6) {
            operation = {values[0], values[2], values[4], values[1], values[3], values[5]};
        } else if (name == "translate" && !values.empty()) {
            operation = Affine2D::translation(
                {values[0], values.size() > 1 ? values[1] : 0.0F});
        } else if (name == "scale" && !values.empty()) {
            operation =
                Affine2D::scaling({values[0], values.size() > 1 ? values[1] : values[0]});
        } else if (name == "rotate" && !values.empty()) {
            const float radians = values[0] * std::numbers::pi_v<float> / 180.0F;
            if (values.size() >= 3) {
                const Vec2 pivot{values[1], values[2]};
                operation = Affine2D::translation(pivot) * Affine2D::rotation(radians) *
                            Affine2D::translation(-pivot);
            } else {
                operation = Affine2D::rotation(radians);
            }
        } else if (name == "skewx" && !values.empty()) {
            operation.m01 = std::tan(values[0] * std::numbers::pi_v<float> / 180.0F);
        } else if (name == "skewy" && !values.empty()) {
            operation.m10 = std::tan(values[0] * std::numbers::pi_v<float> / 180.0F);
        }
        result = result * operation;
    }
    return result;
}

void flattenQuadratic(Vec2 p0,
                      Vec2 p1,
                      Vec2 p2,
                      float tolerance,
                      int maxDepth,
                      int depth,
                      std::vector<Vec2>& output) {
    const float flatness = std::abs(core::cross(p2 - p0, p1 - p0)) /
                           std::max(core::length(p2 - p0), kTiny);
    if (depth >= maxDepth || flatness <= tolerance) {
        output.push_back(p2);
        return;
    }
    const Vec2 p01 = (p0 + p1) * 0.5F;
    const Vec2 p12 = (p1 + p2) * 0.5F;
    const Vec2 p012 = (p01 + p12) * 0.5F;
    flattenQuadratic(p0, p01, p012, tolerance, maxDepth, depth + 1, output);
    flattenQuadratic(p012, p12, p2, tolerance, maxDepth, depth + 1, output);
}

void flattenCubic(Vec2 p0,
                  Vec2 p1,
                  Vec2 p2,
                  Vec2 p3,
                  float tolerance,
                  int maxDepth,
                  int depth,
                  std::vector<Vec2>& output) {
    const float flat1 =
        std::abs(core::cross(p3 - p0, p1 - p0)) / std::max(core::length(p3 - p0), kTiny);
    const float flat2 =
        std::abs(core::cross(p3 - p0, p2 - p0)) / std::max(core::length(p3 - p0), kTiny);
    if (depth >= maxDepth || std::max(flat1, flat2) <= tolerance) {
        output.push_back(p3);
        return;
    }
    const Vec2 p01 = (p0 + p1) * 0.5F;
    const Vec2 p12 = (p1 + p2) * 0.5F;
    const Vec2 p23 = (p2 + p3) * 0.5F;
    const Vec2 p012 = (p01 + p12) * 0.5F;
    const Vec2 p123 = (p12 + p23) * 0.5F;
    const Vec2 p0123 = (p012 + p123) * 0.5F;
    flattenCubic(p0, p01, p012, p0123, tolerance, maxDepth, depth + 1, output);
    flattenCubic(p0123, p123, p23, p3, tolerance, maxDepth, depth + 1, output);
}

[[nodiscard]] float vectorAngle(Vec2 u, Vec2 v) {
    return std::atan2(core::cross(u, v), core::dot(u, v));
}

void flattenArc(Vec2 from,
                float radiusX,
                float radiusY,
                float rotationDegrees,
                bool largeArc,
                bool sweep,
                Vec2 to,
                float tolerance,
                std::vector<Vec2>& output) {
    float rx = std::abs(radiusX);
    float ry = std::abs(radiusY);
    if (rx <= kTiny || ry <= kTiny || core::length(to - from) <= kTiny) {
        output.push_back(to);
        return;
    }

    const float phi = rotationDegrees * std::numbers::pi_v<float> / 180.0F;
    const float cosPhi = std::cos(phi);
    const float sinPhi = std::sin(phi);
    const Vec2 midpoint = (from - to) * 0.5F;
    const Vec2 transformed{cosPhi * midpoint.x + sinPhi * midpoint.y,
                           -sinPhi * midpoint.x + cosPhi * midpoint.y};
    const float ellipse = transformed.x * transformed.x / (rx * rx) +
                          transformed.y * transformed.y / (ry * ry);
    if (ellipse > 1.0F) {
        const float scale = std::sqrt(ellipse);
        rx *= scale;
        ry *= scale;
    }

    const float rx2 = rx * rx;
    const float ry2 = ry * ry;
    const float x2 = transformed.x * transformed.x;
    const float y2 = transformed.y * transformed.y;
    const float numerator = rx2 * ry2 - rx2 * y2 - ry2 * x2;
    const float denominator = rx2 * y2 + ry2 * x2;
    const float coefficient =
        (largeArc != sweep ? 1.0F : -1.0F) *
        std::sqrt(std::max(0.0F, numerator / std::max(denominator, kTiny)));
    const Vec2 centerPrime{coefficient * rx * transformed.y / ry,
                           -coefficient * ry * transformed.x / rx};
    const Vec2 center{cosPhi * centerPrime.x - sinPhi * centerPrime.y +
                          (from.x + to.x) * 0.5F,
                      sinPhi * centerPrime.x + cosPhi * centerPrime.y +
                          (from.y + to.y) * 0.5F};

    const Vec2 startVector{(transformed.x - centerPrime.x) / rx,
                           (transformed.y - centerPrime.y) / ry};
    const Vec2 endVector{(-transformed.x - centerPrime.x) / rx,
                         (-transformed.y - centerPrime.y) / ry};
    const float startAngle = vectorAngle({1.0F, 0.0F}, startVector);
    float deltaAngle = vectorAngle(startVector, endVector);
    if (!sweep && deltaAngle > 0.0F) {
        deltaAngle -= 2.0F * std::numbers::pi_v<float>;
    } else if (sweep && deltaAngle < 0.0F) {
        deltaAngle += 2.0F * std::numbers::pi_v<float>;
    }

    const float arcLength = std::abs(deltaAngle) * std::max(rx, ry);
    const int steps =
        std::clamp(static_cast<int>(std::ceil(arcLength / std::max(tolerance, kTiny))), 4, 192);
    for (int i = 1; i <= steps; ++i) {
        const float angle =
            startAngle + deltaAngle * static_cast<float>(i) / static_cast<float>(steps);
        const Vec2 rotated{rx * std::cos(angle), ry * std::sin(angle)};
        output.push_back({center.x + cosPhi * rotated.x - sinPhi * rotated.y,
                          center.y + sinPhi * rotated.x + cosPhi * rotated.y});
    }
}

class PathParser {
public:
    PathParser(std::string_view path,
               const Affine2D& transform,
               float tolerance,
               int maxDepth)
        : data_(path),
          cursor_(data_.data()),
          end_(data_.data() + data_.size()),
          transform_(transform),
          tolerance_(tolerance),
          maxDepth_(maxDepth) {}

    [[nodiscard]] std::vector<Contour> parse() {
        while (true) {
            skipSeparators();
            if (cursor_ >= end_) {
                break;
            }
            if (std::isalpha(static_cast<unsigned char>(*cursor_)) != 0) {
                command_ = *cursor_++;
            } else if (command_ == '\0') {
                break;
            }
            if (!execute(command_)) {
                break;
            }
            previousCommand_ = command_;
        }
        finishContour();
        return std::move(contours_);
    }

private:
    void skipSeparators() {
        while (cursor_ < end_ &&
               (std::isspace(static_cast<unsigned char>(*cursor_)) != 0 ||
                *cursor_ == ',')) {
            ++cursor_;
        }
    }

    bool readNumber(float& value) {
        skipSeparators();
        if (cursor_ >= end_) {
            return false;
        }
        char* numberEnd = nullptr;
        value = std::strtof(cursor_, &numberEnd);
        if (numberEnd == cursor_ || !std::isfinite(value)) {
            return false;
        }
        cursor_ = numberEnd;
        return true;
    }

    bool readPoint(Vec2& point) {
        return readNumber(point.x) && readNumber(point.y);
    }

    void startContour(Vec2 point) {
        finishContour();
        contours_.push_back({});
        current_ = point;
        start_ = point;
        addTransformed(point);
    }

    void addTransformed(Vec2 point) {
        if (!contours_.empty()) {
            contours_.back().points.push_back(transform_.apply(point));
        }
    }

    void finishContour() {
        if (!contours_.empty() && contours_.back().points.empty()) {
            contours_.pop_back();
        }
    }

    bool execute(char command) {
        const bool relative = std::islower(static_cast<unsigned char>(command)) != 0;
        const char absolute = static_cast<char>(
            std::toupper(static_cast<unsigned char>(command)));
        const Vec2 origin = relative ? current_ : Vec2{};

        if (absolute == 'Z') {
            if (!contours_.empty()) {
                contours_.back().closed = true;
                addTransformed(start_);
                current_ = start_;
            }
            cubicControlValid_ = false;
            quadraticControlValid_ = false;
            return true;
        }

        if (absolute == 'M') {
            Vec2 point;
            if (!readPoint(point)) {
                return false;
            }
            point = point + origin;
            startContour(point);
            current_ = point;
            command_ = relative ? 'l' : 'L';
            cubicControlValid_ = false;
            quadraticControlValid_ = false;
            return true;
        }

        if (absolute == 'L') {
            Vec2 point;
            if (!readPoint(point)) {
                return false;
            }
            point = point + origin;
            ensureContour(current_);
            addTransformed(point);
            current_ = point;
            cubicControlValid_ = false;
            quadraticControlValid_ = false;
            return true;
        }

        if (absolute == 'H') {
            float x = 0.0F;
            if (!readNumber(x)) {
                return false;
            }
            const Vec2 point{relative ? current_.x + x : x, current_.y};
            ensureContour(current_);
            addTransformed(point);
            current_ = point;
            cubicControlValid_ = false;
            quadraticControlValid_ = false;
            return true;
        }

        if (absolute == 'V') {
            float y = 0.0F;
            if (!readNumber(y)) {
                return false;
            }
            const Vec2 point{current_.x, relative ? current_.y + y : y};
            ensureContour(current_);
            addTransformed(point);
            current_ = point;
            cubicControlValid_ = false;
            quadraticControlValid_ = false;
            return true;
        }

        if (absolute == 'C' || absolute == 'S') {
            Vec2 control1;
            Vec2 control2;
            Vec2 point;
            if (absolute == 'C') {
                if (!readPoint(control1) || !readPoint(control2) || !readPoint(point)) {
                    return false;
                }
                control1 = control1 + origin;
                control2 = control2 + origin;
            } else {
                if (!readPoint(control2) || !readPoint(point)) {
                    return false;
                }
                control1 = cubicControlValid_ ? current_ * 2.0F - lastCubicControl_ : current_;
                control2 = control2 + origin;
            }
            point = point + origin;
            ensureContour(current_);
            flattenCubic(current_,
                         control1,
                         control2,
                         point,
                         tolerance_,
                         maxDepth_,
                         0,
                         transformedScratch_);
            for (Vec2 sample : transformedScratch_) {
                addTransformed(sample);
            }
            transformedScratch_.clear();
            current_ = point;
            lastCubicControl_ = control2;
            cubicControlValid_ = true;
            quadraticControlValid_ = false;
            return true;
        }

        if (absolute == 'Q' || absolute == 'T') {
            Vec2 control;
            Vec2 point;
            if (absolute == 'Q') {
                if (!readPoint(control) || !readPoint(point)) {
                    return false;
                }
                control = control + origin;
            } else {
                if (!readPoint(point)) {
                    return false;
                }
                control =
                    quadraticControlValid_ ? current_ * 2.0F - lastQuadraticControl_ : current_;
            }
            point = point + origin;
            ensureContour(current_);
            flattenQuadratic(
                current_, control, point, tolerance_, maxDepth_, 0, transformedScratch_);
            for (Vec2 sample : transformedScratch_) {
                addTransformed(sample);
            }
            transformedScratch_.clear();
            current_ = point;
            lastQuadraticControl_ = control;
            quadraticControlValid_ = true;
            cubicControlValid_ = false;
            return true;
        }

        if (absolute == 'A') {
            float rx = 0.0F;
            float ry = 0.0F;
            float rotation = 0.0F;
            float largeArc = 0.0F;
            float sweep = 0.0F;
            Vec2 point;
            if (!readNumber(rx) || !readNumber(ry) || !readNumber(rotation) ||
                !readNumber(largeArc) || !readNumber(sweep) || !readPoint(point)) {
                return false;
            }
            point = point + origin;
            ensureContour(current_);
            flattenArc(current_,
                       rx,
                       ry,
                       rotation,
                       largeArc != 0.0F,
                       sweep != 0.0F,
                       point,
                       tolerance_,
                       transformedScratch_);
            for (Vec2 sample : transformedScratch_) {
                addTransformed(sample);
            }
            transformedScratch_.clear();
            current_ = point;
            cubicControlValid_ = false;
            quadraticControlValid_ = false;
            return true;
        }

        return false;
    }

    void ensureContour(Vec2 point) {
        if (contours_.empty()) {
            startContour(point);
        }
    }

    std::string data_;
    const char* cursor_ = nullptr;
    const char* end_ = nullptr;
    Affine2D transform_;
    float tolerance_ = 0.2F;
    int maxDepth_ = 10;
    std::vector<Contour> contours_;
    std::vector<Vec2> transformedScratch_;
    Vec2 current_{};
    Vec2 start_{};
    Vec2 lastCubicControl_{};
    Vec2 lastQuadraticControl_{};
    bool cubicControlValid_ = false;
    bool quadraticControlValid_ = false;
    char command_ = '\0';
    char previousCommand_ = '\0';
};

[[nodiscard]] Contour transformContour(Contour contour, const Affine2D& transform) {
    for (Vec2& point : contour.points) {
        point = transform.apply(point);
    }
    return contour;
}

[[nodiscard]] std::vector<Vec2> ellipsePoints(float cx,
                                              float cy,
                                              float rx,
                                              float ry,
                                              float tolerance) {
    const float circumference =
        2.0F * std::numbers::pi_v<float> * std::max(rx, ry);
    const int segments =
        std::clamp(static_cast<int>(std::ceil(circumference / std::max(tolerance, kTiny))), 16, 256);
    std::vector<Vec2> points;
    points.reserve(static_cast<std::size_t>(segments));
    for (int i = 0; i < segments; ++i) {
        const float angle = 2.0F * std::numbers::pi_v<float> * static_cast<float>(i) /
                            static_cast<float>(segments);
        points.push_back({cx + rx * std::cos(angle), cy + ry * std::sin(angle)});
    }
    return points;
}

[[nodiscard]] bool isFillableContour(const Contour& contour) {
    std::vector<Vec2> points = contour.points;
    if (points.size() > 2 && core::length(points.front() - points.back()) <= kTiny) {
        points.pop_back();
    }
    if (points.size() < 3) {
        return false;
    }

    float signedArea = 0.0F;
    for (std::size_t i = 0; i < points.size(); ++i) {
        signedArea += core::cross(points[i], points[(i + 1) % points.size()]);
    }
    return std::abs(signedArea) > kTiny;
}

class DocumentParser {
public:
    DocumentParser(SvgParser::Options options, SceneData& scene)
        : options_(options), scene_(scene) {}

    void parse(tinyxml2::XMLElement& root) {
        Affine2D rootTransform = Affine2D::identity();
        if (const char* viewBox = attribute(root, "viewBox"); viewBox != nullptr) {
            const std::vector<float> box = parseNumberList(viewBox);
            if (box.size() >= 4 && box[2] > 0.0F && box[3] > 0.0F) {
                const float width = std::max(0.0F, lengthOr(attribute(root, "width"), box[2]));
                const float height = std::max(0.0F, lengthOr(attribute(root, "height"), box[3]));
                const float scale =
                    std::min(width / box[2], height / box[3]);
                const float offsetX = (width - box[2] * scale) * 0.5F - box[0] * scale;
                const float offsetY = (height - box[3] * scale) * 0.5F - box[1] * scale;
                rootTransform = {scale, 0.0F, offsetX, 0.0F, scale, offsetY};
            }
        }

        const Affine2D rootLocal = parseTransform(
            attribute(root, "transform") != nullptr ? attribute(root, "transform") : "");
        // SVG viewport coordinates grow down; world Y grows up. Reflect about
        // the shared origin so separate SVG layers do not shift by their heights.
        constexpr Affine2D svgToWorld = Affine2D::scaling({1.0F, -1.0F});
        const Affine2D world = svgToWorld * rootTransform * rootLocal;
        const Style rootStyle = parseStyle(root, Style{});
        for (tinyxml2::XMLElement* child = root.FirstChildElement(); child != nullptr;
             child = child->NextSiblingElement()) {
            parseNode(*child, rootStyle, world);
        }
    }

private:
    void parseNode(tinyxml2::XMLElement& element, const Style& inherited, const Affine2D& parent) {
        const std::string name = lower(element.Name() != nullptr ? element.Name() : "");
        const Style style = parseStyle(element, inherited);
        const char* transformText = attribute(element, "transform");
        const Affine2D world =
            parent * parseTransform(transformText != nullptr ? transformText : "");

        if (name == "g" || name == "svg" || name == "a") {
            for (tinyxml2::XMLElement* child = element.FirstChildElement(); child != nullptr;
                 child = child->NextSiblingElement()) {
                parseNode(*child, style, world);
            }
            return;
        }

        if (name == "rect" || name == "polyline" || name == "circle") {
            return;
        }

        if (name == "ellipse") {
            parseEllipse(element, style, world, false);
        } else if (name == "line") {
            parseLine(element, style, world);
        } else if (name == "polygon") {
            parsePoly(element, style, world, true);
        } else if (name == "path") {
            parsePath(element, style, world);
        } else if (name == "use") {
            warnOnce("use", "<use> is not resolved yet; referenced content is skipped.");
        } else if (name == "text" || name == "image" || name == "foreignObject") {
            warnOnce(name, "<" + name + "> is not supported by this renderer yet.");
        }
    }

    void parseRect(tinyxml2::XMLElement& element, const Style& style, const Affine2D& world) {
        const float x = lengthOr(attribute(element, "x"), 0.0F);
        const float y = lengthOr(attribute(element, "y"), 0.0F);
        const float width = lengthOr(attribute(element, "width"), 0.0F);
        const float height = lengthOr(attribute(element, "height"), 0.0F);
        if (width <= 0.0F || height <= 0.0F) {
            return;
        }

        float radiusX = lengthOr(attribute(element, "rx"), 0.0F);
        float radiusY = lengthOr(attribute(element, "ry"), 0.0F);
        if (radiusX <= 0.0F && radiusY > 0.0F) {
            radiusX = radiusY;
        }
        if (radiusY <= 0.0F && radiusX > 0.0F) {
            radiusY = radiusX;
        }
        radiusX = std::clamp(radiusX, 0.0F, width * 0.5F);
        radiusY = std::clamp(radiusY, 0.0F, height * 0.5F);

        std::vector<Vec2> points;
        if (radiusX <= kTiny || radiusY <= kTiny) {
            points = {{x, y}, {x + width, y}, {x + width, y + height}, {x, y + height}};
        } else {
            constexpr int steps = 12;
            const auto corner = [&](float cx, float cy, float start, float finish) {
                for (int i = 0; i <= steps; ++i) {
                    const float angle =
                        start + (finish - start) * static_cast<float>(i) / steps;
                    points.push_back({cx + radiusX * std::cos(angle),
                                      cy + radiusY * std::sin(angle)});
                }
            };
            points.push_back({x + radiusX, y});
            points.push_back({x + width - radiusX, y});
            corner(x + width - radiusX, y + radiusY, -std::numbers::pi_v<float> / 2.0F, 0.0F);
            points.push_back({x + width, y + height - radiusY});
            corner(x + width - radiusX,
                   y + height - radiusY,
                   0.0F,
                   std::numbers::pi_v<float> / 2.0F);
            points.push_back({x + radiusX, y + height});
            corner(x + radiusX,
                   y + height - radiusY,
                   std::numbers::pi_v<float> / 2.0F,
                   std::numbers::pi_v<float>);
            points.push_back({x, y + radiusY});
            corner(x + radiusX, y + radiusY, std::numbers::pi_v<float>, 1.5F * std::numbers::pi_v<float>);
        }
        Contour contour{std::move(points), true};
        emitShape(std::move(contour), style, world, "rect");
    }

    void parseEllipse(tinyxml2::XMLElement& element,
                      const Style& style,
                      const Affine2D& world,
                      bool circle) {
        const float cx = lengthOr(attribute(element, "cx"), 0.0F);
        const float cy = lengthOr(attribute(element, "cy"), 0.0F);
        const float rx = lengthOr(attribute(element, circle ? "r" : "rx"), 0.0F);
        const float ry =
            circle ? rx : lengthOr(attribute(element, "ry"), 0.0F);
        if (rx <= 0.0F || ry <= 0.0F) {
            return;
        }
        Contour contour{ellipsePoints(cx, cy, rx, ry, options_.curveTolerance), true};
        emitShape(std::move(contour), style, world, circle ? "circle" : "ellipse");
    }

    void parseLine(tinyxml2::XMLElement& element, const Style& style, const Affine2D& world) {
        std::vector<Vec2> points = {
            {lengthOr(attribute(element, "x1"), 0.0F),
             lengthOr(attribute(element, "y1"), 0.0F)},
            {lengthOr(attribute(element, "x2"), 0.0F),
             lengthOr(attribute(element, "y2"), 0.0F)},
        };
        Contour contour{std::move(points), false};
        emitShape(std::move(contour), style, world, "line");
    }

    void parsePoly(tinyxml2::XMLElement& element,
                   const Style& style,
                   const Affine2D& world,
                   bool closed) {
        const char* pointsText = attribute(element, "points");
        if (pointsText == nullptr) {
            return;
        }
        const std::vector<float> values = parseNumberList(pointsText);
        std::vector<Vec2> points;
        points.reserve(values.size() / 2);
        for (std::size_t i = 0; i + 1 < values.size(); i += 2) {
            points.push_back({values[i], values[i + 1]});
        }
        if (points.size() < 2) {
            return;
        }
        Contour contour{std::move(points), closed};
        emitShape(std::move(contour), style, world, closed ? "polygon" : "polyline");
    }

    void parsePath(tinyxml2::XMLElement& element, const Style& style, const Affine2D& world) {
        const char* data = attribute(element, "d");
        if (data == nullptr) {
            return;
        }
        PathParser parser(data, world, options_.curveTolerance, options_.maxCurveDepth);
        std::vector<Contour> contours = parser.parse();
        if (contours.empty()) {
            return;
        }
        Shape shape;
        shape.contours = std::move(contours);
        shape.fill = style.fill;
        shape.stroke = style.stroke;
        shape.fillRule = style.fillRule;
        shape.type = core::SvgElementType::Path;
        shape.element = "path";
        appendShape(std::move(shape));
    }

    void emitShape(Contour contour,
                   const Style& style,
                   const Affine2D& world,
                   std::string elementName) {
        Shape shape;
        shape.contours.push_back(transformContour(std::move(contour), world));
        shape.fill = style.fill;
        shape.stroke = style.stroke;
        shape.fillRule = style.fillRule;
        shape.type = core::svgElementTypeFromName(elementName);
        shape.element = std::move(elementName);
        appendShape(std::move(shape));
    }

    void appendShape(Shape shape) {
        Rect shapeBounds;
        for (const Contour& contour : shape.contours) {
            for (Vec2 point : contour.points) {
                shapeBounds.include(point);
            }
        }
        if (shapeBounds.valid() && shape.stroke.enabled && shape.stroke.width > 0.0F) {
            shapeBounds = shapeBounds.expanded(shape.stroke.width * 0.5F);
        }
        if (!shapeBounds.valid()) {
            return;
        }
        const bool hasFill = shape.fill.enabled &&
            std::any_of(shape.contours.begin(), shape.contours.end(), isFillableContour);
        const bool hasStroke = shape.stroke.enabled && shape.stroke.width > 0.0F &&
            shape.stroke.color.a > 0 &&
            std::any_of(shape.contours.begin(), shape.contours.end(), [](const Contour& contour) {
                return std::adjacent_find(contour.points.begin(), contour.points.end(),
                                          [](Vec2 a, Vec2 b) {
                                              return core::length(b - a) > kTiny;
                                          }) != contour.points.end();
            });
        if (!hasFill && !hasStroke) {
            return;
        }
        scene_.bounds.include(shapeBounds);
        scene_.shapes.push_back(std::move(shape));
    }

    void warnOnce(const std::string& key, const std::string& message) {
        if (warnings_.insert(key).second) {
            scene_.warnings.push_back(message);
        }
    }

    SvgParser::Options options_;
    SceneData& scene_;
    std::set<std::string> warnings_;
};

}  // namespace

SvgParser::SvgParser(Options options) : options_(options) {
    options_.curveTolerance = std::max(options_.curveTolerance, 1.0e-4F);
    options_.maxCurveDepth = std::clamp(options_.maxCurveDepth, 1, 16);
}

core::SceneData SvgParser::parseFile(const std::filesystem::path& file) const {
    const std::string source = core::pathToUtf8(file);
    std::error_code error;
    if (!std::filesystem::is_regular_file(file, error)) {
        throw std::runtime_error("SVG file does not exist: " + source);
    }

    tinyxml2::XMLDocument document;
#if defined(_WIN32)
    std::unique_ptr<std::FILE, decltype(&std::fclose)> stream(
        _wfopen(file.c_str(), L"rb"), &std::fclose);
#else
    std::unique_ptr<std::FILE, decltype(&std::fclose)> stream(
        std::fopen(file.c_str(), "rb"), &std::fclose);
#endif
    if (!stream || document.LoadFile(stream.get()) != tinyxml2::XML_SUCCESS) {
        throw std::runtime_error("Failed to read SVG XML: " + source);
    }
    tinyxml2::XMLElement* root = document.RootElement();
    if (root == nullptr || lower(root->Name() != nullptr ? root->Name() : "") != "svg") {
        throw std::runtime_error("Root element is not <svg>: " + source);
    }

    SceneData scene;
    scene.source = source;
    scene.sourceType = core::SceneSourceType::Svg;
    if (const auto depth = core::depthFromFilename(file); depth.has_value()) {
        scene.depth = *depth;
        scene.depthFromFilename = true;
        scene.minZ = scene.depth;
        scene.maxZ = scene.depth;
    }
    DocumentParser parser(options_, scene);
    parser.parse(*root);
    return scene;
}

core::SceneData SvgParser::parseString(std::string_view xml, std::string sourceName) const {
    tinyxml2::XMLDocument document;
    const tinyxml2::XMLError error =
        document.Parse(xml.data(), xml.size());
    if (error != tinyxml2::XML_SUCCESS) {
        throw std::runtime_error("Failed to parse SVG XML: " + sourceName);
    }
    tinyxml2::XMLElement* root = document.RootElement();
    if (root == nullptr || lower(root->Name() != nullptr ? root->Name() : "") != "svg") {
        throw std::runtime_error("Root element is not <svg>: " + sourceName);
    }

    SceneData scene;
    scene.source = std::move(sourceName);
    scene.sourceType = core::SceneSourceType::Svg;
    DocumentParser parser(options_, scene);
    parser.parse(*root);
    return scene;
}

}  // namespace viewer::svg
