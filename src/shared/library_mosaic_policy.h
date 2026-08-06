// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include "library_artwork_size_policy.h"
#include "library_types.h"
#include "library_visual_style.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>

namespace samuel::library_visualizer::mosaic_policy {

inline constexpr std::size_t maximum_visible_covers = 64U;
inline constexpr std::size_t prefetch_radius = 48U;
inline constexpr std::size_t maximum_columns = 8U;
inline constexpr std::size_t maximum_rows = 4U;
inline constexpr float horizontal_inset_dip = 10.0F;
inline constexpr float vertical_inset_dip = 8.0F;
inline constexpr float vertical_reserve_dip = 16.0F;
inline constexpr float gap_dip = 6.0F;
inline constexpr float selection_lift_dip = 2.0F;

struct Rect final {
    float x = 0.0F;
    float y = 0.0F;
    float width = 0.0F;
    float height = 0.0F;

    bool valid() const noexcept {
        return std::isfinite(x) && std::isfinite(y) &&
               std::isfinite(width) && std::isfinite(height) &&
               width > 0.0F && height > 0.0F;
    }

    bool contains(float point_x, float point_y) const noexcept {
        if (!valid() || !std::isfinite(point_x) ||
            !std::isfinite(point_y)) {
            return false;
        }
        const double right =
            static_cast<double>(x) + static_cast<double>(width);
        const double bottom =
            static_cast<double>(y) + static_cast<double>(height);
        return static_cast<double>(point_x) >= x &&
               static_cast<double>(point_y) >= y &&
               static_cast<double>(point_x) < right &&
               static_cast<double>(point_y) < bottom;
    }
};

inline std::size_t align_to_row(
    std::size_t value,
    std::size_t columns) noexcept {
    columns = std::max<std::size_t>(1U, columns);
    return value - value % columns;
}

inline std::size_t saturating_add(
    std::size_t left,
    std::size_t right) noexcept {
    const auto maximum = std::numeric_limits<std::size_t>::max();
    return right > maximum - left ? maximum : left + right;
}

inline std::size_t row_shift(
    std::size_t distance,
    std::size_t columns) noexcept {
    if (distance == 0U) {
        return 0U;
    }
    columns = std::max<std::size_t>(1U, columns);
    const auto rows = 1U + (distance - 1U) / columns;
    const auto maximum = std::numeric_limits<std::size_t>::max();
    return rows > maximum / columns
               ? maximum
               : rows * columns;
}

inline std::size_t initial_window_first(
    std::size_t selected,
    std::size_t album_count,
    std::size_t columns,
    std::size_t rows) noexcept {
    if (album_count == 0U || selected >= album_count) {
        return 0U;
    }
    columns = std::max<std::size_t>(1U, columns);
    rows = std::max<std::size_t>(1U, rows);
    const auto selected_grid_row = selected / columns;
    const auto rows_before = rows / 2U;
    const auto first_grid_row =
        selected_grid_row > rows_before
            ? selected_grid_row - rows_before
            : 0U;
    return first_grid_row * columns;
}

// Keeps the existing row-aligned window until the selection leaves it. Once
// it does, only the minimum whole number of grid rows is shifted to reveal
// the new selection. The final row may be partial; preserving row alignment
// is more stable than recentering the entire wall near the library tail.
inline std::size_t stable_window_first(
    std::size_t previous_first,
    std::size_t selected,
    std::size_t album_count,
    std::size_t columns,
    std::size_t rows) noexcept {
    if (album_count == 0U) {
        return 0U;
    }
    columns = std::clamp<std::size_t>(
        columns, 1U, maximum_columns);
    rows = std::clamp<std::size_t>(
        rows,
        1U,
        std::min(
            maximum_rows,
            maximum_visible_covers / columns));
    const auto capacity = columns * rows;
    if (album_count <= capacity) {
        return 0U;
    }

    const auto last_row_first =
        ((album_count - 1U) / columns) * columns;
    std::size_t first = 0U;
    if (previous_first == no_album) {
        first = initial_window_first(
            selected, album_count, columns, rows);
    } else {
        first = align_to_row(
            std::min(previous_first, last_row_first),
            columns);
    }
    if (selected >= album_count) {
        return first;
    }

    const auto available = album_count - first;
    const auto visible =
        std::min<std::size_t>(capacity, available);
    const auto end = first + visible;
    if (selected < first) {
        const auto shift =
            row_shift(first - selected, columns);
        first = shift >= first ? 0U : first - shift;
    } else if (selected >= end) {
        const auto distance = selected - end + 1U;
        first = std::min(
            saturating_add(
                first, row_shift(distance, columns)),
            last_row_first);
    }
    return align_to_row(first, columns);
}

struct Plan final {
    Rect area{};
    float gap = 0.0F;
    float cell = 0.0F;
    float selection_lift = 0.0F;
    std::size_t columns = 1U;
    std::size_t rows = 1U;
    std::size_t capacity = 0U;
    std::size_t first = 0U;
    std::size_t end = 0U;
    std::size_t selected = no_album;

    bool valid() const noexcept {
        return area.valid() && std::isfinite(gap) && gap >= 0.0F &&
               std::isfinite(cell) && cell > 0.0F &&
               std::isfinite(selection_lift) &&
               selection_lift >= 0.0F &&
               columns >= 1U && columns <= maximum_columns &&
               rows >= 1U && rows <= maximum_rows &&
               capacity == columns * rows &&
               capacity <= maximum_visible_covers &&
               first <= end;
    }

