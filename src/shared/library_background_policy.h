// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace samuel::library_visualizer::background_policy {

// Persisted values 1 and 2 remain stable. Raw value 0 is a retired legacy
// source and normalizes to album artwork at every boundary.
enum class SourceMode : std::int32_t {
    custom_raster = 1,
    album_art_backdrop = 2,
};

struct CompositionPlan {
    SourceMode source = SourceMode::album_art_backdrop;
    bool draw_custom_raster = false;
    bool draw_album_art = true;
    std::uint8_t tint_alpha = 0U;
    std::uint8_t scrim_alpha = 0U;
    std::uint8_t glass_alpha = 0U;
};

inline std::int32_t normalize_percent(std::int64_t value) noexcept {
    return static_cast<std::int32_t>(
        std::clamp<std::int64_t>(value, 0, 100));
}

inline SourceMode normalize_source_mode(std::int64_t value) noexcept {
    if (value ==
        static_cast<std::int64_t>(SourceMode::custom_raster)) {
        return SourceMode::custom_raster;
    }
    return SourceMode::album_art_backdrop;
}

inline CompositionPlan compose(
    std::int64_t raw_source,
    bool raster_valid,
    std::int64_t raw_tint_percent,
    std::int64_t raw_scrim_percent,
    std::int64_t raw_glass_percent = 0) noexcept {
    CompositionPlan result;
    result.source = normalize_source_mode(raw_source);
    result.draw_custom_raster =
        result.source == SourceMode::custom_raster && raster_valid;
    result.draw_album_art =
        result.source == SourceMode::album_art_backdrop;
    const auto tint = normalize_percent(raw_tint_percent);
    result.tint_alpha = static_cast<std::uint8_t>(
        std::clamp((tint * 148 + 50) / 100, 0, 148));
    if (result.source == SourceMode::album_art_backdrop) {
        const auto glass = normalize_percent(raw_glass_percent);
        // Even maximum glass retains more than half of the artwork signal.
        result.glass_alpha = static_cast<std::uint8_t>(
            std::clamp((glass * 112 + 50) / 100, 0, 112));
        return result;
    }
    if (!result.draw_custom_raster) {
        // Keep the user's custom-source selection and stored path intact while
        // paint falls back to the clean stage material.
        result.tint_alpha = 0U;
        return result;
    }

    const auto scrim = normalize_percent(raw_scrim_percent);
    // Keep the custom media visible while bounding readability overlays.
    // Tint is capped below opacity; scrim is the explicit readability control.
    result.tint_alpha = static_cast<std::uint8_t>(
        std::clamp((tint * 148 + 50) / 100, 0, 148));
    result.scrim_alpha = static_cast<std::uint8_t>(
        std::clamp((scrim * 184 + 50) / 100, 0, 184));

    return result;
}

inline bool should_animate(
    std::int64_t raw_source,
    bool raster_valid,
    std::size_t frame_count,
    bool reduced_motion,
    bool window_visible) noexcept {
    return normalize_source_mode(raw_source) == SourceMode::custom_raster &&
           raster_valid && frame_count > 1U && !reduced_motion &&
           window_visible;
}

} // namespace samuel::library_visualizer::background_policy
