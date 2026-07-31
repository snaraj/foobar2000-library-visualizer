// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include "library_configuration.h"
#include "library_numeric_policy.h"
#include "library_types.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace samuel::library_visualizer::render_mode_state {

enum class NavigationDirection : std::int32_t {
    none = 0,
    previous = -1,
    next = 1,
};

struct ModePolicy {
    std::size_t maximum_visible_covers;
    std::size_t prefetch_radius;
    bool animated;
    bool supports_direct_manipulation;
};

inline ModePolicy policy(RenderMode mode) noexcept {
    switch (configuration_policy::normalize_render_mode(
        static_cast<std::int32_t>(mode))) {
    case RenderMode::single_cover:
        return {1U, 1U, false, true};
    case RenderMode::binder_flip:
        return {4U, 4U, true, true};
    case RenderMode::cover_flow:
        return {7U, 7U, true, true};
    case RenderMode::shelf:
        return {24U, 16U, true, true};
    case RenderMode::mosaic_wall:
        return {64U, 48U, false, true};
    }
    return {1U, 1U, false, true};
}

struct State {
    RenderMode mode = RenderMode::single_cover;
    std::size_t focused_album = no_album;
    std::size_t transition_from = no_album;
    std::size_t transition_to = no_album;
    float transition_progress = 1.0f;
    NavigationDirection direction = NavigationDirection::none;
    bool transitioning = false;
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
    state.transition_progress = numeric_policy::finite_clamp(
        state.transition_progress, 0.0f, 1.0f, 1.0f);
    if (album_count == 0U) {
        state.focused_album = no_album;
        state.transition_from = no_album;
        state.transition_to = no_album;
        state.transition_progress = 1.0f;
        state.direction = NavigationDirection::none;
        state.transitioning = false;
        return state;
    }
    if (state.focused_album >= album_count) {
        state.focused_album = 0U;
    }
    if (state.transition_from >= album_count ||
        state.transition_to >= album_count ||
        state.transition_progress >= 1.0f) {
        state.transition_from = state.focused_album;
        state.transition_to = state.focused_album;
        state.transition_progress = 1.0f;
        state.direction = NavigationDirection::none;
        state.transitioning = false;
    }
    return state;
}

inline State navigate(
    State state,
    std::size_t album_count,
    std::int64_t delta,
    bool wrap,
    bool animate) noexcept {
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
    state.transition_from = previous;
    state.transition_to = next;
    state.transition_progress =
        animate && policy(state.mode).animated ? 0.0f : 1.0f;
    state.direction =
        delta < 0 ? NavigationDirection::previous
                  : NavigationDirection::next;
    state.transitioning = state.transition_progress < 1.0f;
    if (state.generation != std::numeric_limits<std::uint64_t>::max()) {
        ++state.generation;
    }
    return normalize(state, album_count);
}

inline State advance(
    State state,
    std::size_t album_count,
    float progress_delta) noexcept {
    state = normalize(state, album_count);
    if (!state.transitioning) {
        return state;
    }
    const auto delta = numeric_policy::finite_clamp(
        progress_delta, 0.0f, 1.0f, 0.0f);
    state.transition_progress = std::min(
        1.0f, state.transition_progress + delta);
    if (state.transition_progress >= 1.0f) {
        state.transitioning = false;
        state.transition_from = state.focused_album;
        state.transition_to = state.focused_album;
        state.direction = NavigationDirection::none;
    }
    return state;
}

} // namespace samuel::library_visualizer::render_mode_state