    std::size_t visible_count() const noexcept {
        return end >= first ? end - first : 0U;
    }

    std::size_t row_at(std::size_t item) const noexcept {
        return item < visible_count() ? first + item : no_album;
    }

    std::size_t item_for_row(std::size_t row) const noexcept {
        return row >= first && row < end
                   ? row - first
                   : no_album;
    }

    std::size_t selected_item() const noexcept {
        return item_for_row(selected);
    }

    Rect cell_bounds_at(
        std::size_t item,
        bool apply_selection_lift = true) const noexcept {
        if (!valid() || item >= visible_count()) {
            return {};
        }
        const auto column = item % columns;
        const auto line = item / columns;
        Rect result{
            area.x +
                static_cast<float>(column) * (cell + gap),
            area.y +
                static_cast<float>(line) * (cell + gap),
            cell,
            cell};
        if (apply_selection_lift &&
            row_at(item) == selected) {
            result.y -= selection_lift;
        }
        return result;
    }

    Rect bounds_for_row(
        std::size_t row,
        bool apply_selection_lift = true) const noexcept {
        const auto item = item_for_row(row);
        return item == no_album
                   ? Rect{}
                   : cell_bounds_at(item, apply_selection_lift);
    }

    // Paint every nonselected cell in source order, then the selected cell.
    // The mapping is arithmetic and performs no temporary allocation.
    std::size_t paint_item_at(
        std::size_t paint_index) const noexcept {
        const auto count = visible_count();
        if (paint_index >= count) {
            return no_album;
        }
        const auto selected_index = selected_item();
        if (selected_index == no_album) {
            return paint_index;
        }
        if (paint_index + 1U == count) {
            return selected_index;
        }
        return paint_index < selected_index
                   ? paint_index
                   : paint_index + 1U;
    }

    std::size_t paint_row_at(
        std::size_t paint_index) const noexcept {
        const auto item = paint_item_at(paint_index);
        return item == no_album ? no_album : row_at(item);
    }

    // The selected cell is topmost and wins first when its lifted bounds
    // overlap another cell's cast shadow.
    std::size_t hit_row(float x, float y) const noexcept {
        const auto selected_index = selected_item();
        if (selected_index != no_album &&
            cell_bounds_at(selected_index).contains(x, y)) {
            return selected;
        }
        for (std::size_t item = 0U;
             item < visible_count();
             ++item) {
            if (item != selected_index &&
                cell_bounds_at(item).contains(x, y)) {
                return row_at(item);
            }
        }
        return no_album;
    }
};

inline float safe_coordinate(float value) noexcept {
    return std::isfinite(value) ? value : 0.0F;
}

inline float safe_extent(float value) noexcept {
    return std::isfinite(value) && value > 0.0F ? value : 0.0F;
}

inline Plan calculate(
    float stage_x,
    float stage_y,
    float stage_width,
    float stage_height,
    int dpi_percent,
    std::size_t album_count,
    std::size_t selected,
    std::size_t previous_first = no_album) noexcept {
    stage_x = safe_coordinate(stage_x);
    stage_y = safe_coordinate(stage_y);
    stage_width = safe_extent(stage_width);
    stage_height = safe_extent(stage_height);
    const float scale = visual_style::dpi_scale(dpi_percent);
    const auto metrics = artwork_size_policy::stage_metrics(
        RenderMode::mosaic_wall,
        stage_width,
        stage_height,
        scale);

    Plan result;
    result.columns = std::clamp<std::size_t>(
        metrics.columns, 1U, maximum_columns);
    result.rows = std::clamp<std::size_t>(
        metrics.rows,
        1U,
        std::min(
            maximum_rows,
            maximum_visible_covers / result.columns));
    result.capacity = result.columns * result.rows;
    result.gap = gap_dip * scale;
    result.cell =
        std::isfinite(metrics.cover_extent_px) &&
                metrics.cover_extent_px > 0.0
            ? static_cast<float>(metrics.cover_extent_px)
            : 0.0F;
    const float content_height = std::max(
        0.0F, stage_height - vertical_reserve_dip * scale);
    result.area = {
        stage_x + horizontal_inset_dip * scale,
        visual_style::artwork_content_y(
            RenderMode::mosaic_wall,
            stage_y,
            stage_height,
            content_height,
            dpi_percent),
        std::max(
            0.0F,
            stage_width - horizontal_inset_dip * 2.0F * scale),
        content_height};
    result.selection_lift = std::max(
        0.0F,
        std::min(
            {selection_lift_dip * scale,
             result.gap * 0.35F,
             result.cell * 0.03F}));
    result.selected =
        selected < album_count ? selected : no_album;
    result.first = stable_window_first(
        previous_first,
        result.selected,
        album_count,
        result.columns,
        result.rows);
    if (result.first < album_count) {
        result.end = result.first +
            std::min<std::size_t>(
                result.capacity,
                album_count - result.first);
    } else {
        result.first = 0U;
        result.end = 0U;
    }
    return result;
}

} // namespace samuel::library_visualizer::mosaic_policy
