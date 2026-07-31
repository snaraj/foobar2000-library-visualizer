// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include "library_types.h"
#include "library_visual_style.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace samuel::library_visualizer::artwork_size_policy {

struct StageMetrics {
    double cover_extent_px = 0.0;
    std::size_t columns = 1U;
    std::size_t rows = 1U;
};

inline double finite_nonnegative(double value) noexcept {
    return std::isfinite(value) && value > 0.0 ? value : 0.0;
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
    case RenderMode::binder_flip: {
        result.columns = 2U;
        result.rows = 2U;
        const auto page_height =
            std::max(0.0, height - 18.0 * scale);
        const auto page_width = std::max(
            0.0,
            std::min(
                width - 34.0 * scale,
                page_height * 1.42));
        const auto gutter = 12.0 * scale;
        result.cover_extent_px = std::max(
            0.0,
            std::min(
                (page_width - gutter * 3.0) * 0.5,
                (page_height - gutter * 3.0) * 0.5));
        break;
    }
    case RenderMode::cover_flow:
        result.cover_extent_px = std::max(
            0.0,
            std::min(
                height - 18.0 * scale,
                width * 0.46));
        break;
    case RenderMode::shelf:
        result.cover_extent_px = std::max(
            0.0,
            std::min(
                height - 24.0 * scale,
                width * 0.25));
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
