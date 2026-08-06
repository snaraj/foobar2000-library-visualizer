// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include "library_configuration.h"
#include "library_types.h"

#include <cstddef>
#include <cstdint>
#include <limits>

namespace samuel::library_visualizer::render_mode_state {

struct ModePolicy {
    std::size_t maximum_visible_covers;
    std::size_t prefetch_radius;
};

inline ModePolicy policy(RenderMode mode) noexcept {
    switch (configuration_policy::normalize_render_mode(
        static_cast<std::int32_t>(mode))) {
    case RenderMode::single_cover:
        return {1U, 1U};
    case RenderMode::mosaic_wall:
        return {64U, 48U};
    }
    return {1U, 1U};
}

struct State {
    RenderMode mode = RenderMode::single_cover;
    std::size_t focused_album = no_album;
    std::uint64_t generation = 0;
};

inline std::size_t move_index(
    std::size_t current,
    std::size_t album_count,
    std::int64_t delta,
    bool wrap) noexcept {
    if (album_count == 0U) {
        return no_album;
    }
    current = current >= album_count ? 0U : current;
    if (delta >= 0) {
        auto step = static_cast<std::uint64_t>(delta);
        if (wrap) {
            step %= static_cast<std::uint64_t>(album_count);
            const auto remaining = album_count - current;
            return step < remaining
                       ? current + static_cast<std::size_t>(step)
                       : static_cast<std::size_t>(
                             step - static_cast<std::uint64_t>(remaining));
        }
        const auto remaining =
            static_cast<std::uint64_t>(album_count - current - 1U);
        return step >= remaining
                   ? album_count - 1U
                   : current + static_cast<std::size_t>(step);
    }

    auto magnitude =
        static_cast<std::uint64_t>(-(delta + 1)) + 1U;
    if (wrap) {
        magnitude %= static_cast<std::uint64_t>(album_count);
        return magnitude <= current
                   ? current - static_cast<std::size_t>(magnitude)
                   : album_count -
                         static_cast<std::size_t>(magnitude - current);
    }
    return magnitude >= static_cast<std::uint64_t>(current)
               ? 0U
               : current - static_cast<std::size_t>(magnitude);
}

inline State normalize(State state, std::size_t album_count) noexcept {
    state.mode = configuration_policy::normalize_render_mode(
        static_cast<std::int32_t>(state.mode));
    if (album_count == 0U) {
        state.focused_album = no_album;
        return state;
    }
    if (state.focused_album >= album_count) {
        state.focused_album = 0U;
    }
    return state;
}

inline State navigate(
    State state,
    std::size_t album_count,
    std::int64_t delta,
    bool wrap) noexcept {
    state = normalize(state, album_count);
    if (album_count == 0U || delta == 0) {
        return state;
    }
    const auto previous = state.focused_album;
    const auto next = move_index(previous, album_count, delta, wrap);
    if (next == previous) {
        return state;
    }
    state.focused_album = next;
    if (state.generation != std::numeric_limits<std::uint64_t>::max()) {
        ++state.generation;
    }
    return normalize(state, album_count);
}

} // namespace samuel::library_visualizer::render_mode_state
