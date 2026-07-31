// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include <algorithm>
#include <cmath>

namespace samuel::library_visualizer::artwork_frame_style {

// Shared geometry for the native Direct2D path and retained GDI+ fallback.
// The policy scales from row thumbnails to a 4K Spotlight cover without
// permitting either DPI or cover size to create an oversized surround.
struct Metrics final {
    float corner_radius = 1.0F;
    float image_inset = 0.5F;
    float shadow_offset = 0.5F;
    float shadow_width = 1.0F;
    float glow_width = 0.5F;
    float edge_width = 0.5F;
    float highlight_width = 0.5F;
    float line_inset = 0.5F;
    bool detailed = false;

    bool valid() const noexcept {
        return std::isfinite(corner_radius) &&
               std::isfinite(image_inset) &&
               std::isfinite(shadow_offset) &&
               std::isfinite(shadow_width) &&
               std::isfinite(glow_width) &&
               std::isfinite(edge_width) &&
               std::isfinite(highlight_width) &&
               std::isfinite(line_inset) &&
               corner_radius >= 0.0F &&
               image_inset >= 0.0F &&
               shadow_offset >= 0.0F &&
               shadow_width > 0.0F &&
               glow_width > 0.0F &&
               edge_width > 0.0F &&
               highlight_width > 0.0F &&
               line_inset >= 0.0F;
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
    const float extent_cap = std::max(0.25F, extent / 12.0F);
    const auto bounded = [extent_cap](
                             float value,
                             float maximum) noexcept {
        return std::clamp(
            value,
            0.25F,
            std::max(
                0.25F,
                std::min(maximum, extent_cap)));
    };

    Metrics output;
    output.corner_radius = bounded(
        extent * 0.014F, unit * 4.5F);
    output.image_inset = bounded(
        extent * 0.006F, unit * 1.65F);
    output.shadow_offset = bounded(
        extent * 0.009F, unit * 3.0F);
    output.shadow_width = bounded(
        extent * 0.017F, unit * 4.0F);
    output.glow_width = bounded(
        extent * 0.009F, unit * 2.5F);
    output.edge_width = bounded(
        extent * 0.005F, unit * 1.35F);
    output.highlight_width = bounded(
        extent * 0.0028F, unit);
    output.line_inset = bounded(
        extent * 0.010F, unit * 2.0F);
    output.detailed = extent >= std::max(48.0F, 32.0F * scale);
    return output;
}

} // namespace samuel::library_visualizer::artwork_frame_style
