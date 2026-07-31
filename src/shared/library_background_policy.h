// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace samuel::library_visualizer::background_policy {

// Append-only persisted values. Album material remains zero so every legacy
// element keeps the existing artwork-led presentation without migration.
enum class SourceMode : std::int32_t {
    album_material = 0,
    custom_raster = 1,
    album_art_backdrop = 2,
};

struct CompositionPlan {
    SourceMode source = SourceMode::album_material;
    bool draw_custom_raster = false;
    std::uint8_t tint_alpha = 0U;
    std::uint8_t scrim_alpha = 0U;
    std::uint8_t vignette_alpha = 0U;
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
    return value ==
                   static_cast<std::int64_t>(
                       SourceMode::album_art_backdrop)
               ? SourceMode::album_art_backdrop
               : SourceMode::album_material;
}

inline CompositionPlan compose(
    std::int64_t raw_source,
    bool raster_valid,
    std::int64_t raw_tint_percent,
    std::int64_t raw_scrim_percent) noexcept {
    CompositionPlan result;
    result.source = normalize_source_mode(raw_source);
    result.draw_custom_raster =
        result.source == SourceMode::custom_raster && raster_valid;
    if (result.source == SourceMode::album_art_backdrop) {
        return result;
    }
    if (!result.draw_custom_raster) {
        result.source = SourceMode::album_material;
        return result;
    }

    const auto tint = normalize_percent(raw_tint_percent);
    const auto scrim = normalize_percent(raw_scrim_percent);
    // The stage media must remain visible and album art must remain primary.
    // Tint is capped below opacity; scrim is the explicit readability control.
    result.tint_alpha = static_cast<std::uint8_t>(
        std::clamp((tint * 148 + 50) / 100, 0, 148));
    result.scrim_alpha = static_cast<std::uint8_t>(
        std::clamp((scrim * 184 + 50) / 100, 0, 184));
    result.vignette_alpha = static_cast<std::uint8_t>(
        std::clamp(20 + (scrim * 66 + 50) / 100, 20, 86));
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
