// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace samuel::library_visualizer::drilldown_policy {

inline constexpr std::size_t no_index =
    std::numeric_limits<std::size_t>::max();

enum class RowKind : std::uint8_t {
    invalid = 0,
    album,
    track,
};

// At most one album is expanded. This keeps visual-row mapping O(1), avoids a
// second projection proportional to the library, and makes the state safe for
// collections containing hundreds of thousands of albums.
struct State {
    std::size_t expanded_album = no_index;
    std::size_t focused_track = no_index;
};

struct VisualRow {
    RowKind kind = RowKind::invalid;
    std::size_t album = no_index;
    std::size_t track = no_index;

    constexpr bool valid() const noexcept {
        return kind != RowKind::invalid && album != no_index;
    }
};

// Horizontal navigation is represented as a value transition so it can be
// exhaustively tested without a window or foobar2000 services. Runtime side
// effects such as artwork generations and selection publication stay in the
// panel integration layer.
struct HorizontalNavigation {
    State state{};
    std::size_t selected_album = no_index;
};

constexpr bool is_expanded(
    const State& state,
    std::size_t album_count) noexcept {
    return state.expanded_album < album_count;
}

constexpr State collapsed() noexcept {
    return {};
}

constexpr State expand(
    std::size_t album,
    std::size_t album_count,
    std::size_t track_count) noexcept {
    if (album >= album_count || track_count == 0U) {
        return {};
    }
    return {album, 0U};
}

constexpr State normalize(
    State state,
    std::size_t album_count,
    std::size_t track_count) noexcept {
    if (!is_expanded(state, album_count) || track_count == 0U) {
        return {};
    }
    state.focused_track =
        std::min(state.focused_track, track_count - 1U);
    return state;
}

constexpr HorizontalNavigation navigate_right(
    State state,
    std::size_t selected_album,
    std::size_t album_count,
    std::size_t track_count,
    bool wrap) noexcept {
    if (album_count == 0U) {
        return {};
    }
    if (selected_album >= album_count) {
        selected_album = 0U;
        return {
            expand(selected_album, album_count, track_count),
            selected_album};
    }
    if (is_expanded(state, album_count) &&
        state.expanded_album == selected_album) {
        std::size_t next = selected_album;
        if (selected_album + 1U < album_count) {
            next = selected_album + 1U;
        } else if (wrap) {
            next = 0U;
        }
        return {collapsed(), next};
    }
    return {
        expand(selected_album, album_count, track_count),
        selected_album};
}

constexpr HorizontalNavigation navigate_left(
    State state,
    std::size_t selected_album,
    std::size_t album_count,
    bool wrap) noexcept {
    if (album_count == 0U) {
        return {};
    }
    if (selected_album >= album_count) {
        return {collapsed(), 0U};
    }
    if (is_expanded(state, album_count) &&
        state.expanded_album == selected_album) {
        return {collapsed(), selected_album};
    }
    if (selected_album > 0U) {
        return {collapsed(), selected_album - 1U};
    }
    return {collapsed(), wrap ? album_count - 1U : 0U};
}

constexpr bool is_track_queue_shortcut(
    bool shift,
    bool control,
    bool alt,
    bool enter,
    const State& state,
    std::size_t album_count,
    std::size_t track_count) noexcept {
    return shift && !control && !alt && enter &&
           is_expanded(state, album_count) &&
           state.focused_track < track_count;
}

constexpr std::size_t visual_row_count(
    std::size_t album_count,
    const State& state,
    std::size_t track_count) noexcept {
    if (!is_expanded(state, album_count) || track_count == 0U) {
        return album_count;
    }
    const auto available =
        std::numeric_limits<std::size_t>::max() - album_count;
    return album_count + std::min(track_count, available);
}

constexpr std::size_t album_visual_row(
    std::size_t album,
    std::size_t album_count,
    const State& state,
    std::size_t track_count) noexcept {
    if (album >= album_count) {
        return no_index;
    }
    if (!is_expanded(state, album_count) ||
        track_count == 0U ||
        album <= state.expanded_album) {
        return album;
    }
    const auto available =
        std::numeric_limits<std::size_t>::max() - album;
    return album + std::min(track_count, available);
}

constexpr VisualRow visual_row_at(
    std::size_t visual_row,
    std::size_t album_count,
    const State& state,
    std::size_t track_count) noexcept {
    const auto total =
        visual_row_count(album_count, state, track_count);
    if (visual_row >= total) {
        return {};
    }
    if (!is_expanded(state, album_count) || track_count == 0U) {
        return {RowKind::album, visual_row, no_index};
    }
    if (visual_row <= state.expanded_album) {
        return {RowKind::album, visual_row, no_index};
    }
    const auto first_track = state.expanded_album + 1U;
    const auto relative = visual_row - first_track;
    if (relative < track_count) {
        return {
            RowKind::track,
            state.expanded_album,
            relative};
    }
    return {
        RowKind::album,
        visual_row - track_count,
        no_index};
}

constexpr std::size_t focused_visual_row(
    std::size_t selected_album,
    std::size_t album_count,
    const State& state,
    std::size_t track_count) noexcept {
    if (selected_album >= album_count) {
        return no_index;
    }
    if (is_expanded(state, album_count) &&
        state.expanded_album == selected_album &&
        state.focused_track < track_count) {
        const auto album_row = album_visual_row(
            selected_album, album_count, state, track_count);
        if (album_row ==
            std::numeric_limits<std::size_t>::max()) {
            return no_index;
        }
        const auto remaining =
            std::numeric_limits<std::size_t>::max() - album_row;
        const auto offset = std::min(
            state.focused_track + 1U, remaining);
        return album_row + offset;
    }
    return album_visual_row(
        selected_album, album_count, state, track_count);
}

// Anchors an expanded group so its album header is the first visible row when
// enough content follows it. Near the end of the library the result moves only
// far enough upward to fill the viewport, keeping the header and the maximum
// useful number of child tracks visible without exposing an illegal offset.
constexpr std::size_t expanded_group_first_row(
    std::size_t album_count,
    const State& state,
    std::size_t track_count,
    std::size_t visible_rows) noexcept {
    if (!is_expanded(state, album_count) ||
        track_count == 0U || visible_rows == 0U) {
        return 0U;
    }
    const auto total =
        visual_row_count(album_count, state, track_count);
    const auto maximum_first =
        total > visible_rows ? total - visible_rows : 0U;
    const auto header = album_visual_row(
        state.expanded_album, album_count, state, track_count);
    return header == no_index
               ? 0U
               : std::min(header, maximum_first);
}

constexpr State move_track(
    State state,
    std::int64_t delta,
    std::size_t album_count,
    std::size_t track_count) noexcept {
    state = normalize(state, album_count, track_count);
    if (!is_expanded(state, album_count)) {
        return state;
    }
    if (delta < 0) {
        const auto magnitude =
            delta == std::numeric_limits<std::int64_t>::min()
                ? std::numeric_limits<std::uint64_t>::max()
                : static_cast<std::uint64_t>(-delta);
        state.focused_track =
            magnitude >= state.focused_track
                ? 0U
                : state.focused_track -
                      static_cast<std::size_t>(magnitude);
    } else if (delta > 0) {
        const auto last = track_count - 1U;
        const auto magnitude =
            static_cast<std::uint64_t>(delta);
        const auto remaining = last - state.focused_track;
        state.focused_track =
            magnitude >= remaining
                ? last
                : state.focused_track +
                      static_cast<std::size_t>(magnitude);
    }
    return state;
}

} // namespace samuel::library_visualizer::drilldown_policy
