// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include "library_configuration.h"

#include <cstdint>

namespace samuel::library_visualizer::configuration_effect_policy {

enum class Effect : std::uint8_t {
    none,
    composition_only,
    album_art_prepare_only,
    full_reconfigure,
};

struct WorkPlan {
    bool invalidate_stage = false;
    bool reload_background_media = false;
    bool update_artwork_budget = false;
    bool rebuild_projection = false;
    bool prepare_album_art = false;
    bool update_timer = false;
};

inline constexpr WorkPlan plan(Effect effect) noexcept {
    switch (effect) {
    case Effect::none:
        return {};
    case Effect::composition_only:
        return {true, false, false, false, false, false};
    case Effect::album_art_prepare_only:
        return {true, false, false, false, true, false};
    case Effect::full_reconfigure:
    default:
        return {true, true, true, true, true, true};
    }
}

inline Effect classify(
    const LibraryConfiguration& current,
    const LibraryConfiguration& next) noexcept {
    const bool same_except_album_art_appearance =
        current.render_mode == next.render_mode &&
        current.follow_mode == next.follow_mode &&
        current.view_mode == next.view_mode &&
        current.sort_direction == next.sort_direction &&
        current.row_height_dip == next.row_height_dip &&
        current.thumbnail_size_dip == next.thumbnail_size_dip &&
        current.artwork_region_percent ==
            next.artwork_region_percent &&
        current.overscan_rows == next.overscan_rows &&
        current.prefetch_albums == next.prefetch_albums &&
        current.artwork_cache_entries == next.artwork_cache_entries &&
        current.artwork_cache_megabytes ==
            next.artwork_cache_megabytes &&
        current.animation_duration_ms == next.animation_duration_ms &&
        current.search_debounce_ms == next.search_debounce_ms &&
        current.show_thumbnails == next.show_thumbnails &&
        current.show_year == next.show_year &&
        current.show_track_count == next.show_track_count &&
        current.animation_enabled == next.animation_enabled &&
        current.wrap_cover_navigation ==
            next.wrap_cover_navigation &&
        current.artwork_table_gap_dip ==
            next.artwork_table_gap_dip &&
        current.background_source == next.background_source &&
        current.background_path_utf8 == next.background_path_utf8 &&
        current.background_tint_percent ==
            next.background_tint_percent &&
        current.background_scrim_percent ==
            next.background_scrim_percent &&
        current.background_reduced_motion ==
            next.background_reduced_motion &&
        current.console_diagnostics == next.console_diagnostics;
    if (!same_except_album_art_appearance) {
        return Effect::full_reconfigure;
    }
    if (current.album_art_blur_percent !=
        next.album_art_blur_percent) {
        return Effect::album_art_prepare_only;
    }
    return current.album_art_opacity_percent !=
                   next.album_art_opacity_percent
               ? Effect::composition_only
               : Effect::none;
}

} // namespace samuel::library_visualizer::configuration_effect_policy
