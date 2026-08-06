// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include "artwork_frame_style.h"
#include "library_artwork_size_policy.h"
#include "library_table_interaction_policy.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace samuel::library_visualizer::menu_policy {

// Context-menu numeric presets are explicit, sorted, and bounded. They avoid
// stateful +/- commands while keeping the serialized configuration contract
// unchanged and making future UI exposure a data-only extension.
inline constexpr std::array<int, 12> row_height_dip{
    20, 24, 28, 30, 32, 36, 40, 44, 48, 56, 64, 80};
inline constexpr std::array<int, 14> artwork_region_percent{
    20, 25, 30, 35, 40, 45, 50,
    55, 60, 65, 70, 75, 80, 85};
inline constexpr std::array<int, 12> artwork_table_gap_dip{
    0, 4, 8, 12, 16, 20, 24, 32, 40, 48, 64, 96};
inline constexpr std::array<int, 11> percentage{
    0, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100};
inline constexpr auto single_cover_size_percent =
    artwork_size_policy::single_cover_size_percent;
inline constexpr auto marquee_hover_delay_ms =
    table_interaction_policy::marquee_hover_delay_ms;
inline constexpr std::array<artwork_frame_style::BorderWeight, 7>
    border_weight{{
        artwork_frame_style::BorderWeight::off,
        artwork_frame_style::BorderWeight::minimal,
        artwork_frame_style::BorderWeight::fine,
        artwork_frame_style::BorderWeight::defined,
        artwork_frame_style::BorderWeight::bold,
        artwork_frame_style::BorderWeight::heavy,
        artwork_frame_style::BorderWeight::maximum}};
inline constexpr std::array<artwork_frame_style::ShadowDepth, 6>
    shadow_depth{{
        artwork_frame_style::ShadowDepth::off,
        artwork_frame_style::ShadowDepth::soft,
        artwork_frame_style::ShadowDepth::balanced,
        artwork_frame_style::ShadowDepth::strong,
        artwork_frame_style::ShadowDepth::deep,
        artwork_frame_style::ShadowDepth::maximum}};
inline constexpr std::array<artwork_frame_style::BorderTone, 4>
    border_tone{{
        artwork_frame_style::BorderTone::album_accent,
        artwork_frame_style::BorderTone::adaptive_contrast,
        artwork_frame_style::BorderTone::bright_neutral,
        artwork_frame_style::BorderTone::dark_neutral}};

enum class Group : std::uint8_t {
    unknown = 0,
    media,
    browse_view,
    browse_sort,
    browse_follow,
    browse_navigation,
    browse_search,
    appearance_presentation,
    appearance_columns,
    appearance_layout,
    appearance_frame,
    appearance_motion,
    background_source,
    background_appearance,
    background_motion,
    background_action,
    maintenance,
    diagnostics,
};

enum class ItemKind : std::uint8_t {
    none = 0,
    radio,
    toggle,
    action,
};

enum class Command : std::uint32_t {
    play = 1,
    enqueue,
    native_actions,

    single_cover = 100,
    mosaic = 104,

    view_artist_album_year = 200,
    view_folder,
    view_album,
    view_artist,
    view_genre,
    view_year,

    sort_ascending = 250,
    sort_descending,

    follow_selection = 300,
    follow_playback,

    thumbnails = 400,
    year,
    tracks,
    wrap = 404,

    background_artwork = 550,
    background_custom,
    background_choose,
    background_animation,
    background_reset,

    clear_search = 600,
    rebuild,
    reset,

    console_diagnostics = 650,
    console_snapshot,

    row_value_base = 1000,
    artwork_value_base = 1100,
    gap_value_base = 1200,
    tint_value_base = 1300,
    scrim_value_base = 1400,
    album_art_blur_value_base = 1500,
    glass_value_base = 1600,
    single_cover_size_value_base = 1700,
    border_weight_value_base = 1800,
    shadow_depth_value_base = 1900,
    border_tone_value_base = 2000,
    marquee_hover_delay_value_base = 2100,
};

struct TopologyItem {
    Command command = Command::reset;
    Group group = Group::unknown;
    ItemKind kind = ItemKind::none;
};

