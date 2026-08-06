// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include "library_types.h"
#include "library_numeric_policy.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace samuel::library_visualizer::virtualization_policy {

struct VirtualWindow {
    std::size_t first_visible = 0;
    std::size_t visible_end = 0;
    std::size_t render_begin = 0;
    std::size_t render_end = 0;

    std::size_t visible_count() const noexcept {
        return visible_end >= first_visible
                   ? visible_end - first_visible
                   : 0U;
    }

    std::size_t render_count() const noexcept {
        return render_end >= render_begin
                   ? render_end - render_begin
                   : 0U;
    }
};

inline std::size_t maximum_first_row(
    std::size_t total_rows,
    std::size_t visible_rows) noexcept {
    if (total_rows == 0U || visible_rows >= total_rows) {
        return 0U;
    }
    return total_rows - visible_rows;
}

inline VirtualWindow calculate(
    std::size_t total_rows,
    std::size_t requested_first,
    std::size_t visible_rows,
    std::size_t overscan_rows) noexcept {
    if (total_rows == 0U || visible_rows == 0U) {
        return {};
    }
    visible_rows = std::min(visible_rows, total_rows);
    const auto first = std::min(
        requested_first,
        maximum_first_row(total_rows, visible_rows));
    const auto visible_remaining = total_rows - first;
    const auto visible_count = std::min(visible_rows, visible_remaining);
    const auto visible_end = first + visible_count;
    const auto before = std::min(overscan_rows, first);
    const auto after = std::min(overscan_rows, total_rows - visible_end);
    return {
        first,
        visible_end,
        first - before,
        visible_end + after};
}


// Builds a bounded presentation window without moving its authoritative
// first row. This is used when paint admits one clipped trailing row while
// navigation remains based on complete rows; reclamping against the larger
// paint capacity would otherwise pull an offscreen row into the viewport at
// the end of the library.
inline VirtualWindow calculate_preserving_first(
    std::size_t total_rows,
    std::size_t requested_first,
    std::size_t visible_rows,
    std::size_t overscan_rows) noexcept {
    if (total_rows == 0U || visible_rows == 0U) {
        return {};
    }
    const auto first = std::min(requested_first, total_rows - 1U);
    const auto visible_count =
        std::min(visible_rows, total_rows - first);
    const auto visible_end = first + visible_count;
    const auto before = std::min(overscan_rows, first);
    const auto after = std::min(overscan_rows, total_rows - visible_end);
    return {
        first,
        visible_end,
        first - before,
        visible_end + after};
}

inline std::size_t scroll_by_rows(
    std::size_t first_row,
    std::size_t total_rows,
    std::size_t visible_rows,
    std::int64_t delta) noexcept {
    const auto maximum = maximum_first_row(total_rows, visible_rows);
    first_row = std::min(first_row, maximum);
    if (delta >= 0) {
        const auto step = static_cast<std::uint64_t>(delta);
        const auto remaining =
            static_cast<std::uint64_t>(maximum - first_row);
        return step >= remaining
                   ? maximum
                   : first_row + static_cast<std::size_t>(step);
    }
    const auto magnitude =
        static_cast<std::uint64_t>(-(delta + 1)) + 1U;
    return magnitude >= static_cast<std::uint64_t>(first_row)
               ? 0U
               : first_row - static_cast<std::size_t>(magnitude);
}

inline std::size_t row_index(
    const VirtualWindow& window,
    std::size_t offset,
    std::size_t total_rows) noexcept {
    if (window.render_begin >= window.render_end ||
        offset >= window.render_count() ||
        window.render_begin >= total_rows) {
        return no_album;
    }
    const auto remaining = total_rows - window.render_begin;
    if (offset >= remaining) {
        return no_album;
    }
    return window.render_begin + offset;
}

inline VirtualWindow prefetch_around(
    std::size_t total_albums,
    std::size_t focused_album,
    std::size_t radius) noexcept {
    if (total_albums == 0U || focused_album >= total_albums) {
        return {};
    }
    const auto begin = focused_album - std::min(radius, focused_album);
    const auto after =
        std::min(radius, total_albums - focused_album - 1U);
    return {
        focused_album,
        focused_album + 1U,
        begin,
        focused_album + 1U + after};
}

} // namespace samuel::library_visualizer::virtualization_policy
