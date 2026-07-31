// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include <algorithm>
#include <cstdint>
#include <limits>

namespace samuel::library_visualizer::raster_animation_pacing {

inline constexpr std::uint32_t maximum_presentation_rate_hz = 30U;
inline constexpr std::uint32_t presentation_interval_ms =
    (1'000U + maximum_presentation_rate_hz - 1U) /
    maximum_presentation_rate_hz;
inline constexpr std::uint32_t transition_interval_ms = 16U;
inline constexpr std::uint32_t minimum_timer_interval_ms = 1U;
inline constexpr std::uint32_t maximum_idle_interval_ms = 100U;
inline constexpr std::uint32_t minimum_source_delay_ms = 20U;
inline constexpr std::uint32_t maximum_source_delay_ms = 10'000U;
inline constexpr std::uint32_t maximum_frame_count = 4'096U;

struct State {
    std::uint64_t source_due_ms = 0U;
    std::uint64_t presentation_due_ms = 0U;
    std::uint64_t cycle_duration_ms = 0U;
    std::uint32_t frame_count = 0U;
    std::uint32_t source_frame = 0U;
    std::uint32_t presented_frame = 0U;
    bool active = false;
};

struct TickDecision {
    bool present = false;
    std::uint32_t frames_to_advance = 0U;
    std::uint32_t source_steps = 0U;
    std::uint64_t skipped_cycles = 0U;
};

inline constexpr std::uint32_t normalize_delay(
    std::uint32_t delay_ms) noexcept {
    return std::clamp(
        delay_ms,
        minimum_source_delay_ms,
        maximum_source_delay_ms);
}

inline constexpr std::uint64_t saturating_add(
    std::uint64_t base,
    std::uint64_t increment) noexcept {
    const auto maximum =
        (std::numeric_limits<std::uint64_t>::max)();
    return increment > maximum - base
               ? maximum
               : base + increment;
}

inline void reset(State& state) noexcept {
    state = {};
}

template <typename DelayAt>
bool start(
    State& state,
    std::uint64_t now_ms,
    std::uint32_t frame_count,
    std::uint32_t current_frame,
    DelayAt&& delay_at) noexcept {
    reset(state);
    if (frame_count <= 1U ||
        frame_count > maximum_frame_count ||
        current_frame >= frame_count) {
        return false;
    }

    std::uint64_t cycle_duration = 0U;
    for (std::uint32_t index = 0U;
         index < frame_count;
         ++index) {
        cycle_duration = saturating_add(
            cycle_duration,
            normalize_delay(
                static_cast<std::uint32_t>(delay_at(index))));
    }
    if (cycle_duration == 0U) {
        return false;
    }

    state.source_due_ms = saturating_add(
        now_ms,
        normalize_delay(
            static_cast<std::uint32_t>(
                delay_at(current_frame))));
    state.presentation_due_ms = saturating_add(
        now_ms, presentation_interval_ms);
    state.cycle_duration_ms = cycle_duration;
    state.frame_count = frame_count;
    state.source_frame = current_frame;
    state.presented_frame = current_frame;
    state.active = true;
    return true;
}

template <typename DelayAt>
TickDecision tick(
    State& state,
    std::uint64_t now_ms,
    DelayAt&& delay_at) noexcept {
    TickDecision decision;
    if (!state.active ||
        state.frame_count <= 1U ||
        state.frame_count > maximum_frame_count ||
        state.source_frame >= state.frame_count ||
        state.presented_frame >= state.frame_count ||
        state.cycle_duration_ms == 0U) {
        reset(state);
        return decision;
    }

    if (now_ms >= state.source_due_ms) {
        const auto lateness = now_ms - state.source_due_ms;
        decision.skipped_cycles =
            lateness / state.cycle_duration_ms;
        if (decision.skipped_cycles > 0U) {
            state.source_due_ms +=
                decision.skipped_cycles *
                state.cycle_duration_ms;
        }

        while (decision.source_steps < state.frame_count &&
               now_ms >= state.source_due_ms) {
            state.source_frame =
                (state.source_frame + 1U) % state.frame_count;
            state.source_due_ms = saturating_add(
                state.source_due_ms,
                normalize_delay(
                    static_cast<std::uint32_t>(
                        delay_at(state.source_frame))));
            ++decision.source_steps;
            if (state.source_due_ms ==
                    (std::numeric_limits<std::uint64_t>::max)() &&
                now_ms == state.source_due_ms) {
                break;
            }
        }
    }

    if (state.source_frame != state.presented_frame &&
        now_ms >= state.presentation_due_ms) {
        decision.present = true;
        decision.frames_to_advance =
            state.source_frame >= state.presented_frame
                ? state.source_frame - state.presented_frame
                : state.frame_count - state.presented_frame +
                      state.source_frame;
        state.presented_frame = state.source_frame;
        state.presentation_due_ms = saturating_add(
            now_ms, presentation_interval_ms);
    }
    return decision;
}

inline constexpr std::uint32_t timer_interval(
    bool transition_active,
    bool media_active,
    std::uint64_t now_ms,
    const State& state) noexcept {
    if (transition_active) {
        return transition_interval_ms;
    }
    if (!media_active || !state.active) {
        return 0U;
    }
    const std::uint64_t target_due =
        state.source_frame != state.presented_frame
            ? state.presentation_due_ms
            : (std::max)(
                  state.source_due_ms,
                  state.presentation_due_ms);
    const std::uint64_t remaining =
        target_due > now_ms
            ? target_due - now_ms
            : 0U;
    return static_cast<std::uint32_t>(
        std::clamp<std::uint64_t>(
            remaining,
            minimum_timer_interval_ms,
            maximum_idle_interval_ms));
}

} // namespace samuel::library_visualizer::raster_animation_pacing