// Fixed commands are ordered by their visible hierarchy, not by numeric ID.
// Direct numeric ranges are classified by group_of()/kind_of().
inline constexpr std::array<TopologyItem, 29> topology{{
    {Command::enqueue, Group::media, ItemKind::action},
    {Command::play, Group::media, ItemKind::action},
    {Command::native_actions, Group::media, ItemKind::action},

    {Command::view_artist_album_year, Group::browse_view, ItemKind::radio},
    {Command::view_folder, Group::browse_view, ItemKind::radio},
    {Command::view_album, Group::browse_view, ItemKind::radio},
    {Command::view_artist, Group::browse_view, ItemKind::radio},
    {Command::view_genre, Group::browse_view, ItemKind::radio},
    {Command::view_year, Group::browse_view, ItemKind::radio},
    {Command::sort_ascending, Group::browse_sort, ItemKind::radio},
    {Command::sort_descending, Group::browse_sort, ItemKind::radio},
    {Command::follow_selection, Group::browse_follow, ItemKind::radio},
    {Command::follow_playback, Group::browse_follow, ItemKind::radio},
    {Command::wrap, Group::browse_navigation, ItemKind::toggle},
    {Command::clear_search, Group::browse_search, ItemKind::action},

    {Command::single_cover, Group::appearance_presentation, ItemKind::radio},
    {Command::mosaic, Group::appearance_presentation, ItemKind::radio},
    {Command::thumbnails, Group::appearance_columns, ItemKind::toggle},
    {Command::year, Group::appearance_columns, ItemKind::toggle},
    {Command::tracks, Group::appearance_columns, ItemKind::toggle},

    {Command::background_artwork, Group::background_source, ItemKind::radio},
    {Command::background_custom, Group::background_source, ItemKind::radio},
    {Command::background_choose, Group::background_action, ItemKind::action},
    {Command::background_animation, Group::background_motion, ItemKind::toggle},
    {Command::background_reset, Group::background_action, ItemKind::action},

    {Command::rebuild, Group::maintenance, ItemKind::action},
    {Command::reset, Group::maintenance, ItemKind::action},
    {Command::console_diagnostics, Group::diagnostics, ItemKind::toggle},
    {Command::console_snapshot, Group::diagnostics, ItemKind::action},
}};

constexpr std::uint32_t id(Command command) noexcept {
    return static_cast<std::uint32_t>(command);
}

constexpr Command offset_command(
    Command base,
    std::size_t offset) noexcept {
    return static_cast<Command>(
        id(base) + static_cast<std::uint32_t>(offset));
}

constexpr bool in_range(
    Command command,
    Command base,
    std::size_t count) noexcept {
    return id(command) >= id(base) &&
           id(command) <
               id(base) + static_cast<std::uint32_t>(count);
}

constexpr Command row_command(std::size_t index) noexcept {
    return offset_command(Command::row_value_base, index);
}

constexpr Command artwork_command(std::size_t index) noexcept {
    return offset_command(Command::artwork_value_base, index);
}

constexpr Command gap_command(std::size_t index) noexcept {
    return offset_command(Command::gap_value_base, index);
}

constexpr Command tint_command(std::size_t index) noexcept {
    return offset_command(Command::tint_value_base, index);
}

constexpr Command scrim_command(std::size_t index) noexcept {
    return offset_command(Command::scrim_value_base, index);
}

constexpr Command album_art_blur_command(
    std::size_t index) noexcept {
    return offset_command(
        Command::album_art_blur_value_base, index);
}

constexpr Command glass_command(std::size_t index) noexcept {
    return offset_command(
        Command::glass_value_base, index);
}

constexpr Command single_cover_size_command(
    std::size_t index) noexcept {
    return offset_command(
        Command::single_cover_size_value_base, index);
}

constexpr Command border_weight_command(
    std::size_t index) noexcept {
    return offset_command(
        Command::border_weight_value_base, index);
}

constexpr Command shadow_depth_command(
    std::size_t index) noexcept {
    return offset_command(
        Command::shadow_depth_value_base, index);
}

constexpr Command border_tone_command(
    std::size_t index) noexcept {
    return offset_command(
        Command::border_tone_value_base, index);
}

constexpr Command marquee_hover_delay_command(
    std::size_t index) noexcept {
    return offset_command(
        Command::marquee_hover_delay_value_base, index);
}

constexpr bool is_row_command(Command command) noexcept {
    return in_range(
        command, Command::row_value_base, row_height_dip.size());
}

