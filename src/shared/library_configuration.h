// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include "library_types.h"
#include "library_numeric_policy.h"
#include "library_background_policy.h"
#include "album_art_backdrop_policy.h"

#include <cstdint>
#include <string>

namespace samuel::library_visualizer {

namespace configuration_policy {

using numeric_policy::IntRange;

inline constexpr std::int32_t current_version = 5;
inline constexpr std::size_t max_serialized_bytes = 256U * 1024U;
inline constexpr std::size_t max_background_path_bytes = 32767U * 4U;

inline constexpr IntRange row_height_dip{20, 80, 30};
inline constexpr IntRange thumbnail_size_dip{20, 160, 42};
inline constexpr IntRange artwork_region_percent{20, 85, 55};
inline constexpr IntRange artwork_table_gap_dip{0, 96, 0};
inline constexpr IntRange overscan_rows{0, 64, 4};
inline constexpr IntRange prefetch_albums{0, 256, 24};
inline constexpr IntRange artwork_cache_entries{8, 1024, 192};
inline constexpr IntRange artwork_cache_megabytes{16, 1024, 256};
inline constexpr IntRange animation_duration_ms{80, 2000, 360};
inline constexpr IntRange search_debounce_ms{0, 1000, 120};
inline constexpr IntRange background_tint_percent{0, 100, 24};
inline constexpr IntRange background_scrim_percent{0, 100, 34};
inline constexpr IntRange album_art_blur_percent{
    0, 100, album_art_backdrop_policy::default_blur_percent};
inline constexpr IntRange album_art_opacity_percent{
    0, 100, album_art_backdrop_policy::default_opacity_percent};

inline RenderMode normalize_render_mode(std::int64_t value) noexcept {
    if (value < 0 || value >= render_mode_count) {
        return RenderMode::single_cover;
    }
    return static_cast<RenderMode>(value);
}

inline SelectionFollowMode normalize_follow_mode(
    std::int64_t value) noexcept {
    if (value != static_cast<std::int64_t>(
                     SelectionFollowMode::now_playing)) {
        return SelectionFollowMode::library_selection;
    }
    return SelectionFollowMode::now_playing;
}

inline LibraryViewMode normalize_view_mode(std::int64_t value) noexcept {
    if (value < 0 ||
        value >= static_cast<std::int64_t>(library_view_mode_count)) {
        return LibraryViewMode::artist_album_year;
    }
    return static_cast<LibraryViewMode>(value);
}

inline SortDirection normalize_sort_direction(
    std::int64_t value) noexcept {
    return value == static_cast<std::int64_t>(SortDirection::descending)
               ? SortDirection::descending
               : SortDirection::ascending;
}

} // namespace configuration_policy

struct LibraryConfiguration {
    static constexpr std::int32_t current_version =
        configuration_policy::current_version;

