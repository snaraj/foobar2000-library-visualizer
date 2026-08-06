// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include "library_configuration.h"

#include <cstdint>

namespace samuel::library_visualizer::configuration_effect_policy {

enum class Invalidation : std::uint8_t {
    none,
    stage,
    table,
    browser,
    full,
};

struct WorkPlan {
    bool changed = false;
    bool invalidate_stage = false;
    bool invalidate_table = false;
    bool invalidate_browser = false;
    bool invalidate_full = false;
    bool sync_render_mode = false;
    bool refresh_follow_target = false;
    bool reload_background_media = false;
    bool update_artwork_budget = false;
    bool rebuild_projection = false;
    bool prepare_album_art = false;
    bool request_album_art_owner = false;
    bool update_timer = false;
    bool reveal_selection = false;
    bool advance_artwork_generation = false;
    bool schedule_artwork = false;
    bool reset_marquee = false;
    bool reset_diagnostics = false;
};

inline constexpr bool empty(const WorkPlan& value) noexcept {
    return !value.changed;
}

inline constexpr void invalidate(
    WorkPlan& plan,
    Invalidation requested) noexcept {
    if (requested == Invalidation::full) {
        plan.invalidate_full = true;
        plan.invalidate_stage = false;
        plan.invalidate_table = false;
        plan.invalidate_browser = false;
    } else if (!plan.invalidate_full && requested == Invalidation::stage) {
        plan.invalidate_stage = true;
    } else if (!plan.invalidate_full && requested == Invalidation::browser) {
        plan.invalidate_browser = true;
        plan.invalidate_table = false;
    } else if (!plan.invalidate_full && requested == Invalidation::table) {
        if (!plan.invalidate_browser) {
            plan.invalidate_table = true;
        }
    }
}

inline WorkPlan classify(
    const LibraryConfiguration& current,
    const LibraryConfiguration& next) noexcept {
    WorkPlan result;
    const auto note = [&result](bool changed) noexcept {
        result.changed = result.changed || changed;
        return changed;
    };
    const auto artwork_change = [&result]() noexcept {
        result.advance_artwork_generation = true;
        result.schedule_artwork = true;
    };

    if (note(current.render_mode != next.render_mode)) {
        result.sync_render_mode = true;
        artwork_change();
        invalidate(result, Invalidation::stage);
    }
    if (note(current.follow_mode != next.follow_mode)) {
        result.refresh_follow_target = true;
    }
    const bool view_changed = note(current.view_mode != next.view_mode);
    const bool sort_changed = note(
        current.sort_direction != next.sort_direction);
    if (view_changed || sort_changed) {
        result.rebuild_projection = true;
        result.reset_marquee = true;
    }
    if (note(current.row_height_dip != next.row_height_dip)) {
        result.reset_marquee = true;
        result.reveal_selection = true;
        artwork_change();
        invalidate(result, Invalidation::table);
    }
    if (note(current.thumbnail_size_dip != next.thumbnail_size_dip)) {
        result.reset_marquee = true;
        result.reveal_selection = true;
        artwork_change();
        invalidate(result, Invalidation::table);
    }
    const bool artwork_region_changed = note(
        current.artwork_region_percent != next.artwork_region_percent);
    const bool artwork_gap_changed = note(
        current.artwork_table_gap_dip !=
        next.artwork_table_gap_dip);
    if (artwork_region_changed || artwork_gap_changed) {
        result.reset_marquee = true;
        result.reveal_selection = true;
        artwork_change();
        invalidate(result, Invalidation::full);
    }
    if (note(current.search_toolbar_height_dip !=
             next.search_toolbar_height_dip)) {
        result.reset_marquee = true;
        result.reveal_selection = true;
        artwork_change();
        invalidate(result, Invalidation::browser);
    }
    const bool single_cover_size_changed = note(
        current.single_cover_size_percent !=
        next.single_cover_size_percent);
    if (single_cover_size_changed &&
        (current.render_mode == RenderMode::single_cover ||
         next.render_mode == RenderMode::single_cover)) {
        invalidate(result, Invalidation::stage);
    }
    const bool border_weight_changed = note(
        current.artwork_border_weight != next.artwork_border_weight);
    const bool shadow_depth_changed = note(
        current.artwork_shadow_depth != next.artwork_shadow_depth);
    const bool border_tone_changed = note(
        current.artwork_border_tone != next.artwork_border_tone);
    if (border_weight_changed || shadow_depth_changed ||
        border_tone_changed) {
        invalidate(result, Invalidation::stage);
    }
    if (note(current.table_column_width_profile !=
             next.table_column_width_profile)) {
        result.reset_marquee = true;
        invalidate(result, Invalidation::table);
    }
    if (note(current.marquee_hover_delay_ms !=
             next.marquee_hover_delay_ms)) {
        result.reset_marquee = true;
        invalidate(result, Invalidation::table);
    }
    if (note(current.overscan_rows != next.overscan_rows)) {
        artwork_change();
        invalidate(result, Invalidation::table);
    }
    if (note(current.prefetch_albums != next.prefetch_albums)) {
        artwork_change();
    }
    const bool cache_entries_changed = note(
        current.artwork_cache_entries != next.artwork_cache_entries);
    const bool cache_megabytes_changed = note(
        current.artwork_cache_megabytes !=
        next.artwork_cache_megabytes);
    if (cache_entries_changed || cache_megabytes_changed) {
        result.update_artwork_budget = true;
        artwork_change();
        invalidate(result, Invalidation::full);
    }
    (void)note(
        current.search_debounce_ms != next.search_debounce_ms);
    if (note(current.show_thumbnails != next.show_thumbnails)) {
        result.reset_marquee = true;
        artwork_change();
        invalidate(result, Invalidation::table);
    }
    const bool show_year_changed = note(
        current.show_year != next.show_year);
    const bool show_track_count_changed = note(
        current.show_track_count != next.show_track_count);
    if (show_year_changed || show_track_count_changed) {
        result.reset_marquee = true;
        invalidate(result, Invalidation::table);
    }
    (void)note(
        current.wrap_cover_navigation != next.wrap_cover_navigation);

    const bool source_changed = note(
        current.background_source != next.background_source);
    const bool path_changed = note(
        current.background_path_utf8 != next.background_path_utf8);
    const bool reduced_motion_changed = note(
        current.background_reduced_motion !=
        next.background_reduced_motion);
    const bool current_custom =
        current.background_source ==
        background_policy::SourceMode::custom_raster;
    const bool next_custom =
        next.background_source ==
        background_policy::SourceMode::custom_raster;
    const bool album_art_relevant = !next_custom;
    if (source_changed || (path_changed && next_custom)) {
        result.reload_background_media = true;
        result.update_timer = true;
        invalidate(result, Invalidation::stage);
    }
    if (reduced_motion_changed && (current_custom || next_custom)) {
        result.update_timer = true;
        invalidate(result, Invalidation::stage);
    }
    if (source_changed && !next_custom) {
        result.prepare_album_art = true;
        result.request_album_art_owner = true;
    }
    if (note(current.background_tint_percent !=
             next.background_tint_percent)) {
        invalidate(result, Invalidation::stage);
    }
    if (note(current.background_scrim_percent !=
             next.background_scrim_percent) &&
        (current_custom || next_custom)) {
        invalidate(result, Invalidation::stage);
    }
    if (note(current.album_art_blur_percent !=
             next.album_art_blur_percent) &&
        album_art_relevant) {
        result.prepare_album_art = true;
        invalidate(result, Invalidation::stage);
    }
    if (note(current.glass_strength_percent !=
             next.glass_strength_percent) &&
        album_art_relevant) {
        invalidate(result, Invalidation::stage);
    }
    if (note(current.console_diagnostics !=
             next.console_diagnostics)) {
        result.reset_diagnostics = true;
    }
    return result;
}

} // namespace samuel::library_visualizer::configuration_effect_policy