constexpr bool is_artwork_command(Command command) noexcept {
    return in_range(
        command,
        Command::artwork_value_base,
        artwork_region_percent.size());
}

constexpr bool is_gap_command(Command command) noexcept {
    return in_range(
        command,
        Command::gap_value_base,
        artwork_table_gap_dip.size());
}

constexpr bool is_tint_command(Command command) noexcept {
    return in_range(
        command, Command::tint_value_base, percentage.size());
}

constexpr bool is_scrim_command(Command command) noexcept {
    return in_range(
        command, Command::scrim_value_base, percentage.size());
}

constexpr bool is_album_art_blur_command(
    Command command) noexcept {
    return in_range(
        command,
        Command::album_art_blur_value_base,
        percentage.size());
}

constexpr bool is_glass_command(Command command) noexcept {
    return in_range(
        command,
        Command::glass_value_base,
        percentage.size());
}

constexpr bool is_single_cover_size_command(
    Command command) noexcept {
    return in_range(
        command,
        Command::single_cover_size_value_base,
        single_cover_size_percent.size());
}

constexpr bool is_border_weight_command(
    Command command) noexcept {
    return in_range(
        command,
        Command::border_weight_value_base,
        border_weight.size());
}

constexpr bool is_shadow_depth_command(
    Command command) noexcept {
    return in_range(
        command,
        Command::shadow_depth_value_base,
        shadow_depth.size());
}

constexpr bool is_border_tone_command(
    Command command) noexcept {
    return in_range(
        command,
        Command::border_tone_value_base,
        border_tone.size());
}

constexpr bool is_marquee_hover_delay_command(
    Command command) noexcept {
    return in_range(
        command,
        Command::marquee_hover_delay_value_base,
        marquee_hover_delay_ms.size());
}
constexpr bool is_presentation_command(Command command) noexcept {
    return command == Command::single_cover ||
           command == Command::mosaic;
}

constexpr bool is_view_command(Command command) noexcept {
    return in_range(
        command, Command::view_artist_album_year, 6U);
}

constexpr std::size_t command_index(
    Command command,
    Command base) noexcept {
    return static_cast<std::size_t>(id(command) - id(base));
}

constexpr Group group_of(Command command) noexcept {
    if (is_row_command(command) ||
        is_artwork_command(command) ||
        is_gap_command(command) ||
        is_single_cover_size_command(command)) {
        return Group::appearance_layout;
    }
    if (is_marquee_hover_delay_command(command)) {
        return Group::appearance_motion;
    }
    if (is_tint_command(command) ||
        is_scrim_command(command)) {
        return Group::background_appearance;
    }
    if (is_album_art_blur_command(command) ||
        is_glass_command(command)) {
        return Group::background_appearance;
    }
    if (is_border_weight_command(command) ||
        is_shadow_depth_command(command) ||
        is_border_tone_command(command)) {
        return Group::appearance_frame;
    }
    for (const auto& item : topology) {
        if (item.command == command) {
            return item.group;
        }
    }
    return Group::unknown;
}

constexpr ItemKind kind_of(Command command) noexcept {
    if (is_row_command(command) ||
        is_artwork_command(command) ||
        is_gap_command(command) ||
        is_single_cover_size_command(command) ||
        is_tint_command(command) ||
        is_scrim_command(command) ||
        is_album_art_blur_command(command) ||
        is_glass_command(command) ||
        is_border_weight_command(command) ||
        is_shadow_depth_command(command) ||
        is_border_tone_command(command) ||
        is_marquee_hover_delay_command(command)) {
        return ItemKind::radio;
    }
    for (const auto& item : topology) {
        if (item.command == command) {
            return item.kind;
        }
    }
    return ItemKind::none;
}

constexpr bool fixed_commands_are_unique() noexcept {
    for (std::size_t left = 0U; left < topology.size(); ++left) {
        for (std::size_t right = left + 1U;
             right < topology.size();
             ++right) {
            if (topology[left].command == topology[right].command) {
                return false;
            }
        }
    }
    return true;
}

