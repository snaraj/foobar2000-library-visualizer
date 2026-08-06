// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <type_traits>

namespace samuel::library_visualizer::artwork_frame_style {

enum class BorderWeight : std::int32_t {
    off = 0,
    minimal = 1,
    fine = 2,
    defined = 3,
    bold = 4,
    heavy = 5,
    maximum = 6,
};

enum class ShadowDepth : std::int32_t {
    off = 0,
    soft = 1,
    balanced = 2,
    strong = 3,
    deep = 4,
    maximum = 5,
};

enum class BorderTone : std::int32_t {
    album_accent = 0,
    adaptive_contrast = 1,
    bright_neutral = 2,
    dark_neutral = 3,
};

inline constexpr BorderWeight normalize_border_weight(
    std::int64_t value) noexcept {
    if (value < static_cast<std::int64_t>(BorderWeight::off) ||
        value > static_cast<std::int64_t>(
                    BorderWeight::maximum)) {
        return BorderWeight::defined;
    }
    return static_cast<BorderWeight>(
        static_cast<std::int32_t>(value));
}

inline constexpr ShadowDepth normalize_shadow_depth(
    std::int64_t value) noexcept {
    if (value < static_cast<std::int64_t>(ShadowDepth::off) ||
        value > static_cast<std::int64_t>(
                    ShadowDepth::maximum)) {
        return ShadowDepth::balanced;
    }
    return static_cast<ShadowDepth>(
        static_cast<std::int32_t>(value));
}

inline constexpr BorderTone normalize_border_tone(
    std::int64_t value) noexcept {
    if (value < static_cast<std::int64_t>(
                    BorderTone::album_accent) ||
        value > static_cast<std::int64_t>(
                    BorderTone::dark_neutral)) {
        return BorderTone::album_accent;
    }
    return static_cast<BorderTone>(
        static_cast<std::int32_t>(value));
}

// Shared geometry for the native Direct2D path and retained GDI+ fallback.
// The two filled shadow silhouettes approximate a soft cast shadow without
// an effect surface, a blur, or size-dependent work in paint.
struct Metrics final {
    float corner_radius = 1.0F;
    float image_inset = 0.5F;
    float ambient_spread = 0.25F;
    float ambient_offset_y = 0.0F;
    float contact_spread = 0.25F;
    float contact_offset_y = 0.0F;
    float edge_width = 0.5F;
    float selection_halo_spread = 0.25F;
    float selection_halo_width = 0.5F;
    float selection_lift = 0.0F;

