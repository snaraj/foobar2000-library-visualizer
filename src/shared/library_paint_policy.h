// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace samuel::library_visualizer::paint_policy {

struct Rect {
    double left = 0.0;
    double top = 0.0;
    double right = 0.0;
    double bottom = 0.0;

    constexpr bool valid() const noexcept {
        return right > left && bottom > top;
    }
};

constexpr bool intersects(const Rect& left, const Rect& right) noexcept {
    return left.valid() && right.valid() &&
           left.left < right.right && right.left < left.right &&
           left.top < right.bottom && right.top < left.bottom;
}

constexpr Rect intersection(
    const Rect& left,
    const Rect& right) noexcept {
    const Rect result{
        std::max(left.left, right.left),
        std::max(left.top, right.top),
        std::min(left.right, right.right),
        std::min(left.bottom, right.bottom)};
    return result.valid() ? result : Rect{};
}

constexpr Rect effective_dirty(
    const Rect& requested,
    const Rect& client,
    bool complete_frame_required) noexcept {
    if (!client.valid()) {
        return {};
    }
    return complete_frame_required
               ? client
               : intersection(requested, client);
}

constexpr bool covers(
    const Rect& outer,
    const Rect& inner) noexcept {
    return outer.valid() && inner.valid() &&
           outer.left <= inner.left && outer.top <= inner.top &&
           outer.right >= inner.right &&
           outer.bottom >= inner.bottom;
}

constexpr bool domain_retry_requires_full_recovery(
    const Rect& original_dirty,
    const Rect& client) noexcept {
    return client.valid() && !covers(original_dirty, client);
}

inline std::uint64_t pixel_area(const Rect& value) noexcept {
    if (!value.valid()) {
        return 0U;
    }
    const auto width = std::ceil(value.right) - std::floor(value.left);
    const auto height = std::ceil(value.bottom) - std::floor(value.top);
    if (!std::isfinite(width) || !std::isfinite(height) ||
        width <= 0.0 || height <= 0.0) {
        return 0U;
    }
    const auto bounded_width = static_cast<std::uint64_t>(std::min(
        width,
        static_cast<double>(std::numeric_limits<std::uint32_t>::max())));
    const auto bounded_height = static_cast<std::uint64_t>(std::min(
        height,
        static_cast<double>(std::numeric_limits<std::uint32_t>::max())));
    return bounded_height != 0U &&
                   bounded_width >
                       std::numeric_limits<std::uint64_t>::max() /
                           bounded_height
               ? std::numeric_limits<std::uint64_t>::max()
               : bounded_width * bounded_height;
}

struct PaintPlan {
    bool draw_stage = false;
    bool draw_toolbar = false;
    bool draw_header = false;
    bool draw_rows = false;
    std::size_t first_visible_row_offset = 0U;
    std::size_t visible_row_offset_end = 0U; // Exclusive.
    std::uint64_t dirty_pixels = 0U;
};

// The selected-art palette is consumed by the stage, toolbar focus chrome,
// playing/expanded rows, and row/stage placeholders. Retained partial paint
// must therefore invalidate all three bounded regions together whenever that
// palette is cleared or replaced.
struct PaletteInvalidationPlan {
    bool stage = true;
    bool toolbar = true;
    bool rows = true;
    bool header = false;

    constexpr std::size_t region_count() const noexcept {
        return static_cast<std::size_t>(stage) +
               static_cast<std::size_t>(toolbar) +
               static_cast<std::size_t>(rows) +
               static_cast<std::size_t>(header);
    }
};

constexpr PaletteInvalidationPlan
palette_invalidation_plan() noexcept {
    return {};
}

inline PaintPlan plan(
    const Rect& dirty,
    const Rect& stage,
    const Rect& toolbar,
    const Rect& header,
    const Rect& rows,
    double row_height,
    std::size_t visible_rows) noexcept {
    PaintPlan result;
    result.dirty_pixels = pixel_area(dirty);
    result.draw_stage = intersects(dirty, stage);
    result.draw_toolbar = intersects(dirty, toolbar);
    result.draw_header = intersects(dirty, header);
    result.draw_rows = intersects(dirty, rows);
    if (!result.draw_rows || !std::isfinite(row_height) ||
        row_height <= 0.0 || visible_rows == 0U) {
        return result;
    }

    const auto clipped = intersection(dirty, rows);
    const auto relative_top =
        std::max(0.0, clipped.top - rows.top);
    const auto relative_bottom =
        std::max(relative_top, clipped.bottom - rows.top);
    const auto first = static_cast<std::size_t>(
        std::floor(relative_top / row_height));
    const auto end = static_cast<std::size_t>(
        std::ceil(relative_bottom / row_height));
    result.first_visible_row_offset =
        std::min(first, visible_rows);
    result.visible_row_offset_end =
        std::min(std::max(end, first + 1U), visible_rows);
    return result;
}

} // namespace samuel::library_visualizer::paint_policy
