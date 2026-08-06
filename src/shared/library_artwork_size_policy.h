// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include "library_types.h"
#include "library_visual_style.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace samuel::library_visualizer::artwork_size_policy {

// Seven direct visual presets. One hundred percent deliberately remains the
// existing maximum Single Cover geometry and the decode/cache target; smaller
// choices scale only the draw and hit-test rectangle.
inline constexpr std::array<int, 7> single_cover_size_percent{
    40, 50, 60, 70, 80, 90, 100};
inline constexpr int default_single_cover_size_percent = 100;

inline constexpr int normalize_single_cover_size_percent(
    int value) noexcept {
    const int bounded = std::clamp(
        value,
        single_cover_size_percent.front(),
        single_cover_size_percent.back());
    constexpr int step = 10;
    const int offset =
        bounded - single_cover_size_percent.front();
    return single_cover_size_percent.front() +
           ((offset + step / 2) / step) * step;
}

struct StageMetrics {
    double cover_extent_px = 0.0;
    std::size_t columns = 1U;
    std::size_t rows = 1U;
};

inline double finite_nonnegative(double value) noexcept {
    return std::isfinite(value) && value > 0.0 ? value : 0.0;
}
inline double single_cover_display_extent(
    double maximum_extent_px,
    int configured_percent) noexcept {
    const auto maximum = finite_nonnegative(maximum_extent_px);
    const int percent =
        normalize_single_cover_size_percent(configured_percent);
    // Preserve the current/default geometry bit-for-bit.
    return percent == default_single_cover_size_percent
               ? maximum
               : maximum * static_cast<double>(percent) / 100.0;
}

// Mirrors the maximum square actually drawn by each stage renderer. The
// result is a decode target, not the full stage surface: at 4K a Mosaic cell
// therefore remains a cell-sized request instead of a multi-megapixel image.
inline StageMetrics stage_metrics(
    RenderMode mode,
    double stage_width_px,
    double stage_height_px,
    double dpi_scale) noexcept {
    const auto width = finite_nonnegative(stage_width_px);
    const auto height = finite_nonnegative(stage_height_px);
    const auto scale =
        std::isfinite(dpi_scale) && dpi_scale > 0.0
            ? std::clamp(dpi_scale, 0.5, 4.0)
            : 1.0;

    StageMetrics result;
    switch (mode) {
    case RenderMode::single_cover:
        result.cover_extent_px = std::max(
            0.0,
            std::min(
                width -
                    visual_style::
                        single_cover_horizontal_reserve_dip *
                        scale,
                height -
                    visual_style::
                        single_cover_vertical_reserve_dip *
                        scale));
        break;
    case RenderMode::mosaic_wall: {
        const auto area_width =
            std::max(0.0, width - 20.0 * scale);
        const auto area_height =
            std::max(0.0, height - 16.0 * scale);
        const auto columns = std::clamp(
            static_cast<int>(
                area_width /
                std::max(76.0 * scale, area_height * 0.32)),
            2,
            8);
        const auto rows = std::clamp(
            static_cast<int>(
                area_height /
                std::max(
                    62.0 * scale,
                    area_width /
                        static_cast<double>(columns))),
            1,
            4);
        result.columns = static_cast<std::size_t>(columns);
        result.rows = static_cast<std::size_t>(rows);
        const auto gap = 6.0 * scale;
        result.cover_extent_px = std::max(
            0.0,
            std::min(
                (area_width -
                 gap * static_cast<double>(columns - 1)) /
                    static_cast<double>(columns),
                (area_height -
                 gap * static_cast<double>(rows - 1)) /
                    static_cast<double>(rows)));
        break;
    }
    }
    return result;
}

} // namespace samuel::library_visualizer::artwork_size_policy
