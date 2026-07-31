// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace samuel::library_visualizer::album_art_backdrop_policy {

inline constexpr int percent_min = 0;
inline constexpr int percent_max = 100;
inline constexpr int default_blur_percent = 40;
inline constexpr int default_opacity_percent = 50;
inline constexpr std::uint32_t working_dimension = 768U;
inline constexpr std::uint64_t working_pixels =
    768ULL * 768ULL;
inline constexpr std::size_t maximum_encoded_bytes =
    64U * 1024U * 1024U;
inline constexpr std::uint32_t maximum_source_edge = 16384U;
inline constexpr std::uint64_t maximum_source_pixels =
    64U * 1024U * 1024U;

constexpr int normalize_percent(int value) noexcept {
    return value < percent_min
               ? percent_min
               : value > percent_max ? percent_max : value;
}

constexpr float opacity(int percent) noexcept {
    return static_cast<float>(normalize_percent(percent)) / 100.0F;
}

constexpr int blur_radius_pixels(int percent) noexcept {
    const int normalized = normalize_percent(percent);
    return normalized == 0
               ? 0
               : 1 + (normalized * 35 + 50) / 100;
}

struct Key {
    std::uint64_t library_generation = 0U;
    // Advances only when selected-album authority changes. It deliberately
    // does not follow the list viewport/view generation: scrolling must not
    // restart an unchanged selected album's derivative.
    std::uint64_t selection_generation = 0U;
    std::uint64_t album_token = 0U;
    std::uint64_t artwork_token = 0U;
    int blur_percent = default_blur_percent;
};

enum class ReplacementState : std::uint8_t {
    none,
    pending,
    deferred,
};

constexpr bool valid(Key key) noexcept {
    return key.library_generation != 0U &&
           key.selection_generation != 0U &&
           key.album_token != 0U &&
           key.artwork_token != 0U &&
           key.blur_percent >= percent_min &&
           key.blur_percent <= percent_max;
}

constexpr bool same(Key left, Key right) noexcept {
    return left.library_generation == right.library_generation &&
           left.selection_generation == right.selection_generation &&
           left.album_token == right.album_token &&
           left.artwork_token == right.artwork_token &&
           left.blur_percent == right.blur_percent;
}

constexpr bool same_authority(
    Key left,
    Key right) noexcept {
    return valid(left) && valid(right) &&
           left.library_generation ==
               right.library_generation &&
           left.selection_generation ==
               right.selection_generation &&
           left.album_token == right.album_token &&
           left.artwork_token == right.artwork_token;
}

// Exact readiness still gates request coalescing and commits. Paint may retain
// the prior blur only while the exact replacement for this same accepted
// selected-album/source authority is pending or visibility-deferred.
constexpr bool presentable(
    Key prepared,
    Key current,
    Key pending,
    ReplacementState state) noexcept {
    if (!valid(prepared) || !valid(current)) {
        return false;
    }
    if (same(prepared, current)) {
        return true;
    }
    if (!same_authority(prepared, current)) {
        return false;
    }
    if (state == ReplacementState::pending) {
        return same(pending, current);
    }
    return state == ReplacementState::deferred;
}

constexpr bool source_size_allowed(
    std::uint32_t width,
    std::uint32_t height) noexcept {
    return width > 0U && height > 0U &&
           width <= maximum_source_edge &&
           height <= maximum_source_edge &&
           static_cast<std::uint64_t>(width) * height <=
               maximum_source_pixels;
}

struct WorkingSize {
    std::uint32_t width = 0U;
    std::uint32_t height = 0U;

    constexpr bool valid() const noexcept {
        return width > 0U && height > 0U &&
               static_cast<std::uint64_t>(width) * height <=
                   working_pixels;
    }
};

constexpr WorkingSize working_size(
    std::uint32_t width,
    std::uint32_t height) noexcept {
    if (!source_size_allowed(width, height)) {
        return {};
    }
    const auto longest = std::max(width, height);
    if (longest <= working_dimension) {
        return {width, height};
    }
    if (width >= height) {
        return {
            working_dimension,
            std::max<std::uint32_t>(
                1U,
                static_cast<std::uint32_t>(
                    (static_cast<std::uint64_t>(height) *
                         working_dimension +
                     width / 2U) /
                    width))};
    }
    return {
        std::max<std::uint32_t>(
            1U,
            static_cast<std::uint32_t>(
                (static_cast<std::uint64_t>(width) *
                     working_dimension +
                 height / 2U) /
                height)),
        working_dimension};
}

} // namespace samuel::library_visualizer::album_art_backdrop_policy