    RenderMode render_mode = RenderMode::single_cover;
    SelectionFollowMode follow_mode =
        SelectionFollowMode::library_selection;
    LibraryViewMode view_mode = LibraryViewMode::artist_album_year;
    SortDirection sort_direction = SortDirection::ascending;
    std::int32_t row_height_dip =
        configuration_policy::row_height_dip.fallback;
    std::int32_t thumbnail_size_dip =
        configuration_policy::thumbnail_size_dip.fallback;
    std::int32_t artwork_region_percent =
        configuration_policy::artwork_region_percent.fallback;
    std::int32_t overscan_rows =
        configuration_policy::overscan_rows.fallback;
    std::int32_t prefetch_albums =
        configuration_policy::prefetch_albums.fallback;
    std::int32_t artwork_cache_entries =
        configuration_policy::artwork_cache_entries.fallback;
    std::int32_t artwork_cache_megabytes =
        configuration_policy::artwork_cache_megabytes.fallback;
    std::int32_t animation_duration_ms =
        configuration_policy::animation_duration_ms.fallback;
    std::int32_t search_debounce_ms =
        configuration_policy::search_debounce_ms.fallback;
    bool show_thumbnails = true;
    bool show_year = true;
    bool show_track_count = true;
    bool animation_enabled = true;
    bool wrap_cover_navigation = false;
    // Version 2 append-only field. Version 1 payloads decode to zero.
    std::int32_t artwork_table_gap_dip =
        configuration_policy::artwork_table_gap_dip.fallback;
    // Version 3 append-only fields. Legacy payloads retain album material.
    background_policy::SourceMode background_source =
        background_policy::SourceMode::album_material;
    std::string background_path_utf8;
    std::int32_t background_tint_percent =
        configuration_policy::background_tint_percent.fallback;
    std::int32_t background_scrim_percent =
        configuration_policy::background_scrim_percent.fallback;
    bool background_reduced_motion = false;
    // Version 4 append-only field. Diagnostics are opt-in and write only to
    // foobar2000's in-memory Console through a fixed-memory flood policy.
    bool console_diagnostics = false;
    // Version 5 append-only fields. They are inert until the opt-in album
    // artwork backdrop source is selected.
    std::int32_t album_art_blur_percent =
        configuration_policy::album_art_blur_percent.fallback;
    std::int32_t album_art_opacity_percent =
        configuration_policy::album_art_opacity_percent.fallback;

    void normalize() noexcept {
        using numeric_policy::normalize;
        render_mode = configuration_policy::normalize_render_mode(
            static_cast<std::int32_t>(render_mode));
        follow_mode = configuration_policy::normalize_follow_mode(
            static_cast<std::int32_t>(follow_mode));
        view_mode = configuration_policy::normalize_view_mode(
            static_cast<std::int32_t>(view_mode));
        sort_direction =
            configuration_policy::normalize_sort_direction(
                static_cast<std::int32_t>(sort_direction));
        row_height_dip =
            normalize(row_height_dip, configuration_policy::row_height_dip);
        thumbnail_size_dip = normalize(
            thumbnail_size_dip,
            configuration_policy::thumbnail_size_dip);
        artwork_region_percent = normalize(
            artwork_region_percent,
            configuration_policy::artwork_region_percent);
        artwork_table_gap_dip = normalize(
            artwork_table_gap_dip,
            configuration_policy::artwork_table_gap_dip);
        overscan_rows =
            normalize(overscan_rows, configuration_policy::overscan_rows);
        prefetch_albums = normalize(
            prefetch_albums,
            configuration_policy::prefetch_albums);
        artwork_cache_entries = normalize(
            artwork_cache_entries,
            configuration_policy::artwork_cache_entries);
        artwork_cache_megabytes = normalize(
            artwork_cache_megabytes,
            configuration_policy::artwork_cache_megabytes);
        animation_duration_ms = normalize(
            animation_duration_ms,
            configuration_policy::animation_duration_ms);
        search_debounce_ms = normalize(
            search_debounce_ms,
            configuration_policy::search_debounce_ms);
        background_source = background_policy::normalize_source_mode(
            static_cast<std::int32_t>(background_source));
        background_tint_percent = normalize(
            background_tint_percent,
            configuration_policy::background_tint_percent);
        background_scrim_percent = normalize(
            background_scrim_percent,
            configuration_policy::background_scrim_percent);
        album_art_blur_percent = normalize(
            album_art_blur_percent,
            configuration_policy::album_art_blur_percent);
        album_art_opacity_percent = normalize(
            album_art_opacity_percent,
            configuration_policy::album_art_opacity_percent);
        const auto nul = background_path_utf8.find('\0');
        if (nul != std::string::npos) {
            background_path_utf8.resize(nul);
        }
        if (background_path_utf8.size() >
            configuration_policy::max_background_path_bytes) {
            background_path_utf8.resize(
                configuration_policy::max_background_path_bytes);
        }
    }
};

} // namespace samuel::library_visualizer
