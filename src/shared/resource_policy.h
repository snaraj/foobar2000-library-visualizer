// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace samuel::library_visualizer::resource_policy {

inline constexpr std::uint64_t maximum_buffered_pixels = 16000000ULL;
inline constexpr std::int64_t maximum_window_dimension = 32768;
inline constexpr std::uint64_t bytes_per_pixel = 4ULL;

enum class SurfaceStrategy {
    reject,
    buffered,
    direct,
};

inline bool pixel_count_within(
    std::uint64_t width,
    std::uint64_t height,
    std::uint64_t budget) noexcept {
    return width > 0U && height > 0U &&
           width <= budget / height;
}

inline SurfaceStrategy surface_strategy(
    std::int64_t width,
    std::int64_t height) noexcept {
    if (width <= 0 || height <= 0 ||
        width > maximum_window_dimension ||
        height > maximum_window_dimension) {
        return SurfaceStrategy::reject;
    }
    return pixel_count_within(
               static_cast<std::uint64_t>(width),
               static_cast<std::uint64_t>(height),
               maximum_buffered_pixels)
               ? SurfaceStrategy::buffered
               : SurfaceStrategy::direct;
}

inline std::uint64_t estimated_rgba_bytes(
    std::uint64_t width,
    std::uint64_t height) noexcept {
    if (!pixel_count_within(
            width,
            height,
            std::numeric_limits<std::uint64_t>::max() /
                bytes_per_pixel)) {
        return std::numeric_limits<std::uint64_t>::max();
    }
    return width * height * bytes_per_pixel;
}

inline std::size_t resident_entry_limit(
    std::size_t configured_entries,
    std::size_t configured_megabytes,
    std::uint64_t bytes_per_entry) noexcept {
    configured_entries = std::clamp<std::size_t>(
        configured_entries, 8U, 1024U);
    configured_megabytes = std::clamp<std::size_t>(
        configured_megabytes, 16U, 1024U);
    if (bytes_per_entry == 0U ||
        bytes_per_entry == std::numeric_limits<std::uint64_t>::max()) {
        return 0U;
    }
    const auto bytes =
        static_cast<std::uint64_t>(configured_megabytes) *
        1024ULL * 1024ULL;
    const auto by_memory = static_cast<std::size_t>(
        std::min<std::uint64_t>(
            bytes / bytes_per_entry,
            static_cast<std::uint64_t>(
                std::numeric_limits<std::size_t>::max())));
    return std::min(configured_entries, by_memory);
}

} // namespace samuel::library_visualizer::resource_policy