constexpr bool command_ranges_are_disjoint() noexcept {
    const std::array<std::pair<Command, std::size_t>, 12> ranges{{
        {Command::row_value_base, row_height_dip.size()},
        {Command::artwork_value_base, artwork_region_percent.size()},
        {Command::gap_value_base, artwork_table_gap_dip.size()},
        {Command::tint_value_base, percentage.size()},
        {Command::scrim_value_base, percentage.size()},
        {Command::album_art_blur_value_base, percentage.size()},
        {Command::glass_value_base, percentage.size()},
        {Command::single_cover_size_value_base,
         single_cover_size_percent.size()},
        {Command::border_weight_value_base, border_weight.size()},
        {Command::shadow_depth_value_base, shadow_depth.size()},
        {Command::border_tone_value_base, border_tone.size()},
        {Command::marquee_hover_delay_value_base,
         marquee_hover_delay_ms.size()},
    }};
    for (std::size_t left = 0U; left < ranges.size(); ++left) {
        const auto left_end =
            id(ranges[left].first) +
            static_cast<std::uint32_t>(ranges[left].second);
        for (std::size_t right = left + 1U;
             right < ranges.size();
             ++right) {
            if (left_end > id(ranges[right].first)) {
                return false;
            }
        }
        for (const auto& item : topology) {
            if (in_range(
                    item.command,
                    ranges[left].first,
                    ranges[left].second)) {
                return false;
            }
        }
    }
    return true;
}

enum class Invalidation : std::uint8_t {
    none = 0,
    stage,
    table,
    full,
};

struct Effects {
    bool update_animation_timer = false;
    bool reveal_selection = false;
    bool advance_artwork_generation = false;
    bool schedule_artwork = false;
    Invalidation invalidation = Invalidation::none;
    bool reset_marquee = false;
};

inline constexpr Effects state_only{};
inline constexpr Effects stage_only{
    false, false, false, false, Invalidation::stage};
inline constexpr Effects stage_motion{
    true, false, false, false, Invalidation::stage};
inline constexpr Effects table_only{
    false, false, false, false, Invalidation::table};
inline constexpr Effects marquee_timing{
    false, false, false, false, Invalidation::table, true};
inline constexpr Effects table_and_artwork{
    false, false, true, true, Invalidation::table};
inline constexpr Effects row_layout_and_artwork{
    false, true, true, true, Invalidation::table};
inline constexpr Effects full_layout_and_artwork{
    false, true, true, true, Invalidation::full};

constexpr Effects if_changed(
    bool changed,
    Effects effects) noexcept {
    return changed ? effects : Effects{};
}

constexpr bool empty(Effects effects) noexcept {
    return !effects.update_animation_timer &&
           !effects.reveal_selection &&
           !effects.advance_artwork_generation &&
           !effects.schedule_artwork &&
           !effects.reset_marquee &&
           effects.invalidation == Invalidation::none;
}

template <std::size_t Size>
constexpr bool strictly_increasing(
    const std::array<int, Size>& values) noexcept {
    for (std::size_t index = 1U; index < Size; ++index) {
        if (values[index] <= values[index - 1U]) {
            return false;
        }
    }
    return true;
}

static_assert(strictly_increasing(row_height_dip));
static_assert(strictly_increasing(artwork_region_percent));
static_assert(strictly_increasing(artwork_table_gap_dip));
static_assert(strictly_increasing(percentage));
static_assert(strictly_increasing(single_cover_size_percent));
static_assert(strictly_increasing(marquee_hover_delay_ms));
static_assert(
    border_weight.front() == artwork_frame_style::BorderWeight::off &&
    border_weight.back() ==
        artwork_frame_style::BorderWeight::maximum);
static_assert(
    shadow_depth.front() == artwork_frame_style::ShadowDepth::off &&
    shadow_depth.back() ==
        artwork_frame_style::ShadowDepth::maximum);
static_assert(
    border_tone.front() ==
            artwork_frame_style::BorderTone::album_accent &&
        border_tone.back() ==
            artwork_frame_style::BorderTone::dark_neutral);
static_assert(fixed_commands_are_unique());
static_assert(command_ranges_are_disjoint());
static_assert(
    group_of(Command::native_actions) == Group::media &&
    kind_of(Command::native_actions) == ItemKind::action);
static_assert(
    group_of(Command::sort_descending) == Group::browse_sort &&
    kind_of(Command::sort_descending) == ItemKind::radio);
static_assert(
    group_of(Command::background_choose) ==
        Group::background_action);

} // namespace samuel::library_visualizer::menu_policy