    bool valid() const noexcept {
        return std::isfinite(corner_radius) &&
               std::isfinite(image_inset) &&
               std::isfinite(ambient_spread) &&
               std::isfinite(ambient_offset_y) &&
               std::isfinite(contact_spread) &&
               std::isfinite(contact_offset_y) &&
               std::isfinite(edge_width) &&
               std::isfinite(selection_halo_spread) &&
               std::isfinite(selection_halo_width) &&
               std::isfinite(selection_lift) &&
               corner_radius >= 0.0F &&
               image_inset >= 0.0F &&
               ambient_spread >= 0.0F &&
               ambient_offset_y >= 0.0F &&
               contact_spread >= 0.0F &&
               contact_offset_y >= 0.0F &&
               edge_width > 0.0F &&
               selection_halo_spread >= 0.0F &&
               selection_halo_width > 0.0F &&
               selection_lift >= 0.0F;
    }
};

inline Metrics metrics(
    float width,
    float height,
    float dpi_scale) noexcept {
    if (!std::isfinite(width) || !std::isfinite(height) ||
        !std::isfinite(dpi_scale) || width <= 0.0F ||
        height <= 0.0F) {
        return {};
    }
    const float extent = std::max(
        1.0F, std::min(width, height));
    const float scale =
        std::clamp(dpi_scale, 0.25F, 4.0F);
    const float unit = std::max(
        0.25F,
        std::min(
            std::min(scale, 2.0F),
            extent / 28.0F));
    // Three DIPs is half the normal Mosaic gap. Capping the complete
    // spread-plus-offset shadow reach to that value prevents a cover from
    // creating an unbounded surround at 4K while retaining useful depth.
    const float surround_cap = std::max(
        0.25F,
        std::min(extent / 12.0F, 3.0F * scale));
    const auto bounded = [surround_cap](
                             float value,
                             float maximum) noexcept {
        return std::clamp(
            value,
            0.25F,
            std::max(
                0.25F,
                std::min(maximum, surround_cap)));
    };
    const auto bounded_nonnegative = [](
                                         float value,
                                         float maximum) noexcept {
        return std::clamp(
            value, 0.0F, std::max(0.0F, maximum));
    };

    Metrics output;
    output.corner_radius = bounded(
        extent * 0.012F, unit * 3.5F);
    output.image_inset = bounded(
        extent * 0.003F, unit * 0.9F);
    output.ambient_spread = bounded(
        extent * 0.012F, surround_cap * 0.60F);
    output.ambient_offset_y = bounded_nonnegative(
        extent * 0.007F,
        surround_cap - output.ambient_spread);
    output.contact_spread = bounded(
        extent * 0.006F, surround_cap * 0.30F);
    output.contact_offset_y = bounded_nonnegative(
        extent * 0.014F,
        surround_cap - output.contact_spread);
    output.edge_width = bounded(
        extent * 0.0025F, unit * 0.75F);
    output.selection_halo_spread = bounded(
        extent * 0.009F, surround_cap * 0.45F);
    output.selection_halo_width = bounded(
        extent * 0.0045F,
        std::min(
            unit,
            (surround_cap -
             output.selection_halo_spread) *
                2.0F));
    output.selection_lift = bounded_nonnegative(
        extent * 0.006F,
        std::min(2.0F * scale, surround_cap * 0.65F));
    return output;
}

// One resolved value is shared by every visible cover in a stage paint. It
// changes only scalar geometry and alpha values; no preset can require an
// effect surface, bitmap, brush, pen, path, decode, or cache-key variant.
struct FramePlan final {
    Metrics geometry{};
    BorderWeight border_weight = BorderWeight::defined;
    ShadowDepth shadow_depth = ShadowDepth::balanced;
    BorderTone border_tone = BorderTone::album_accent;
    std::uint8_t ambient_alpha = 64U;
    std::uint8_t contact_alpha = 132U;
    std::uint8_t selected_edge_alpha = 232U;
    std::uint8_t unselected_edge_alpha = 96U;
    std::uint8_t selection_halo_alpha = 220U;
    bool draw_ambient_shadow = true;
    bool draw_contact_shadow = true;
    bool draw_edge = true;
    bool draw_selection_halo = true;

