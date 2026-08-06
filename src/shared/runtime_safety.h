// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>

namespace samuel::library_visualizer::safety {

// Central policy for values that cross an operating-system, decoder, pointer,
// or serialized-configuration boundary. Keeping these limits in a pure header
// makes the exact production policy available to dependency-free tests.
inline constexpr float k_min_layout_dimension = 1.0f;
inline constexpr float k_max_layout_dimension = 32768.0f;
inline constexpr float k_min_dpi_scale = 0.25f;
inline constexpr float k_max_dpi_scale = 8.0f;

inline constexpr int k_min_button_size_percent = 60;
inline constexpr int k_max_button_size_percent = 180;
inline constexpr int k_min_button_x_percent = -100;
inline constexpr int k_max_button_x_percent = 100;
inline constexpr int k_min_text_size_percent = 60;
inline constexpr int k_max_text_size_percent = 180;
inline constexpr int k_min_progress_size_percent = 60;
inline constexpr int k_max_progress_size_percent = 200;
inline constexpr int k_min_row_height = 20;
inline constexpr int k_max_row_height = 72;
inline constexpr int k_min_header_height = 64;
inline constexpr int k_max_header_height = 240;
inline constexpr int k_min_vertical_offset = -120;
inline constexpr int k_max_vertical_offset = 120;
inline constexpr int k_min_visual_effect_percent = 0;
inline constexpr int k_max_visual_effect_percent = 100;

inline constexpr std::size_t k_max_configuration_bytes = 1024U * 1024U;
inline constexpr std::size_t k_max_media_path_characters = 32767U;
inline constexpr std::size_t k_max_artwork_source_bytes =
    64U * 1024U * 1024U;
inline constexpr std::uint64_t k_max_image_source_bytes =
    512ULL * 1024ULL * 1024ULL;

inline constexpr std::uint32_t k_max_media_dimension = 8192U;
inline constexpr std::size_t k_max_video_frame_bytes =
    160U * 1024U * 1024U;
inline constexpr std::size_t k_max_decoded_gif_bytes =
    256U * 1024U * 1024U;
inline constexpr std::uint32_t k_max_gif_frames = 4096U;
inline constexpr std::uint32_t k_max_gif_property_bytes =
    16U * 1024U * 1024U;

// Back buffers are bounded separately from source media. Large but realistic
// ultrawide bars retain native resolution; pathological square 16K/INT_MAX
// clients render into a proportionally reduced surface and are scaled once.
inline constexpr std::uint32_t k_max_surface_dimension = 16384U;
inline constexpr std::size_t k_max_surface_bytes = 128U * 1024U * 1024U;
inline constexpr std::uint32_t k_max_artwork_dimension = 4096U;
inline constexpr std::size_t k_max_artwork_bytes = 64U * 1024U * 1024U;

inline constexpr std::int64_t k_hns_per_second = 10000000LL;
inline constexpr std::int64_t k_max_schedule_hns =
    24LL * 60LL * 60LL * k_hns_per_second;
inline constexpr double k_max_playback_seconds =
    366.0 * 24.0 * 60.0 * 60.0;

struct SurfaceSize {
    std::uint32_t width = 0;
    std::uint32_t height = 0;

