// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include "library_types.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace samuel::library_visualizer::visual_style {

// Visual-density policy stays independent from GDI+ so the production values
// can be verified across hostile window sizes and DPI values.
inline constexpr int minimum_row_height_dip = 20;
inline constexpr int maximum_row_height_dip = 80;
inline constexpr int row_breathing_percent = 10;
inline constexpr float artwork_top_inset_dip = 8.0f;
inline constexpr float single_cover_horizontal_reserve_dip = 40.0f;
inline constexpr float single_cover_vertical_reserve_dip = 24.0f;
inline constexpr int excess_trailing_space_retention_percent = 15;

struct Color final {
    std::uint8_t alpha = 255U;
    std::uint8_t red = 255U;
    std::uint8_t green = 255U;
    std::uint8_t blue = 255U;
};

inline constexpr Color search_text{
    248U, 247U, 249U, 252U};
inline constexpr Color column_header{
    194U, 225U, 231U, 240U};
inline constexpr Color row_primary{
    250U, 247U, 249U, 253U};
inline constexpr Color row_secondary{
    224U, 218U, 225U, 235U};
inline constexpr std::uint8_t expanded_track_rail_alpha = 88U;
inline constexpr std::uint8_t focused_track_rail_alpha = 232U;
inline constexpr float search_font_size_dip = 10.75f;
inline constexpr float header_font_size_dip = 9.25f;
inline constexpr float row_font_size_dip = 13.50f;
inline constexpr float secondary_font_size_dip = 12.25f;
inline constexpr float details_font_size_dip = 10.50f;

inline int normalize_dpi_percent(int value) noexcept {
    return std::clamp(value, 50, 400);
}

inline int comfortable_row_height_dip(int configured) noexcept {
    const int base = std::clamp(
        configured,
        minimum_row_height_dip,
        maximum_row_height_dip);
    const int extra = std::max(
        1,
        (base * row_breathing_percent + 50) / 100);
    return std::min(maximum_row_height_dip, base + extra);
}

inline float safe_nonnegative(float value) noexcept {
    return std::isfinite(value) && value > 0.0f ? value : 0.0f;
}

inline float dpi_scale(int dpi_percent) noexcept {
    return static_cast<float>(normalize_dpi_percent(dpi_percent)) /
           100.0f;
}

// Tall portrait panels can leave a large width-limited tail below Spotlight
// artwork. Reclaim 85% of only that excess while preserving the 24-DIP
// vertical reserve used by the renderer. Height-limited and alternate modes
// remain unchanged, as do malformed/tiny inputs.
inline int compact_artwork_region_height_px(
    RenderMode mode,
    int panel_width_px,
    int requested_height_px,
    int dpi_percent) noexcept {
    const int width = std::max(0, panel_width_px);
    const int requested = std::max(0, requested_height_px);
    if (mode != RenderMode::single_cover ||
        width == 0 || requested == 0) {
        return requested;
    }

    const float scale = dpi_scale(dpi_percent);
    const float horizontal_reserve =
        single_cover_horizontal_reserve_dip * scale;
    const float vertical_reserve =
        single_cover_vertical_reserve_dip * scale;
    const float content_height = std::max(
        0.0f,
        std::min(
            static_cast<float>(width) - horizontal_reserve,
            static_cast<float>(requested) - vertical_reserve));
    const float free_space = std::max(
        0.0f,
        static_cast<float>(requested) - content_height);
    const float minimum_free_space = std::min(
        static_cast<float>(requested),
        vertical_reserve);
    const float excess =
        std::max(0.0f, free_space - minimum_free_space);
    const float compact = std::min(
        static_cast<float>(requested),
        content_height + minimum_free_space +
            excess *
                static_cast<float>(
                    excess_trailing_space_retention_percent) /
                100.0f);
    if (!std::isfinite(compact) || compact <= 0.0f) {
        return 0;
    }
    return std::clamp(
        static_cast<int>(std::lround(compact)),
        1,
        requested);
}

// All five modes use the same top-biased content origin. Shelf retains its
// baseline below the covers; binder/mosaic retain their internal layouts.
// The helper clamps the inset to remaining space, so tiny panels never push
// content outside the stage.
inline float artwork_content_y(
    RenderMode mode,
    float stage_y,
    float stage_height,
    float content_height,
    int dpi_percent) noexcept {
    (void)mode;
    stage_y = std::isfinite(stage_y) ? stage_y : 0.0f;
    stage_height = safe_nonnegative(stage_height);
    content_height = std::min(
        safe_nonnegative(content_height),
        stage_height);
    const float free_space =
        std::max(0.0f, stage_height - content_height);
    const float inset = std::min(
        free_space,
        artwork_top_inset_dip * dpi_scale(dpi_percent));
    return stage_y + inset;
}

inline bool valid(Color value) noexcept {
    return value.alpha > 0U &&
           (value.red > 0U || value.green > 0U || value.blue > 0U);
}

} // namespace samuel::library_visualizer::visual_style
