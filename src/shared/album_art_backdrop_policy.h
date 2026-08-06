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
inline constexpr int box_blur_passes = 3;
inline constexpr std::uint32_t working_dimension = 768U;
inline constexpr std::uint64_t working_pixels =
    768ULL * 768ULL;
inline constexpr std::size_t maximum_encoded_bytes =
    64U * 1024U * 1024U;
inline constexpr std::uint32_t maximum_source_edge = 16384U;
inline constexpr std::uint64_t maximum_source_pixels =
    64U * 1024U * 1024U;
// The decoded fallback is copied only from ArtworkCacheRuntime's bounded
// render-class-0 resident. Keep the boundary explicit here so hostile or
// accidentally unbucketed images fail closed before a large allocation.
inline constexpr std::uint32_t maximum_decoded_capture_edge = 2048U;
inline constexpr std::uint64_t maximum_decoded_capture_pixels =
    2048ULL * 2048ULL;

constexpr int normalize_percent(int value) noexcept {
    return value < percent_min
               ? percent_min
               : value > percent_max ? percent_max : value;
}

constexpr int blur_radius_pixels(int percent) noexcept {
    const int normalized = normalize_percent(percent);
    return normalized == 0
               ? 0
               : 1 + (normalized * 35 + 50) / 100;
}

enum class BlurOperation : std::uint8_t {
    none,
    box,
    complete_diffusion,
};

struct BlurPlan final {
    BlurOperation operation = BlurOperation::none;
    int radius_pixels = 0;
    int passes = 0;
};

// Keep every established 1-99% blur exactly stable. The 100% endpoint is an
// explicit infinite-radius limit: one bounded average-color reduction followed
// by one bounded fill. That removes all spatial detail with less worker work
// than another three-pass 768-pixel box blur. Zero remains a true no-op.
constexpr BlurPlan blur_plan(int percent) noexcept {
    const int normalized = normalize_percent(percent);
    if (normalized == 0) {
        return {};
    }
    if (normalized == percent_max) {
        return {BlurOperation::complete_diffusion, 0, 1};
    }
    return {
        BlurOperation::box,
        blur_radius_pixels(normalized),
        box_blur_passes};
}

enum class PresentationMode : std::uint8_t {
    prepared_derivative,
    exact_resident,
    uniform_mean,
};

constexpr PresentationMode presentation_mode(int percent) noexcept {
    const auto operation = blur_plan(percent).operation;
    return operation == BlurOperation::none
               ? PresentationMode::exact_resident
               : operation == BlurOperation::complete_diffusion
                     ? PresentationMode::uniform_mean
                     : PresentationMode::prepared_derivative;
}

enum class PreparationAction : std::uint8_t {
    none,
    request_encoded,
    capture_pixels,
    request_pixels,
};

// Encoded bytes are preferred but optional. A decoded snapshot is admitted
// only after the caller's trailing navigation-settle gate. Both endpoints are
// direct presentation modes and therefore schedule no derivative work.
constexpr PreparationAction preparation_action(
    int blur_percent,
    bool exact_resident_available,
    bool encoded_owner_available,
    bool encoded_owner_failed,
    bool pixel_owner_available,
    bool pixel_capture_allowed,
    bool pixel_owner_failed) noexcept {
    if (presentation_mode(blur_percent) !=
        PresentationMode::prepared_derivative) {
        return PreparationAction::none;
    }
    if (encoded_owner_available && !encoded_owner_failed) {
        return PreparationAction::request_encoded;
    }
    if (pixel_owner_available && !pixel_owner_failed) {
        return PreparationAction::request_pixels;
    }
    if (exact_resident_available && pixel_capture_allowed &&
        !pixel_owner_failed) {
        return PreparationAction::capture_pixels;
    }
    return PreparationAction::none;
}

inline bool diffuse_argb_completely(
    std::uint32_t* pixels,
    std::size_t count) noexcept {
    if (!pixels || count == 0U ||
        static_cast<std::uint64_t>(count) > working_pixels) {
        return false;
    }

    std::uint64_t alpha = 0U;
    std::uint64_t red = 0U;
    std::uint64_t green = 0U;
    std::uint64_t blue = 0U;
    for (std::size_t index = 0U; index < count; ++index) {
        const auto pixel = pixels[index];
        alpha += (pixel >> 24U) & 0xffU;
        red += (pixel >> 16U) & 0xffU;
        green += (pixel >> 8U) & 0xffU;
        blue += pixel & 0xffU;
    }
    const auto divisor = static_cast<std::uint64_t>(count);
    const auto average =
        (static_cast<std::uint32_t>(alpha / divisor) << 24U) |
        (static_cast<std::uint32_t>(red / divisor) << 16U) |
        (static_cast<std::uint32_t>(green / divisor) << 8U) |
        static_cast<std::uint32_t>(blue / divisor);
    std::fill_n(pixels, count, average);
    return true;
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