    constexpr bool valid() const noexcept {
        return width > 0 && height > 0;
    }
};

inline int positive_extent(
    std::int64_t start,
    std::int64_t end) noexcept {
    if (end <= start) {
        return 0;
    }
    const std::uint64_t difference =
        static_cast<std::uint64_t>(end) -
        static_cast<std::uint64_t>(start);
    return static_cast<int>(std::min<std::uint64_t>(
        difference,
        static_cast<std::uint64_t>(std::numeric_limits<int>::max())));
}

inline float normalize_layout_dimension(float value) noexcept {
    if (!std::isfinite(value) || value <= 0.0f) {
        return k_min_layout_dimension;
    }
    return std::clamp(
        value, k_min_layout_dimension, k_max_layout_dimension);
}

inline float normalize_dpi_scale(float value) noexcept {
    if (!std::isfinite(value) || value <= 0.0f) {
        return 1.0f;
    }
    return std::clamp(value, k_min_dpi_scale, k_max_dpi_scale);
}

inline int normalize_button_size_percent(int value) noexcept {
    return std::clamp(
        value, k_min_button_size_percent, k_max_button_size_percent);
}

inline int normalize_button_x_percent(int value) noexcept {
    return std::clamp(
        value, k_min_button_x_percent, k_max_button_x_percent);
}

inline int normalize_text_size_percent(int value) noexcept {
    return std::clamp(
        value, k_min_text_size_percent, k_max_text_size_percent);
}

inline int normalize_progress_size_percent(int value) noexcept {
    return std::clamp(
        value,
        k_min_progress_size_percent,
        k_max_progress_size_percent);
}

inline int normalize_visual_effect_percent(int value) noexcept {
    return std::clamp(
        value,
        k_min_visual_effect_percent,
        k_max_visual_effect_percent);
}

inline int normalize_enum(int value, int maximum) noexcept {
    return std::clamp(value, 0, std::max(0, maximum));
}

inline double normalize_playback_seconds(double value) noexcept {
    if (!std::isfinite(value) || value <= 0.0) {
        return 0.0;
    }
    return std::min(value, k_max_playback_seconds);
}

inline bool valid_media_path(std::wstring_view path) noexcept {
    if (path.empty() || path.size() > k_max_media_path_characters) {
        return false;
    }
    const auto separator = [](wchar_t value) noexcept {
        return value == L'\\' || value == L'/';
    };
    // Custom media is a local-file feature. Reject UNC and Win32/NT device
    // namespaces lexically, before any filesystem API can resolve them and
    // trigger remote authentication or device access.
    if ((path.size() >= 2U && separator(path[0]) && separator(path[1])) ||
        (path.size() >= 4U && separator(path[0]) &&
         path[1] == L'?' && path[2] == L'?' && separator(path[3]))) {
        return false;
    }
    // Embedded NULs make classification and Win32 opening disagree. Control
    // characters cannot name a regular Windows file and are rejected too.
    for (const wchar_t character : path) {
        if (character < 32) {
            return false;
        }
    }
    return true;
}

inline bool normalize_media_enabled(
    bool requested,
    std::wstring_view path) noexcept {
    return requested && valid_media_path(path);
}

inline bool valid_artwork_source_bytes(std::size_t bytes) noexcept {
    return bytes > 0 && bytes <= k_max_artwork_source_bytes &&
           bytes <= static_cast<std::size_t>(
                        std::numeric_limits<unsigned int>::max());
}

inline bool valid_image_source_bytes(std::uint64_t bytes) noexcept {
    return bytes > 0 && bytes <= k_max_image_source_bytes;
}

inline bool checked_bgra_bytes(
    std::uint64_t width,
    std::uint64_t height,
    std::uint64_t maximum_dimension,
    std::size_t maximum_bytes,
    std::size_t& bytes) noexcept {
    bytes = 0;
    if (width == 0 || height == 0 ||
        width > maximum_dimension || height > maximum_dimension) {
        return false;
    }
    constexpr std::uint64_t bytes_per_pixel = 4;
    if (width > std::numeric_limits<std::uint64_t>::max() /
                    bytes_per_pixel) {
        return false;
    }
    const std::uint64_t row = width * bytes_per_pixel;
    if (height > std::numeric_limits<std::uint64_t>::max() / row) {
        return false;
    }
    const std::uint64_t total = row * height;
    if (total == 0 ||
        total > maximum_bytes ||
        total > std::numeric_limits<std::size_t>::max()) {
        return false;
    }
    bytes = static_cast<std::size_t>(total);
    return true;
}

inline bool checked_media_frame_bytes(
    std::uint64_t width,
    std::uint64_t height,
    std::size_t& bytes) noexcept {
    return checked_bgra_bytes(
        width,
        height,
        k_max_media_dimension,
        k_max_video_frame_bytes,
        bytes);
}

inline bool checked_gif_retained_bytes(
    std::uint64_t width,
    std::uint64_t height,
    std::uint64_t frame_count,
    std::size_t& bytes) noexcept {
    bytes = 0;
    if (frame_count == 0 || frame_count > k_max_gif_frames) {
        return false;
    }
    std::size_t frame_bytes = 0;
    if (!checked_bgra_bytes(
            width,
            height,
            k_max_media_dimension,
            k_max_decoded_gif_bytes,
            frame_bytes) ||
        frame_count > k_max_decoded_gif_bytes / frame_bytes) {
        return false;
    }
    bytes = frame_bytes * static_cast<std::size_t>(frame_count);
    return true;
}

inline SurfaceSize bounded_surface_size(
    std::int64_t requested_width,
    std::int64_t requested_height) noexcept {
    const auto bounded = [](
                             std::int64_t width_value,
                             std::int64_t height_value,
                             std::uint32_t maximum_dimension,
                             std::size_t maximum_bytes) noexcept {
        SurfaceSize empty;
        if (width_value <= 0 || height_value <= 0) {
            return empty;
        }

        const long double width = static_cast<long double>(width_value);
        const long double height = static_cast<long double>(height_value);
        const long double max_pixels =
            static_cast<long double>(maximum_bytes / 4U);
        const long double requested_pixels = width * height;
        long double scale = 1.0L;
        scale = std::min(
            scale, static_cast<long double>(maximum_dimension) / width);
        scale = std::min(
            scale, static_cast<long double>(maximum_dimension) / height);
        if (requested_pixels > max_pixels) {
            scale =
                std::min(scale, std::sqrt(max_pixels / requested_pixels));
        }
        if (!(scale > 0.0L) || !std::isfinite(scale)) {
            return empty;
        }

        SurfaceSize result{
            static_cast<std::uint32_t>(
                std::max(1.0L, std::floor(width * scale))),
            static_cast<std::uint32_t>(
                std::max(1.0L, std::floor(height * scale)))};
        std::size_t bytes = 0;
        if (!checked_bgra_bytes(
                result.width,
                result.height,
                maximum_dimension,
                maximum_bytes,
                bytes)) {
            return empty;
        }
        return result;
    };
    return bounded(
        requested_width,
        requested_height,
        k_max_surface_dimension,
        k_max_surface_bytes);
}

inline SurfaceSize bounded_media_bitmap_size(
    std::int64_t requested_width,
    std::int64_t requested_height) noexcept {
    if (requested_width <= 0 || requested_height <= 0) {
        return {};
    }
    const long double width = static_cast<long double>(requested_width);
    const long double height = static_cast<long double>(requested_height);
    const long double max_pixels =
        static_cast<long double>(k_max_video_frame_bytes / 4U);
    long double scale = std::min(
        {1.0L,
         static_cast<long double>(k_max_media_dimension) / width,
         static_cast<long double>(k_max_media_dimension) / height});
    if (width * height > max_pixels) {
        scale = std::min(scale, std::sqrt(max_pixels / (width * height)));
    }
    if (!(scale > 0.0L) || !std::isfinite(scale)) {
        return {};
    }
    SurfaceSize result{
        static_cast<std::uint32_t>(
            std::max(1.0L, std::floor(width * scale))),
        static_cast<std::uint32_t>(
            std::max(1.0L, std::floor(height * scale)))};
    std::size_t bytes = 0;
    return checked_media_frame_bytes(result.width, result.height, bytes)
               ? result
               : SurfaceSize{};
}

inline SurfaceSize bounded_artwork_size(
    std::int64_t requested_width,
    std::int64_t requested_height) noexcept {
    if (requested_width <= 0 || requested_height <= 0) {
        return {};
    }

    const long double width =
        static_cast<long double>(requested_width);
    const long double height =
        static_cast<long double>(requested_height);
    const long double max_pixels =
        static_cast<long double>(k_max_artwork_bytes / 4U);
    const long double requested_pixels = width * height;
    long double scale = 1.0L;
    scale = std::min(
        scale,
        static_cast<long double>(k_max_artwork_dimension) / width);
    scale = std::min(
        scale,
        static_cast<long double>(k_max_artwork_dimension) / height);
    if (requested_pixels > max_pixels) {
        scale = std::min(scale, std::sqrt(max_pixels / requested_pixels));
    }
    if (!(scale > 0.0L) || !std::isfinite(scale)) {
        return {};
    }

    SurfaceSize result{
        static_cast<std::uint32_t>(
            std::max(1.0L, std::floor(width * scale))),
        static_cast<std::uint32_t>(
            std::max(1.0L, std::floor(height * scale)))};
    std::size_t bytes = 0;
    if (!checked_bgra_bytes(
            result.width,
            result.height,
            k_max_artwork_dimension,
            k_max_artwork_bytes,
            bytes)) {
        return {};
    }
    return result;
}

inline std::int64_t normalize_frame_duration_hns(
    std::int64_t value) noexcept {
    // 1 ms avoids a CPU-spinning malformed stream; 10 seconds permits
    // intentionally sparse animation while keeping the worker responsive.
    constexpr std::int64_t minimum = 10000LL;
    constexpr std::int64_t maximum = 10LL * k_hns_per_second;
    return std::clamp(value, minimum, maximum);
}

inline std::int64_t relative_timestamp_hns(
    std::int64_t timestamp,
    std::int64_t origin) noexcept {
    if (timestamp <= origin) {
        return 0;
    }
    const std::uint64_t difference =
        static_cast<std::uint64_t>(timestamp) -
        static_cast<std::uint64_t>(origin);
    return static_cast<std::int64_t>(std::min<std::uint64_t>(
        difference, static_cast<std::uint64_t>(k_max_schedule_hns)));
}

inline std::int64_t saturated_schedule_sum_hns(
    std::int64_t first,
    std::int64_t second) noexcept {
    first = std::clamp<std::int64_t>(first, 0, k_max_schedule_hns);
    second = std::clamp<std::int64_t>(second, 0, k_max_schedule_hns);
    return first > k_max_schedule_hns - second
               ? k_max_schedule_hns
               : first + second;
}

inline std::int64_t hns_to_nanoseconds(
    std::int64_t value) noexcept {
    return std::clamp<std::int64_t>(value, 0, k_max_schedule_hns) * 100LL;
}

inline std::uint32_t normalize_gif_delay_ms(
    std::uint64_t centiseconds) noexcept {
    const std::uint64_t milliseconds =
        centiseconds > std::numeric_limits<std::uint64_t>::max() / 10ULL
            ? std::numeric_limits<std::uint64_t>::max()
            : centiseconds * 10ULL;
    return static_cast<std::uint32_t>(
        std::clamp<std::uint64_t>(milliseconds, 20ULL, 10000ULL));
}

inline std::uint32_t normalize_animation_delay_ms(
    std::uint64_t milliseconds) noexcept {
    return static_cast<std::uint32_t>(
        std::clamp<std::uint64_t>(milliseconds, 20ULL, 10000ULL));
}

inline std::size_t next_animation_frame_index(
    std::size_t current,
    std::size_t frame_count) noexcept {
    if (frame_count == 0U || current >= frame_count) {
        return 0U;
    }
    return current + 1U == frame_count ? 0U : current + 1U;
}

inline bool animation_should_run(
    bool playback_active,
    bool element_visible,
    bool media_decoded) noexcept {
    return playback_active && element_visible && media_decoded;
}

inline bool notification_token_matches(
    std::uintptr_t current,
    std::uintptr_t incoming) noexcept {
    return current != 0U && incoming == current;
}

} // namespace samuel::library_visualizer::safety
