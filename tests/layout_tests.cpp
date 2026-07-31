// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#include "../src/shared/library_configuration.h"
#include "../src/shared/library_configuration_codec.h"
#include "../src/shared/library_configuration_effect_policy.h"
#include "../src/shared/album_art_backdrop_policy.h"
#include "../src/shared/console_diagnostics_policy.h"
#include "../src/shared/library_background_policy.h"
#include "../src/shared/library_model.h"
#include "../src/shared/library_projection_model.h"
#include "../src/shared/library_runtime_policy.h"
#include "../src/shared/gpu_artwork_frame_index.h"
#include "../src/shared/library_stage_policy.h"
#include "../src/shared/library_ui_text.h"
#include "../src/shared/render_mode_state.h"
#include "../src/shared/resource_policy.h"
#include "../src/shared/runtime_track_index.h"
#include "../src/shared/selection_handoff_policy.h"
#include "../src/shared/virtualization_policy.h"
#include "../src/foo_library_visualizer/background_media_types.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <random>
#include <string>
#include <vector>

namespace {

std::uint64_t assertions = 0;
std::uint64_t failures = 0;

void expect(bool condition, const char* message) {
    ++assertions;
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}

bool well_formed_utf16(const std::wstring& value) {
    for (std::size_t index = 0U; index < value.size(); ++index) {
        const auto code = static_cast<std::uint32_t>(value[index]);
        if (code >= 0xD800U && code <= 0xDBFFU) {
            if (index + 1U >= value.size()) {
                return false;
            }
            const auto low =
                static_cast<std::uint32_t>(value[++index]);
            if (low < 0xDC00U || low > 0xDFFFU) {
                return false;
            }
        } else if (code >= 0xDC00U && code <= 0xDFFFU) {
            return false;
        }
    }
    return true;
}

std::vector<samuel::library_visualizer::AlbumInput> make_library(
    std::size_t count) {
    using samuel::library_visualizer::AlbumInput;
    const std::array<const wchar_t*, 4> genres{
        L"Jazz", L"Rock", L"Electronic", L"Soul"};
    std::vector<AlbumInput> values;
    values.reserve(count);
    for (std::size_t index = 0U; index < count; ++index) {
        AlbumInput value;
        value.stable_id = static_cast<std::uint64_t>(index + 1U);
        value.artist =
            L"Artist " + std::to_wstring(index % 997U);
        value.album =
            L"Album " + std::to_wstring(index);
        value.year =
            std::to_wstring(1950U + index % 75U);
        value.genre = genres[index % genres.size()];
        value.folder =
            L"L:\\Music\\" + value.artist + L"\\" + value.album;
        value.track_count =
            static_cast<std::uint32_t>(1U + index % 24U);
        value.total_seconds =
            120.0 * static_cast<double>(value.track_count);
        values.push_back(std::move(value));
    }
    return values;
}

void test_configuration() {
    using namespace samuel::library_visualizer;
    LibraryConfiguration configuration;
    expect(
        configuration.render_mode == RenderMode::single_cover &&
            configuration.follow_mode ==
                SelectionFollowMode::library_selection &&
            configuration.view_mode ==
                LibraryViewMode::artist_album_year,
        "v5 defaults are the requested single-cover selection-following view");

    configuration.render_mode = static_cast<RenderMode>(-999);
    configuration.follow_mode =
        static_cast<SelectionFollowMode>(999);
    configuration.view_mode =
        static_cast<LibraryViewMode>(999);
    configuration.sort_direction =
        static_cast<SortDirection>(999);
    configuration.row_height_dip =
        std::numeric_limits<std::int32_t>::min();
    configuration.thumbnail_size_dip =
        std::numeric_limits<std::int32_t>::max();
    configuration.artwork_region_percent = -5000;
    configuration.overscan_rows = 5000;
    configuration.prefetch_albums = -5000;
    configuration.artwork_cache_entries = 5000;
    configuration.artwork_cache_megabytes = -5000;
    configuration.animation_duration_ms = 5000;
    configuration.search_debounce_ms = -5000;
    configuration.artwork_table_gap_dip = 5000;
    configuration.background_source =
        static_cast<background_policy::SourceMode>(999);
    configuration.background_tint_percent = -5000;
    configuration.background_scrim_percent = 5000;
    configuration.album_art_blur_percent = -5000;
    configuration.album_art_opacity_percent = 5000;
    configuration.background_path_utf8 =
        std::string(
            configuration_policy::max_background_path_bytes + 100U,
            'x');
    configuration.normalize();
    expect(
        configuration.render_mode == RenderMode::single_cover &&
            configuration.follow_mode ==
                SelectionFollowMode::library_selection &&
            configuration.view_mode ==
                LibraryViewMode::artist_album_year &&
            configuration.sort_direction ==
                SortDirection::ascending,
        "invalid enums return to documented defaults");
    expect(
        configuration.row_height_dip == 20 &&
            configuration.thumbnail_size_dip == 160 &&
            configuration.artwork_region_percent == 20 &&
            configuration.overscan_rows == 64 &&
            configuration.prefetch_albums == 0 &&
            configuration.artwork_cache_entries == 1024 &&
            configuration.artwork_cache_megabytes == 16 &&
            configuration.animation_duration_ms == 2000 &&
            configuration.search_debounce_ms == 0 &&
            configuration.artwork_table_gap_dip == 96 &&
            configuration.background_source ==
                background_policy::SourceMode::album_material &&
            configuration.background_tint_percent == 0 &&
            configuration.background_scrim_percent == 100 &&
            configuration.album_art_blur_percent == 0 &&
            configuration.album_art_opacity_percent == 100 &&
            configuration.background_path_utf8.size() ==
                configuration_policy::max_background_path_bytes,
        "all hostile numeric settings clamp to named boundaries");

    configuration.render_mode = RenderMode::binder_flip;
    configuration.follow_mode = SelectionFollowMode::now_playing;
    configuration.view_mode = LibraryViewMode::genre;
    configuration.sort_direction = SortDirection::descending;
    configuration.show_thumbnails = false;
    configuration.wrap_cover_navigation = true;
    configuration.background_source =
        background_policy::SourceMode::custom_raster;
    configuration.background_path_utf8 =
        "L:\\Aesthetic\\stage.gif";
    configuration.background_tint_percent = 45;
    configuration.background_scrim_percent = 55;
    configuration.background_reduced_motion = true;
    configuration.console_diagnostics = true;
    configuration.album_art_blur_percent = 70;
    configuration.album_art_opacity_percent = 80;
    const auto encoded = configuration_codec::encode(configuration);
    LibraryConfiguration decoded;
    expect(
        configuration_codec::decode(
            encoded.data(), encoded.size(), decoded),
        "valid v5 configuration round-trips");
    expect(
        decoded.render_mode == RenderMode::binder_flip &&
            decoded.follow_mode == SelectionFollowMode::now_playing &&
            decoded.view_mode == LibraryViewMode::genre &&
            decoded.sort_direction == SortDirection::descending &&
            !decoded.show_thumbnails &&
            decoded.wrap_cover_navigation &&
            decoded.background_source ==
                background_policy::SourceMode::custom_raster &&
            decoded.background_path_utf8 ==
                "L:\\Aesthetic\\stage.gif" &&
            decoded.background_tint_percent == 45 &&
            decoded.background_scrim_percent == 55 &&
            decoded.background_reduced_motion &&
            decoded.console_diagnostics &&
            decoded.album_art_blur_percent == 70 &&
            decoded.album_art_opacity_percent == 80,
        "round-trip preserves all typed state");

    auto legacy_v4 = encoded;
    legacy_v4.resize(legacy_v4.size() - 8U);
    legacy_v4[0U] = 4U;
    LibraryConfiguration legacy_v4_decoded;
    expect(
        configuration_codec::decode(
            legacy_v4.data(),
            legacy_v4.size(),
            legacy_v4_decoded) &&
            legacy_v4_decoded.console_diagnostics &&
            legacy_v4_decoded.album_art_blur_percent ==
                configuration_policy::
                    album_art_blur_percent.fallback &&
            legacy_v4_decoded.album_art_opacity_percent ==
                configuration_policy::
                    album_art_opacity_percent.fallback,
        "v4 payloads gain inert default artwork-backdrop controls");

    auto legacy_v3 = legacy_v4;
    legacy_v3.pop_back();
    legacy_v3[0U] = 3U;
    LibraryConfiguration legacy_v3_decoded;
    expect(
        configuration_codec::decode(
            legacy_v3.data(),
            legacy_v3.size(),
            legacy_v3_decoded) &&
            !legacy_v3_decoded.console_diagnostics,
        "v3 payloads gain default-off Console diagnostics");

    LibraryConfiguration long_path_configuration;
    long_path_configuration.background_source =
        background_policy::SourceMode::custom_raster;
    long_path_configuration.background_path_utf8 =
        std::string(
            configuration_policy::max_background_path_bytes,
            'x');
    const auto long_path_bytes =
        configuration_codec::encode(long_path_configuration);
    LibraryConfiguration long_path_decoded;
    expect(
        long_path_bytes.size() <=
                configuration_policy::max_serialized_bytes &&
            configuration_codec::decode(
                long_path_bytes.data(),
                long_path_bytes.size(),
                long_path_decoded) &&
            long_path_decoded.background_path_utf8 ==
                long_path_configuration.background_path_utf8,
        "maximum encoded Windows media path round-trips");

    auto legacy_v2 = encoded;
    legacy_v2.resize(65U);
    legacy_v2[0U] = 2U;
    LibraryConfiguration legacy_v2_decoded;
    expect(
        configuration_codec::decode(
            legacy_v2.data(), legacy_v2.size(), legacy_v2_decoded) &&
            legacy_v2_decoded.background_source ==
                background_policy::SourceMode::album_material &&
            legacy_v2_decoded.background_path_utf8.empty() &&
            !legacy_v2_decoded.background_reduced_motion,
        "the stable v2 payload gains the album-material defaults");

    auto legacy_v1 = encoded;
    legacy_v1.resize(61U);
    legacy_v1[0U] = 1U;
    LibraryConfiguration legacy_decoded;
    expect(
        configuration_codec::decode(
            legacy_v1.data(), legacy_v1.size(), legacy_decoded) &&
            legacy_decoded.artwork_table_gap_dip == 0,
        "the stable v1 prefix decodes with the new gap at its default");

    for (std::size_t size = 0U; size < encoded.size(); ++size) {
        LibraryConfiguration truncated;
        expect(
            !configuration_codec::decode(
                encoded.data(), size, truncated),
            "every truncated v5 prefix fails closed");
    }
    std::vector<std::uint8_t> oversized(
        configuration_policy::max_serialized_bytes + 1U, 0xFFU);
    expect(
        !configuration_codec::decode(
            oversized.data(), oversized.size(), decoded),
        "oversized configuration is rejected before allocation");

    std::mt19937_64 random(0x1B4A7E51A11ULL);
    std::array<std::uint8_t, 96> bytes{};
    for (std::size_t iteration = 0U; iteration < 20000U; ++iteration) {
        for (auto& byte : bytes) {
            byte = static_cast<std::uint8_t>(random());
        }
        LibraryConfiguration fuzzed;
        const auto size =
            static_cast<std::size_t>(random() % (bytes.size() + 1U));
        configuration_codec::decode(bytes.data(), size, fuzzed);
        fuzzed.normalize();
        expect(
            fuzzed.row_height_dip >= 20 &&
                fuzzed.row_height_dip <= 80 &&
                fuzzed.artwork_cache_entries >= 8 &&
                fuzzed.artwork_cache_entries <= 1024 &&
                fuzzed.artwork_table_gap_dip >= 0 &&
                fuzzed.artwork_table_gap_dip <= 96 &&
                fuzzed.background_tint_percent >= 0 &&
                fuzzed.background_tint_percent <= 100 &&
                fuzzed.background_scrim_percent >= 0 &&
                fuzzed.background_scrim_percent <= 100 &&
                fuzzed.background_path_utf8.size() <=
                    configuration_policy::max_background_path_bytes,
            "hostile configuration bytes cannot escape numeric bounds");
    }
    expect(
        ui_text::all_fixed_labels_are_ascii(),
        "all fixed panel labels are source-code-page independent ASCII");
    expect(
        !ui_text::should_draw_search_text(L"") &&
            ui_text::should_draw_search_text(L"drake take care"),
        "empty search renders icon-only while entered text remains visible");
}

void test_configuration_effect_policy() {
    using namespace samuel::library_visualizer;
    namespace effects = configuration_effect_policy;

    LibraryConfiguration current;
    current.normalize();
    expect(
        effects::classify(current, current) ==
            effects::Effect::none,
        "identical normalized live configuration is a true no-op");

    auto opacity = current;
    opacity.album_art_opacity_percent = 60;
    opacity.normalize();
    expect(
        effects::classify(current, opacity) ==
            effects::Effect::composition_only,
        "album-art opacity alone is a stage-composition change");

    const auto no_work = effects::plan(effects::Effect::none);
    expect(
        !no_work.invalidate_stage &&
            !no_work.reload_background_media &&
            !no_work.update_artwork_budget &&
            !no_work.rebuild_projection &&
            !no_work.prepare_album_art &&
            !no_work.update_timer,
        "identical live configuration schedules zero work");

    const auto opacity_work =
        effects::plan(effects::Effect::composition_only);
    expect(
        opacity_work.invalidate_stage &&
            !opacity_work.reload_background_media &&
            !opacity_work.update_artwork_budget &&
            !opacity_work.rebuild_projection &&
            !opacity_work.prepare_album_art &&
            !opacity_work.update_timer,
        "opacity-only live configuration schedules stage invalidation only");

    auto blur = current;
    blur.album_art_blur_percent = 50;
    blur.normalize();
    expect(
        effects::classify(current, blur) ==
            effects::Effect::album_art_prepare_only,
        "blur-only live configuration re-prepares the accepted owner only");
    const auto blur_work =
        effects::plan(effects::Effect::album_art_prepare_only);
    expect(
        blur_work.invalidate_stage &&
            !blur_work.reload_background_media &&
            !blur_work.update_artwork_budget &&
            !blur_work.rebuild_projection &&
            blur_work.prepare_album_art &&
            !blur_work.update_timer,
        "blur-only live configuration avoids host art, media, budget, projection, and timer work");
    blur.album_art_opacity_percent = 60;
    blur.normalize();
    expect(
        effects::classify(current, blur) ==
            effects::Effect::album_art_prepare_only,
        "combined blur and opacity remains bounded artwork preparation");

    auto expect_full = [&](auto member, const auto& replacement) {
        auto changed = current;
        changed.*member = replacement;
        changed.normalize();
        expect(
            effects::classify(current, changed) ==
                effects::Effect::full_reconfigure,
            "every non-opacity configuration field retains full classification");
    };
    expect_full(
        &LibraryConfiguration::render_mode,
        RenderMode::binder_flip);
    expect_full(
        &LibraryConfiguration::follow_mode,
        SelectionFollowMode::now_playing);
    expect_full(
        &LibraryConfiguration::view_mode,
        LibraryViewMode::folder_structure);
    expect_full(
        &LibraryConfiguration::sort_direction,
        SortDirection::descending);
    expect_full(&LibraryConfiguration::row_height_dip, 31);
    expect_full(&LibraryConfiguration::thumbnail_size_dip, 43);
    expect_full(&LibraryConfiguration::artwork_region_percent, 56);
    expect_full(&LibraryConfiguration::overscan_rows, 5);
    expect_full(&LibraryConfiguration::prefetch_albums, 25);
    expect_full(&LibraryConfiguration::artwork_cache_entries, 193);
    expect_full(&LibraryConfiguration::artwork_cache_megabytes, 257);
    expect_full(&LibraryConfiguration::animation_duration_ms, 361);
    expect_full(&LibraryConfiguration::search_debounce_ms, 121);
    expect_full(&LibraryConfiguration::show_thumbnails, false);
    expect_full(&LibraryConfiguration::show_year, false);
    expect_full(&LibraryConfiguration::show_track_count, false);
    expect_full(&LibraryConfiguration::animation_enabled, false);
    expect_full(&LibraryConfiguration::wrap_cover_navigation, true);
    expect_full(&LibraryConfiguration::artwork_table_gap_dip, 1);
    expect_full(
        &LibraryConfiguration::background_source,
        background_policy::SourceMode::custom_raster);
    expect_full(
        &LibraryConfiguration::background_path_utf8,
        std::string("C:\\configured.gif"));
    expect_full(&LibraryConfiguration::background_tint_percent, 25);
    expect_full(&LibraryConfiguration::background_scrim_percent, 35);
    expect_full(&LibraryConfiguration::background_reduced_motion, true);
    expect_full(&LibraryConfiguration::console_diagnostics, true);
}

void test_console_diagnostics_policy() {
    using namespace samuel::fb2kui::diagnostics;
    ConsoleDiagnosticsPolicy policy;
    expect(
        !policy.consider(
             false, Event::panel_lifecycle, 0U).emit,
        "disabled diagnostics never emit");

    for (std::uint32_t index = 0U;
         index < ConsoleDiagnosticsPolicy::burst;
         ++index) {
        expect(
            policy.consider(
                true,
                static_cast<Event>(index),
                static_cast<std::uint64_t>(index)).emit,
            "enabled diagnostics preserve the bounded initial burst");
    }
    expect(
        !policy.consider(
             true, Event::background_request, 5U).emit,
        "diagnostic burst exhaustion suppresses additional events");
    expect(
        policy.consider(
            true,
            Event::background_failure,
            ConsoleDiagnosticsPolicy::refill_ms + 5U).emit,
        "one refill interval admits exactly one useful record");
    expect(
        !policy.consider(
             true,
             Event::background_failure,
             ConsoleDiagnosticsPolicy::refill_ms + 6U).emit,
        "duplicate events are coalesced inside the fixed window");

    const auto summary = policy.consider(
        true,
        Event::background_failure,
        ConsoleDiagnosticsPolicy::duplicate_window_ms +
            ConsoleDiagnosticsPolicy::refill_ms + 6U);
    expect(
        summary.emit && summary.suppressed >= 1U,
        "next admitted event reports its bounded suppression count");
    policy.reset();
    expect(
        policy.consider(
            true, Event::panel_lifecycle, 1U).emit,
        "reset restores the bounded initial burst");
    expect(
        std::string(event_name(Event::library_commit)) ==
            "library-commit",
        "diagnostic names are fixed allowlisted literals");
    expect(
        std::string(event_name(Event::renderer_backend)) ==
            "renderer-backend",
        "renderer backend uses its own allowlisted event");
    expect(
        policy.consider(
            true, Event::renderer_backend, 2U).emit,
        "renderer backend is bounded independently from panel lifecycle");
}

void test_background_policy() {
    using namespace samuel::library_visualizer::background_policy;

    const auto defaults = compose(
        static_cast<std::int32_t>(SourceMode::album_material),
        true,
        100,
        100);
    expect(
        !defaults.draw_custom_raster &&
            defaults.source == SourceMode::album_material &&
            defaults.tint_alpha == 0U &&
            defaults.scrim_alpha == 0U,
        "album material remains the legacy/default stage");

    const auto failed_custom = compose(
        static_cast<std::int32_t>(SourceMode::custom_raster),
        false,
        100,
        100);
    expect(
        !failed_custom.draw_custom_raster &&
            failed_custom.source == SourceMode::album_material,
        "invalid custom media falls back to album material");

    for (const auto tint : {
             std::numeric_limits<std::int32_t>::min(),
             -1,
             0,
             50,
             100,
             101,
             std::numeric_limits<std::int32_t>::max()}) {
        for (const auto scrim : {
                 std::numeric_limits<std::int32_t>::min(),
                 -1,
                 0,
                 50,
                 100,
                 101,
                 std::numeric_limits<std::int32_t>::max()}) {
            const auto plan = compose(
                static_cast<std::int32_t>(
                    SourceMode::custom_raster),
                true,
                tint,
                scrim);
            expect(
                plan.draw_custom_raster &&
                    plan.tint_alpha <= 148U &&
                    plan.scrim_alpha <= 184U &&
                    plan.vignette_alpha >= 20U &&
                    plan.vignette_alpha <= 86U,
                "custom media readability stays bounded");
        }
    }

    for (const bool valid : {false, true}) {
        for (const std::size_t frames : {0U, 1U, 2U, 256U}) {
            for (const bool reduced : {false, true}) {
                for (const bool visible : {false, true}) {
                    const bool expected =
                        valid && frames > 1U && !reduced && visible;
                    expect(
                        should_animate(
                            static_cast<std::int32_t>(
                                SourceMode::custom_raster),
                            valid,
                            frames,
                            reduced,
                            visible) == expected,
                        "GIF activation honors validity, visibility, "
                        "frame count, and reduced motion");
                }
            }
        }
    }
}

void test_album_art_backdrop_policy() {
    namespace backdrop =
        samuel::library_visualizer::album_art_backdrop_policy;

    const backdrop::Key prepared{
        11U, 21U, 31U, 41U, 40};
    const backdrop::Key requested{
        11U, 21U, 31U, 41U, 70};
    expect(
        backdrop::same_authority(prepared, requested) &&
            !backdrop::same(prepared, requested),
        "reblur preserves exact selected-album and encoded-owner authority");
    expect(
        backdrop::presentable(
            prepared,
            requested,
            requested,
            backdrop::ReplacementState::pending),
        "visible reblur keeps the previous same-owner derivative while the exact replacement is pending");
    expect(
        backdrop::presentable(
            prepared,
            requested,
            {},
            backdrop::ReplacementState::deferred),
        "hidden reblur keeps the previous same-owner derivative until visibility permits preparation");
    expect(
        !backdrop::presentable(
            prepared,
            requested,
            {},
            backdrop::ReplacementState::none),
        "a blur mismatch without pending or deferred replacement falls back");
    const backdrop::Key changed_owner{
        11U, 21U, 31U, 42U, 70};
    const backdrop::Key changed_selection{
        11U, 22U, 31U, 41U, 70};
    expect(
        !backdrop::presentable(
            prepared,
            changed_owner,
            changed_owner,
            backdrop::ReplacementState::pending) &&
            !backdrop::presentable(
                prepared,
                changed_selection,
                {},
                backdrop::ReplacementState::deferred),
        "temporary reblur presentation never crosses source-owner or selected-album authority");
    const backdrop::Key stale_request{
        11U, 21U, 31U, 41U, 60};
    expect(
        !backdrop::presentable(
            prepared,
            requested,
            stale_request,
            backdrop::ReplacementState::pending),
        "only the exact visible replacement target authorizes temporary presentation");
    expect(
        backdrop::presentable(
            requested,
            requested,
            {},
            backdrop::ReplacementState::none) &&
            !backdrop::presentable(
                {},
                {},
                {},
                backdrop::ReplacementState::deferred),
        "only a valid exact committed derivative remains presentable without replacement state");
}

void test_selection_handoff_policy() {
    using namespace
        samuel::library_visualizer::selection_handoff_policy;

    for (const bool owns_holder : {false, true}) {
        for (const bool has_album : {false, true}) {
            for (const bool has_track : {false, true}) {
                expect(
                    can_publish(
                        owns_holder, has_album, has_track) ==
                        (owns_holder && has_album && has_track),
                    "shared selection publishes only with holder, album, "
                    "and a publishable album track");
            }
        }
    }

    expect(
        should_republish_on_focus(true, true),
        "focus acquisition republishes an existing local album");
    expect(
        !should_republish_on_focus(false, true) &&
            !should_republish_on_focus(true, false) &&
            !should_republish_on_focus(false, false),
        "unfocused or empty viewers never steal shared selection");

    constexpr std::array<int, 8U> mixed_tracks{
        30, 0, 10, 30, 20, 0, 40, 10};
    const auto mixed_plan = make_album_selection_plan(
        mixed_tracks.size(),
        [&](std::size_t index) noexcept {
            return mixed_tracks[index] != 0;
        },
        [&](std::size_t left, std::size_t right) noexcept {
            return mixed_tracks[left] == mixed_tracks[right];
        });
    expect(
        mixed_plan.count == 4U &&
            mixed_plan.examined_count == mixed_tracks.size() &&
            !mixed_plan.input_truncated,
        "album selection filters null and duplicate identities");
    constexpr std::array<std::size_t, 4U> expected_indices{
        0U, 2U, 4U, 6U};
    for (std::size_t index = 0U;
         index < expected_indices.size();
         ++index) {
        expect(
            mixed_plan.source_indices[index] ==
                expected_indices[index],
            "album selection preserves exact existing track order");
    }

    constexpr std::array<int, 3U> invalid_tracks{0, 0, 0};
    const auto invalid_plan = make_album_selection_plan(
        invalid_tracks.size(),
        [&](std::size_t index) noexcept {
            return invalid_tracks[index] != 0;
        },
        [&](std::size_t left, std::size_t right) noexcept {
            return invalid_tracks[left] == invalid_tracks[right];
        });
    expect(
        invalid_plan.empty() &&
            invalid_plan.examined_count == invalid_tracks.size() &&
            !invalid_plan.input_truncated,
        "album selection rejects an all-null input");

    std::array<
        std::size_t,
        max_published_album_tracks + 17U> oversized_tracks{};
    for (std::size_t index = 0U;
         index < oversized_tracks.size();
         ++index) {
        oversized_tracks[index] = index + 1U;
    }
    const auto bounded_plan = make_album_selection_plan(
        oversized_tracks.size(),
        [&](std::size_t index) noexcept {
            return oversized_tracks[index] != 0U;
        },
        [&](std::size_t left, std::size_t right) noexcept {
            return oversized_tracks[left] ==
                   oversized_tracks[right];
        });
    expect(
        bounded_plan.count == max_published_album_tracks &&
            bounded_plan.examined_count ==
                max_published_album_tracks &&
            bounded_plan.input_truncated,
        "album selection examines and publishes at most 256 tracks");
    for (std::size_t index = 0U;
         index < max_published_album_tracks;
         ++index) {
        expect(
            bounded_plan.source_indices[index] == index,
            "bounded album selection preserves every retained index");
    }
}

void test_empty_single_and_identity() {
    using namespace samuel::library_visualizer;
    const auto empty = LibrarySnapshot::build({});
    expect(
        empty.snapshot && empty.snapshot->empty() &&
            !empty.report.failed,
        "zero-album library produces a valid immutable empty snapshot");
    expect(
        empty.snapshot->query({}).album_indices.empty(),
        "empty snapshot queries remain empty");
    expect(
        !stage_policy::should_render(0U, no_album) &&
            !stage_policy::should_render(10U, no_album) &&
            !stage_policy::should_render(10U, 10U) &&
            stage_policy::should_render(10U, 9U),
        "album stage stays blank until a real projected row is selected");

    AlbumInput input;
    input.artist = L"  Artist\nName  ";
    input.album = L"  Album\tName  ";
    input.year = L"2026";
    input.track_count = std::numeric_limits<std::uint32_t>::max();
    input.total_seconds =
        std::numeric_limits<double>::infinity();
    auto one = LibrarySnapshot::build({input, input, {}});
    expect(
        one.snapshot && one.snapshot->size() == 1U &&
            one.report.duplicate_count == 1U &&
            one.report.rejected_count == 1U,
        "derived identity deduplicates and empty albums are rejected");
    const auto* album = one.snapshot->album(0U);
    expect(
        album && album->artist == L"Artist Name" &&
            album->album == L"Album Name" &&
            album->track_count == max_album_track_count &&
            album->total_seconds == 0.0,
        "display metadata, counts, and nonfinite durations are bounded");
    expect(
        one.snapshot->album(no_album) == nullptr,
        "hostile album index cannot escape the snapshot");

    AlbumInput malformed;
    malformed.stable_id = 42U;
    malformed.artist =
        std::wstring(1U, static_cast<wchar_t>(0xD800U)) +
        L"  Symbol Artist  " +
        std::wstring(1U, static_cast<wchar_t>(0xDC00U));
    malformed.album =
        L"\x2605\x2606\x262F  " L"\xD83D\xDE80";
    malformed.track_count = 1U;
    const auto sanitized = LibrarySnapshot::build({malformed});
    const auto* safe_album =
        sanitized.snapshot ? sanitized.snapshot->album(0U) : nullptr;
    expect(
        safe_album && safe_album->artist.size() <=
                          max_display_characters &&
            safe_album->album.size() <= max_display_characters &&
            well_formed_utf16(safe_album->artist) &&
            well_formed_utf16(safe_album->album),
        "symbol-heavy metadata remains bounded and malformed UTF-16 is repaired");
}

void test_snapshot_cancellation() {
    using namespace samuel::library_visualizer;
    const auto source = make_library(10'000U);
    std::atomic_bool cancelled{true};
    const auto built =
        LibrarySnapshot::build(source, &cancelled);
    expect(
        !built.snapshot && !built.report.failed,
        "a superseded snapshot build exits before publishing partial state");
}

void test_projection_bundle_publication() {
    using namespace samuel::library_visualizer;
    const auto first_request =
        plan_projection_request(0U, false);
    const auto coalesced_request =
        plan_projection_request(first_request.generation, true);
    expect(
        first_request.start_now &&
            !first_request.cancel_running &&
            coalesced_request.cancel_running &&
            coalesced_request.restart_after_completion &&
            !coalesced_request.start_now &&
            coalesced_request.generation == 2U,
        "projection scheduling permits one job and coalesces newer work");
    expect(
        !can_publish_projection(1U, 2U, true, true) &&
            !can_publish_projection(2U, 2U, true, false) &&
            can_publish_projection(2U, 2U, true, true),
        "only the latest complete projection generation is publishable");

    const auto source = make_library(10'000U);
    const auto built = LibrarySnapshot::build(source);
    expect(
        built.snapshot && !built.report.failed,
        "projection fixture publishes a complete immutable snapshot");
    if (!built.snapshot) {
        return;
    }

    const auto full_state = build_full_projection_state(
        built.snapshot,
        LibraryViewMode::artist,
        SortDirection::descending);
    const auto bundle = build_projection_bundle(
        full_state,
        91U,
        L"artist 42");
    expect(
        bundle && bundle->generation == 91U &&
            bundle->snapshot() == built.snapshot &&
            bundle->full_state == full_state &&
            bundle->filtered &&
            !bundle->full_projection().failed &&
            !bundle->filtered_projection.failed,
        "worker bundle publishes a generation-stamped filtered view over reusable full state");
    if (bundle) {
        expect(
            bundle->full_token_to_row().size() ==
                    bundle->full_projection().album_indices.size() &&
                bundle->filtered_token_to_row.size() ==
                    bundle->filtered_projection.album_indices.size(),
            "every publishable projection arrives with its complete token map");
        const auto& active = bundle->active_projection();
        const auto& index = bundle->active_token_to_row();
        bool coherent = true;
        for (std::size_t row = 0U;
             row < active.album_indices.size();
             ++row) {
            const auto* album =
                built.snapshot->album(active.album_indices[row]);
            const auto found =
                album ? index.find(album->stable_id) : index.end();
            coherent = coherent &&
                       album &&
                       found != index.end() &&
                       found->second == row;
        }
        expect(
            coherent,
            "active projection rows and token lookups are atomically coherent");

        const auto cleared = build_projection_bundle(
            full_state,
            92U,
            L"");
        expect(
            cleared && !cleared->filtered &&
                cleared->full_state == bundle->full_state &&
                &cleared->active_projection() ==
                    &bundle->full_projection(),
            "clearing search reuses the immutable full projection without a library scan");
    }

    std::atomic_bool cancelled{true};
    LibraryQuery query;
    query.search_text = L"artist";
    const auto cancelled_query =
        built.snapshot->query(query, &cancelled);
    const auto cancelled_full =
        build_full_projection_state(
        built.snapshot,
        LibraryViewMode::artist,
        SortDirection::ascending,
        &cancelled);
    const auto cancelled_bundle = build_projection_bundle(
        full_state,
        93U,
        L"artist",
        &cancelled);
    expect(
        cancelled_query.failed &&
            cancelled_query.album_indices.empty() &&
            !cancelled_full &&
            !cancelled_bundle,
        "cancelled or failed query state can never become a blank published bundle");
}

void expect_permutation(
    const samuel::library_visualizer::LibrarySnapshot& snapshot,
    samuel::library_visualizer::LibraryViewMode mode) {
    const auto& order = snapshot.order(mode);
    expect(order.size() == snapshot.size(), "sort order covers every album");
    std::vector<bool> seen(snapshot.size(), false);
    for (const auto index : order) {
        expect(index < snapshot.size(), "sort order index is bounded");
        if (index < seen.size()) {
            expect(!seen[index], "sort order contains no duplicates");
            seen[index] = true;
        }
    }
}

void test_ten_thousand_library() {
    using namespace samuel::library_visualizer;
    const auto source = make_library(10000U);
    const auto built = LibrarySnapshot::build(source);
    expect(
        built.snapshot && built.snapshot->size() == source.size() &&
            built.report.accepted_count == source.size() &&
            !built.report.failed,
        "10k albums build into one coherent immutable snapshot");
    for (std::int32_t value = 0;
         value < static_cast<std::int32_t>(library_view_mode_count);
         ++value) {
        expect_permutation(
            *built.snapshot,
            static_cast<LibraryViewMode>(value));
    }

    LibraryQuery query;
    query.search_text = L"ALBUM 9999";
    auto result = built.snapshot->query(query);
    expect(
        !result.failed && result.match_count == 1U &&
            result.album_indices.size() == 1U &&
            built.snapshot->album(result.album_indices[0U])->stable_id ==
                10000U,
        "case-folded token search finds one exact synthetic album");

    query = {};
    query.genre_filter = L"jAzZ";
    result = built.snapshot->query(query);
    expect(
        result.match_count == 2500U &&
            result.album_indices.size() == 2500U,
        "genre filter operates on precomputed folded metadata");

    query = {};
    query.minimum_year = 2000;
    query.maximum_year = 2000;
    query.include_unknown_year = false;
    result = built.snapshot->query(query);
    expect(
        result.match_count > 0U,
        "year range returns matching albums");
    for (const auto index : result.album_indices) {
        expect(
            built.snapshot->album(index)->year_number == 2000,
            "year range cannot leak a nonmatching row");
    }

    query = {};
    query.result_limit = 17U;
    result = built.snapshot->query(query);
    expect(
        result.match_count == 10000U &&
            result.album_indices.size() == 17U &&
            result.truncated,
        "bounded result materialization still reports total matches");

    query = {};
    const auto ascending = built.snapshot->query(query);
    query.direction = SortDirection::descending;
    const auto descending = built.snapshot->query(query);
    expect(
        ascending.album_indices.front() ==
                descending.album_indices.back() &&
            ascending.album_indices.back() ==
                descending.album_indices.front(),
        "descending traversal reuses rather than rebuilds an index");
}

void test_hundred_thousand_library() {
    using namespace samuel::library_visualizer;
    const auto source = make_library(100000U);
    const auto built = LibrarySnapshot::build(source);
    expect(
        built.snapshot && built.snapshot->size() == 100000U &&
            !built.report.failed,
        "100k albums remain inside the bounded production model");

    LibraryQuery query;
    query.result_limit = 64U;
    const auto all = built.snapshot->query(query);
    expect(
        all.match_count == 100000U &&
            all.album_indices.size() == 64U &&
            all.truncated,
        "100k query returns only the requested materialized rows");

    const auto target = 99999U;
    query = {};
    query.search_text =
        L"artist " + std::to_wstring(target % 997U) +
        L" album " + std::to_wstring(target);
    const auto exact = built.snapshot->query(query);
    expect(
        exact.match_count == 1U &&
            built.snapshot->album(exact.album_indices[0U])->stable_id ==
                target + 1U,
        "100k pre-folded search resolves a late album deterministically");

    const auto window = virtualization_policy::calculate(
        built.snapshot->size(),
        std::numeric_limits<std::size_t>::max(),
        37U,
        8U);
    expect(
        window.first_visible == 99963U &&
            window.visible_end == 100000U &&
            window.render_begin == 99955U &&
            window.render_end == 100000U,
        "virtualization clamps hostile scroll and renders only 45 rows");
}

void test_smart_indexed_search() {
    using namespace samuel::library_visualizer;
    AlbumInput accented;
    accented.stable_id = 1U;
    accented.artist = L"Beyonc\u00E9";
    accented.album = L"Canci\u00F3n del Caf\u00E9";
    accented.year = L"2026";
    accented.genre = L"M\u00FAsica";
    accented.folder = L"L:\\S\u00E3o Paulo\\Beyonc\u00E9";
    accented.track_count = 12U;

    AlbumInput decomposed;
    decomposed.stable_id = 2U;
    decomposed.artist = L"Artist";
    decomposed.album = L"Cafe\u0301 Sessions";
    decomposed.year = L"2025";
    decomposed.genre = L"Soul";
    decomposed.folder = L"L:\\Music\\Cafe";

    const auto built =
        LibrarySnapshot::build({accented, decomposed});
    expect(
        built.snapshot && built.snapshot->size() == 2U,
        "smart-search fixture builds coherently");

    const auto expect_one = [&](const wchar_t* text,
                                std::uint64_t stable_id,
                                const char* message) {
        LibraryQuery query;
        query.search_text = text;
        const auto result = built.snapshot->query(query);
        expect(
            result.match_count == 1U &&
                result.album_indices.size() == 1U &&
                built.snapshot->album(
                    result.album_indices.front())->stable_id == stable_id,
            message);
    };
    expect_one(
        L"BEYONCE 2026 MUSICA",
        1U,
        "case- and diacritic-insensitive tokens match artist/year/genre");
    expect_one(
        L"sao paulo cancion",
        1U,
        "loose tokens match folder and album fields in any order");
    expect_one(
        L"cafe sessions 2025",
        2U,
        "decomposed combining marks fold to the same indexed form");
}

void test_virtualization_and_resources() {
    using namespace samuel::library_visualizer;
    using namespace virtualization_policy;
    const std::array<std::size_t, 8> hostile{
        0U,
        1U,
        2U,
        100U,
        100000U,
        std::numeric_limits<std::size_t>::max() / 2U,
        std::numeric_limits<std::size_t>::max() - 1U,
        std::numeric_limits<std::size_t>::max()};
    for (const auto total : hostile) {
        for (const auto first : hostile) {
            for (const auto visible : hostile) {
                for (const auto overscan : hostile) {
                    const auto window =
                        calculate(total, first, visible, overscan);
                    expect(
                        window.render_begin <= window.first_visible &&
                            window.first_visible <= window.visible_end &&
                            window.visible_end <= window.render_end &&
                            window.render_end <= total,
                        "hostile virtual window remains ordered and bounded");
                    expect(
                        window.render_count() <= total,
                        "virtual row count cannot overflow");
                }
                const auto maximum =
                    maximum_first_row(total, visible);
                const auto normalized_first =
                    std::min(first, maximum);
                const auto minimum_scroll = scroll_by_rows(
                    first,
                    total,
                    visible,
                    std::numeric_limits<std::int64_t>::min());
                expect(
                    minimum_scroll <= normalized_first &&
                        minimum_scroll <= maximum,
                    "INT64_MIN row scroll moves backward without overflow");
                expect(
                    scroll_by_rows(
                        first,
                        total,
                        visible,
                        std::numeric_limits<std::int64_t>::max()) <=
                        maximum_first_row(total, visible),
                    "INT64_MAX row scroll saturates at the end");
            }
        }
    }

    using namespace resource_policy;
    expect(
        surface_strategy(1920, 1080) ==
            SurfaceStrategy::buffered,
        "ordinary panels use a bounded double buffer");
    expect(
        surface_strategy(7680, 4320) ==
            SurfaceStrategy::direct,
        "8K panel avoids a giant back buffer");
    expect(
        surface_strategy(-1, 100) == SurfaceStrategy::reject &&
            surface_strategy(
                std::numeric_limits<std::int64_t>::max(), 1) ==
                SurfaceStrategy::reject,
        "invalid and pathological surfaces fail closed");
    expect(
        estimated_rgba_bytes(
            std::numeric_limits<std::uint64_t>::max(),
            std::numeric_limits<std::uint64_t>::max()) ==
            std::numeric_limits<std::uint64_t>::max(),
        "artwork byte estimation saturates rather than wrapping");
    expect(
        resident_entry_limit(10000U, 1U, 4U * 512U * 512U) ==
            16U,
        "cache entries obey normalized byte and entry budgets");
}

void test_render_modes() {
    using namespace samuel::library_visualizer;
    using namespace render_mode_state;
    const std::array<RenderMode, 5> modes{
        RenderMode::single_cover,
        RenderMode::binder_flip,
        RenderMode::cover_flow,
        RenderMode::shelf,
        RenderMode::mosaic_wall};
    for (const auto mode : modes) {
        const auto value = policy(mode);
        expect(
            value.maximum_visible_covers >= 1U &&
                value.maximum_visible_covers <= 64U &&
                value.prefetch_radius <= 48U,
            "each render mode has an explicit bounded working set");
    }

    expect(
        move_index(0U, 10U, -1, true) == 9U &&
            move_index(9U, 10U, 1, true) == 0U &&
            move_index(
                5U,
                10U,
                std::numeric_limits<std::int64_t>::min(),
                false) == 0U &&
            move_index(
                5U,
                10U,
                std::numeric_limits<std::int64_t>::max(),
                false) == 9U,
        "cover navigation wraps or saturates without signed overflow");

    State state;
    state.mode = RenderMode::binder_flip;
    state = normalize(state, 10U);
    state = navigate(state, 10U, 1, false, true);
    expect(
        state.focused_album == 1U && state.transitioning &&
            state.transition_from == 0U &&
            state.transition_to == 1U,
        "binder navigation starts one coherent transition");
    state = advance(
        state,
        10U,
        std::numeric_limits<float>::quiet_NaN());
    expect(
        state.transition_progress == 0.0f,
        "nonfinite animation delta cannot corrupt state");
    state = advance(state, 10U, 1.0f);
    expect(
        !state.transitioning && state.transition_progress == 1.0f,
        "completed animation collapses to one focused cover");
    expect(
        normalize(state, 0U).focused_album == no_album,
        "empty library clears all render focus");
}

void test_runtime_grouping_policy() {
    using namespace samuel::library_visualizer::runtime_policy;

    expect(
        is_valid_musicbrainz_release_id(
            L"12345678-1234-abcd-9876-1234567890ab"),
        "canonical MusicBrainz release UUID is accepted");
    expect(
        !is_valid_musicbrainz_release_id(
            L"12345678-1234-abcd-9876-1234567890ag") &&
            !is_valid_musicbrainz_release_id(
                L"123456781234abcd98761234567890ab") &&
            !is_valid_musicbrainz_release_id(L""),
        "malformed MusicBrainz IDs cannot merge unrelated releases");

    Identity identity;
    identity.release_id =
        L"12345678-1234-abcd-9876-1234567890ab";
    identity.album = L"album";
    identity.artist = L"artist";
    identity.year = L"2026";
    identity.parent = L"l:\\music\\artist\\album";
    identity.track_key = L"track.flac#0";
    auto group = make_group_key(identity);
    expect(
        group.kind == GroupKind::musicbrainz_release &&
            group.value.rfind(L"mbid:", 0U) == 0U,
        "valid MusicBrainz identity has highest grouping priority");

    identity.release_id.clear();
    group = make_group_key(identity);
    expect(
        group.kind == GroupKind::tagged_release &&
            group.value.find(L"artist") != std::wstring::npos &&
            group.value.find(L"album") != std::wstring::npos &&
            group.value.find(L"2026") != std::wstring::npos,
        "artist, album, and year form the tagged fallback key");

    const auto hydrated_group = group;
    Identity cold_sibling = identity;
    cold_sibling.album.clear();
    cold_sibling.artist.clear();
    cold_sibling.year.clear();
    cold_sibling.track_key = L"cold-sibling.flac#0";
    const auto dummy_group = make_group_key(cold_sibling);
    expect(
        hydrated_group.kind == GroupKind::tagged_release &&
            dummy_group.kind == GroupKind::folder_fallback &&
            hydrated_group.value != dummy_group.value,
        "a warmed tagged track and cold dummy-info siblings would fragment "
        "one physical album into separate groups");

    MetadataBatchCoverage cold_batch(10U);
    const bool warm_record_accepted =
        cold_batch.accept(0U, true);
    const bool unavailable_sibling_rejected =
        !cold_batch.accept(1U, false);
    expect(
        warm_record_accepted &&
            unavailable_sibling_rejected &&
            cold_batch.received() == 1U &&
            !cold_batch.complete(),
        "one warmed record plus unavailable cold siblings cannot publish a "
        "tempting one-track album");

    MetadataBatchCoverage out_of_order(10U);
    constexpr std::array<std::size_t, 10> callback_order{{
        9U, 2U, 7U, 0U, 5U, 1U, 8U, 3U, 6U, 4U}};
    bool accepted_all = true;
    for (const auto index : callback_order) {
        accepted_all =
            out_of_order.accept(index, true) && accepted_all;
    }
    expect(
        accepted_all && out_of_order.complete() &&
            out_of_order.expected() == 10U &&
            out_of_order.received() == 10U,
        "all authoritative database records publish regardless of callback "
        "order");

    constexpr std::size_t bounded_input_count = 1000000U;
    std::size_t batch_begin = 0U;
    std::size_t batch_count = 0U;
    std::size_t final_batch_size = 0U;
    bool batches_are_contiguous = true;
    while (batch_begin < bounded_input_count) {
        const auto batch =
            metadata_query_batch(
                bounded_input_count, batch_begin);
        batches_are_contiguous =
            batch.begin == batch_begin &&
            batch.count > 0U &&
            batch.count <= metadata_query_batch_size &&
            batch.begin + batch.count <= bounded_input_count &&
            batches_are_contiguous;
        final_batch_size = batch.count;
        batch_begin += batch.count;
        ++batch_count;
    }
    expect(
        metadata_query_batch_size == 4096U &&
            batches_are_contiguous &&
            batch_begin == bounded_input_count &&
            batch_count == 245U &&
            final_batch_size == 576U,
        "the full million-handle input is covered exactly by bounded "
        "4,096-record cancellation windows");
    const auto exhausted_batch =
        metadata_query_batch(
            bounded_input_count, bounded_input_count);
    expect(
        exhausted_batch.begin == bounded_input_count &&
            exhausted_batch.count == 0U,
        "metadata batching terminates without an overlapping tail window");

    MetadataBatchCoverage reverse_callbacks(
        metadata_query_batch_size);
    bool reverse_callbacks_accepted = true;
    for (std::size_t index = metadata_query_batch_size;
         index > 0U;
         --index) {
        reverse_callbacks_accepted =
            reverse_callbacks.accept(index - 1U, true) &&
            reverse_callbacks_accepted;
    }
    constexpr std::size_t source_begin = 8192U;
    std::size_t expected_local_index = 0U;
    const bool consumed_in_source_order =
        visit_complete_batch_in_source_order(
            reverse_callbacks,
            source_begin,
            [&](std::size_t local_index,
                std::size_t source_index) {
                const bool ordered =
                    local_index == expected_local_index &&
                    source_index ==
                        source_begin + expected_local_index;
                ++expected_local_index;
                return ordered;
            });
    expect(
        reverse_callbacks_accepted &&
            consumed_in_source_order &&
            expected_local_index == metadata_query_batch_size,
        "reverse-order database callbacks are consumed in deterministic "
        "source order only after complete coverage");

    MetadataBatchCoverage incomplete_visit(2U);
    const bool first_incomplete_record =
        incomplete_visit.accept(0U, true);
    bool incomplete_visitor_called = false;
    const bool incomplete_consumed =
        visit_complete_batch_in_source_order(
            incomplete_visit,
            0U,
            [&](std::size_t, std::size_t) {
                incomplete_visitor_called = true;
                return true;
            });
    expect(
        first_incomplete_record &&
            !incomplete_consumed &&
            !incomplete_visitor_called,
        "an incomplete metadata window cannot leak partial records to "
        "grouping");

    MetadataBatchCoverage duplicate_batch(2U);
    const bool duplicate_rejected =
        duplicate_batch.accept(0U, true) &&
        !duplicate_batch.accept(0U, true);
    MetadataBatchCoverage out_of_range_batch(1U);
    const bool out_of_range_rejected =
        !out_of_range_batch.accept(1U, true);
    expect(
        duplicate_rejected && !duplicate_batch.complete() &&
            out_of_range_rejected &&
            !out_of_range_batch.complete(),
        "duplicate and out-of-range database callbacks invalidate the whole "
        "generation");

    MetadataBatchCoverage empty_batch(0U);
    expect(
        empty_batch.complete(),
        "an empty initialized Media Library is a complete metadata batch");

    bool hydrated_release_stays_coherent = true;
    for (std::size_t index = 0U; index < 10U; ++index) {
        Identity sibling = identity;
        sibling.track_key =
            L"antisocialites-" + std::to_wstring(index) +
            L".flac#0";
        hydrated_release_stays_coherent =
            make_group_key(sibling).value ==
                hydrated_group.value &&
            hydrated_release_stays_coherent;
    }
    expect(
        hydrated_release_stays_coherent,
        "ten DB-hydrated same-release tracks retain one deterministic album "
        "identity");

    identity.artist.clear();
    group = make_group_key(identity);
    expect(
        group.kind == GroupKind::folder_fallback &&
            group.value.rfind(L"folder:", 0U) == 0U,
        "incomplete release tags fall back to the bounded parent folder");

    identity.parent.clear();
    group = make_group_key(identity);
    expect(
        group.kind == GroupKind::single_track &&
            group.value == L"track:track.flac#0",
        "unresolvable metadata remains isolated as one track");

    const auto base = fnv1a64(
        L"tags:artist\x1F" L"album\x1F" L"2026");
    expect(
        base != 0U &&
            base == fnv1a64(
                L"tags:artist\x1F" L"album\x1F" L"2026") &&
            base != fnv1a64(
                L"tags:artist\x1F" L"album\x1F" L"2025"),
        "stable release tokens are deterministic and metadata-sensitive");
    std::uint64_t previous = base;
    for (std::uint64_t attempt = 1U; attempt <= 100000U; ++attempt) {
        const auto candidate = collision_candidate(base, attempt);
        expect(
            candidate != 0U && candidate != previous,
            "collision resolution produces a bounded nonzero candidate");
        previous = candidate;
    }
}

void test_gpu_artwork_frame_index_policy() {
    using Index =
        samuel::library_visualizer::gpu_artwork_frame_index::
            GpuArtworkFrameIndex<512U>;
    static_assert(Index::max_entries == 512U);
    static_assert(Index::table_capacity == 1024U);
    static_assert(Index::max_probe_count == 1024U);

    Index index;
    std::array<std::uint8_t, 256U> bitmap_identities{};
    bool admitted_all = true;
    bool canonicalized_shared_bitmaps = true;
    bool marked_only_unique_revisions = true;
    for (std::size_t entry = 0U;
         entry < Index::max_entries;
         ++entry) {
        const auto bitmap_index = entry / 2U;
        const void* bitmap = &bitmap_identities[bitmap_index];
        const std::uint64_t proposed_revision =
            1000U + entry;
        const std::uint64_t expected_revision =
            1000U + bitmap_index * 2U;
        const auto revision =
            index.canonical_revision(
                bitmap, proposed_revision);
        canonicalized_shared_bitmaps =
            revision == expected_revision &&
            canonicalized_shared_bitmaps;
        bool first_bitmap_revision = false;
        admitted_all =
            index.insert(
                entry,
                static_cast<std::uint8_t>(entry % 4U),
                bitmap,
                revision,
                entry,
                first_bitmap_revision) &&
            admitted_all;
        marked_only_unique_revisions =
            first_bitmap_revision == ((entry & 1U) == 0U) &&
            marked_only_unique_revisions;
    }
    expect(
        admitted_all &&
            canonicalized_shared_bitmaps &&
            marked_only_unique_revisions &&
            index.entry_count() == Index::max_entries &&
            index.unique_bitmap_revision_count() ==
                bitmap_identities.size(),
        "the production GPU frame index admits the 512-entry cap with one "
        "preflight marker per shared bitmap revision");

    bool all_rows_resolve = true;
    bool all_revisions_resolve = true;
    for (std::size_t entry = 0U;
         entry < Index::max_entries;
         ++entry) {
        std::size_t resolved_entry = Index::max_entries;
        all_rows_resolve =
            index.find_row_class(
                entry,
                static_cast<std::uint8_t>(entry % 4U),
                resolved_entry) &&
            resolved_entry == entry &&
            all_rows_resolve;
        const auto first_entry = (entry / 2U) * 2U;
        std::size_t resolved_revision_entry =
            Index::max_entries;
        all_revisions_resolve =
            index.contains_bitmap_revision(
                &bitmap_identities[entry / 2U],
                1000U + first_entry,
                resolved_revision_entry) &&
            resolved_revision_entry == first_entry &&
            all_revisions_resolve;
    }
    expect(
        all_rows_resolve && all_revisions_resolve,
        "row/class and bitmap/revision lookups resolve the full frame "
        "without vector scans");

    std::uint8_t overflow_bitmap = 0U;
    bool overflow_first_revision = false;
    expect(
        !index.insert(
            9999U,
            0U,
            &overflow_bitmap,
            9999U,
            Index::max_entries,
            overflow_first_revision) &&
            index.entry_count() == Index::max_entries,
        "the fixed frame index preserves the 512-entry fallback boundary");

    using SmallIndex =
        samuel::library_visualizer::gpu_artwork_frame_index::
            GpuArtworkFrameIndex<4U>;
    SmallIndex render_classes;
    std::uint8_t shared_bitmap = 0U;
    bool first_revision = false;
    const bool inserted_primary =
        render_classes.insert(
            7U,
            0U,
            &shared_bitmap,
            42U,
            0U,
            first_revision);
    bool secondary_first_revision = true;
    const bool inserted_secondary =
        render_classes.insert(
            7U,
            1U,
            &shared_bitmap,
            render_classes.canonical_revision(
                &shared_bitmap, 84U),
            1U,
            secondary_first_revision);
    bool duplicate_first_revision = false;
    const bool duplicate_rejected =
        !render_classes.insert(
            7U,
            0U,
            &shared_bitmap,
            42U,
            2U,
            duplicate_first_revision);
    std::size_t primary_entry = 4U;
    std::size_t secondary_entry = 4U;
    expect(
        inserted_primary && first_revision &&
            inserted_secondary && !secondary_first_revision &&
            duplicate_rejected &&
            render_classes.find_row_class(
                7U, 0U, primary_entry) &&
            primary_entry == 0U &&
            render_classes.find_row_class(
                7U, 1U, secondary_entry) &&
            secondary_entry == 1U,
        "render classes remain distinct while duplicate row/class entries "
        "are rejected");

    index.reset();
    std::size_t stale_entry = 0U;
    bool reset_first_revision = false;
    const bool inserted_after_reset =
        index.insert(
            1U,
            0U,
            &overflow_bitmap,
            77U,
            0U,
            reset_first_revision);
    expect(
        index.entry_count() == 1U &&
            index.unique_bitmap_revision_count() == 1U &&
            !index.find_row_class(511U, 3U, stale_entry) &&
            inserted_after_reset &&
            reset_first_revision,
        "constant-time epoch reset discards stale frame indexes without "
        "reallocation");
}

void test_extended_media_routing_contract() {
    using Type =
        samuel::library_visualizer::BackgroundMediaType;
    using samuel::library_visualizer::
        classify_background_media_signature;
    using samuel::library_visualizer::
        select_background_decoder_with_fallback;

    constexpr std::array<std::uint8_t, 4> tiff{{
        'M', 'M', 0x00U, 0x2AU}};
    constexpr std::array<std::uint8_t, 24> avif{{
        0U, 0U, 0U, 24U, 'f', 't', 'y', 'p',
        'i', 's', 'o', 'm', 0U, 0U, 0U, 0U,
        'a', 'v', 'i', 'f', 'm', 'i', 'f', '1'}};
    constexpr std::array<std::uint8_t, 24> mp4{{
        0U, 0U, 0U, 24U, 'f', 't', 'y', 'p',
        'i', 's', 'o', 'm', 0U, 0U, 0U, 0U,
        'm', 'p', '4', '2', 'a', 'v', 'c', '1'}};

    expect(
        classify_background_media_signature(
            tiff.data(), tiff.size()) == Type::wic_image &&
            classify_background_media_signature(
                avif.data(), avif.size()) == Type::wic_image,
        "TIFF and AVIF route to WIC before generic video handling");
    expect(
        classify_background_media_signature(
            mp4.data(), mp4.size()) == Type::video,
        "recognized MP4 brands remain video");
    expect(
        select_background_decoder_with_fallback(
            Type::unsupported, true, true) == Type::wic_image &&
            select_background_decoder_with_fallback(
                Type::unsupported, false, true) == Type::video &&
            select_background_decoder_with_fallback(
                Type::unsupported, false, false) == Type::unsupported,
        "fallback probes prefer WIC then video and fail closed");
}

void test_worker_built_track_index() {
    using samuel::library_visualizer::RuntimeTrackIndex;

    constexpr std::uint64_t generation = 73U;
    constexpr std::size_t track_count =
        RuntimeTrackIndex::max_entries;
    RuntimeTrackIndex index;
    expect(
        index.reset(generation, track_count),
        "worker track index accepts the bounded one-million-track reserve");

    for (std::size_t track = 0U;
         track < track_count;
         ++track) {
        const auto identity =
            static_cast<std::uintptr_t>(track + 1U);
        expect(
            index.insert(identity, track / 4U),
            "worker track index admits every bounded retained track");
    }
    expect(
        index.insert(1U, 999U),
        "duplicate track identities are accepted before publication");
    index.mark_complete();
    expect(
        index.size() == track_count &&
            index.current_for(generation) &&
            !index.current_for(generation + 1U),
        "completed worker index is immutable-current only for its generation");
    expect(
        index.find(1U) == 0U,
        "duplicate track identities preserve the first deterministic album");

    for (std::size_t track = 0U;
         track < track_count;
         track += 997U) {
        expect(
            index.find(
                static_cast<std::uintptr_t>(track + 1U)) ==
                track / 4U,
            "large worker index resolves sampled tracks without an album walk");
    }
    expect(
        index.find(
            static_cast<std::uintptr_t>(track_count + 1U)) ==
            RuntimeTrackIndex::no_album,
        "large worker index rejects a missing track");
    RuntimeTrackIndex incomplete;
    expect(
        incomplete.reset(generation + 1U, 4096U) &&
            incomplete.insert(1U, 0U) &&
            !incomplete.current_for(generation + 1U),
        "cancelled or incomplete worker indexes cannot be published");
    incomplete.mark_complete();
    expect(
        incomplete.current_for(generation + 1U) &&
            !incomplete.current_for(generation),
        "a newer complete generation rejects stale publication requests");
    incomplete.discard();
    expect(
        incomplete.size() == 0U &&
            !incomplete.current_for(generation + 1U) &&
            incomplete.find(1U) ==
                RuntimeTrackIndex::no_album,
        "discarded worker indexes retain no partial lookup state");
}

} // namespace

int main() {
    test_configuration();
    test_configuration_effect_policy();
    test_console_diagnostics_policy();
    test_background_policy();
    test_album_art_backdrop_policy();
    test_selection_handoff_policy();
    test_empty_single_and_identity();
    test_snapshot_cancellation();
    test_projection_bundle_publication();
    test_ten_thousand_library();
    test_hundred_thousand_library();
    test_smart_indexed_search();
    test_virtualization_and_resources();
    test_render_modes();
    test_runtime_grouping_policy();
    test_gpu_artwork_frame_index_policy();
    test_extended_media_routing_contract();
    test_worker_built_track_index();
    if (failures != 0U) {
        std::cerr << failures << " of " << assertions
                  << " library-core assertions failed.\n";
        return 1;
    }
    std::cout << "Passed " << assertions
              << " deterministic library-core assertions, including "
                 "100,000 albums.\n";
    return 0;
}
