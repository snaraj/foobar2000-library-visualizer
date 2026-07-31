// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace samuel::library_visualizer::numeric_policy {

struct IntRange {
    std::int32_t minimum;
    std::int32_t maximum;
    std::int32_t fallback;
};

inline std::int32_t normalize(
    std::int64_t value,
    IntRange range) noexcept {
    if (range.minimum > range.maximum) {
        std::swap(range.minimum, range.maximum);
    }
    range.fallback =
        std::clamp(range.fallback, range.minimum, range.maximum);
    if (value <= static_cast<std::int64_t>(range.minimum)) {
        return range.minimum;
    }
    if (value >= static_cast<std::int64_t>(range.maximum)) {
        return range.maximum;
    }
    return static_cast<std::int32_t>(value);
}

inline float finite_clamp(
    float value,
    float minimum,
    float maximum,
    float fallback) noexcept {
    if (!std::isfinite(minimum) || !std::isfinite(maximum)) {
        return 0.0f;
    }
    if (minimum > maximum) {
        std::swap(minimum, maximum);
    }
    fallback = std::clamp(
        std::isfinite(fallback) ? fallback : minimum,
        minimum,
        maximum);
    return std::clamp(
        std::isfinite(value) ? value : fallback,
        minimum,
        maximum);
}

inline std::size_t saturating_add(
    std::size_t left,
    std::size_t right) noexcept {
    const auto maximum = std::numeric_limits<std::size_t>::max();
    return right > maximum - left ? maximum : left + right;
}

} // namespace samuel::library_visualizer::numeric_policy