    bool valid() const noexcept {
        return geometry.valid() &&
               border_weight == normalize_border_weight(
                                    static_cast<std::int32_t>(
                                        border_weight)) &&
               shadow_depth == normalize_shadow_depth(
                                   static_cast<std::int32_t>(
                                       shadow_depth)) &&
               border_tone == normalize_border_tone(
                                  static_cast<std::int32_t>(
                                      border_tone)) &&
               draw_ambient_shadow == (ambient_alpha != 0U) &&
               draw_contact_shadow == (contact_alpha != 0U) &&
               draw_edge ==
                   (selected_edge_alpha != 0U ||
                    unselected_edge_alpha != 0U) &&
               draw_selection_halo ==
                   (selection_halo_alpha != 0U);
    }
};

static_assert(std::is_trivially_copyable_v<FramePlan>);

namespace detail {

struct BorderPreset final {
    float edge_scale = 1.0F;
    float inset_scale = 1.0F;
    float halo_scale = 1.0F;
    std::uint8_t selected_edge_alpha = 232U;
    std::uint8_t unselected_edge_alpha = 96U;
    std::uint8_t selection_halo_alpha = 220U;
};

inline constexpr BorderPreset border_preset(
    BorderWeight value) noexcept {
    switch (value) {
    case BorderWeight::off:
        return {0.0F, 0.0F, 0.0F, 0U, 0U, 0U};
    case BorderWeight::minimal:
        return {0.50F, 0.75F, 0.65F, 160U, 64U, 150U};
    case BorderWeight::fine:
        return {0.75F, 0.90F, 0.82F, 200U, 80U, 185U};
    case BorderWeight::bold:
        return {1.40F, 1.20F, 1.25F, 244U, 136U, 232U};
    case BorderWeight::heavy:
        return {1.80F, 1.45F, 1.50F, 252U, 176U, 244U};
    case BorderWeight::maximum:
        return {2.25F, 1.75F, 1.75F, 255U, 216U, 255U};
    case BorderWeight::defined:
    default:
        return {};
    }
}

struct ShadowPreset final {
    std::uint8_t ambient_alpha = 64U;
    std::uint8_t contact_alpha = 132U;
};

inline constexpr ShadowPreset shadow_preset(
    ShadowDepth value) noexcept {
    switch (value) {
    case ShadowDepth::off:
        return {0U, 0U};
    case ShadowDepth::soft:
        return {32U, 72U};
    case ShadowDepth::strong:
        return {88U, 168U};
    case ShadowDepth::deep:
        return {112U, 204U};
    case ShadowDepth::maximum:
        return {144U, 232U};
    case ShadowDepth::balanced:
    default:
        return {};
    }
}

inline float resolved_extent(
    float width,
    float height) noexcept {
    return std::isfinite(width) && std::isfinite(height) &&
                   width > 0.0F && height > 0.0F
               ? std::max(1.0F, std::min(width, height))
               : 1.0F;
}

inline float resolved_scale(float value) noexcept {
    return std::isfinite(value) && value > 0.0F
               ? std::clamp(value, 0.25F, 4.0F)
               : 1.0F;
}

inline float scaled_bounded(
    float value,
    float multiplier,
    float minimum,
    float maximum) noexcept {
    const float upper = std::max(minimum, maximum);
    return std::clamp(value * multiplier, minimum, upper);
}

} // namespace detail

inline FramePlan resolve(
    float width,
    float height,
    float dpi_scale,
    BorderWeight border_weight,
    ShadowDepth shadow_depth,
    BorderTone border_tone) noexcept {
    FramePlan output;
    output.geometry = metrics(width, height, dpi_scale);
    output.border_weight = normalize_border_weight(
        static_cast<std::int32_t>(border_weight));
    output.shadow_depth = normalize_shadow_depth(
        static_cast<std::int32_t>(shadow_depth));
    output.border_tone = normalize_border_tone(
        static_cast<std::int32_t>(border_tone));

    const auto border = detail::border_preset(
        output.border_weight);
    output.selected_edge_alpha = border.selected_edge_alpha;
    output.unselected_edge_alpha =
        border.unselected_edge_alpha;
    output.selection_halo_alpha =
        border.selection_halo_alpha;
    output.draw_edge =
        output.selected_edge_alpha != 0U ||
        output.unselected_edge_alpha != 0U;
    output.draw_selection_halo =
        output.selection_halo_alpha != 0U;

    if (output.border_weight == BorderWeight::off) {
        // The retained matte remains behind the image but cannot be visible
        // when the image has no inset. Edge and halo calls are skipped.
        output.geometry.image_inset = 0.0F;
    } else if (output.border_weight != BorderWeight::defined) {
        const float extent =
            detail::resolved_extent(width, height);
        const float scale =
            detail::resolved_scale(dpi_scale);
        const float surround_cap = std::max(
            0.25F,
            std::min(extent / 12.0F, 3.0F * scale));
        output.geometry.edge_width = detail::scaled_bounded(
            output.geometry.edge_width,
            border.edge_scale,
            0.25F,
            surround_cap);
        output.geometry.image_inset = detail::scaled_bounded(
            output.geometry.image_inset,
            border.inset_scale,
            0.0F,
            surround_cap);
        const float halo_width_cap = std::max(
            0.25F,
            2.0F *
                std::max(
                    0.0F,
                    surround_cap * 1.5F -
                        output.geometry.selection_halo_spread));
        output.geometry.selection_halo_width =
            detail::scaled_bounded(
                output.geometry.selection_halo_width,
                border.halo_scale,
                0.25F,
                halo_width_cap);
    }

    const auto shadow = detail::shadow_preset(
        output.shadow_depth);
    output.ambient_alpha = shadow.ambient_alpha;
    output.contact_alpha = shadow.contact_alpha;
    output.draw_ambient_shadow =
        output.ambient_alpha != 0U;
    output.draw_contact_shadow =
        output.contact_alpha != 0U;
    return output;
}

} // namespace samuel::library_visualizer::artwork_frame_style
