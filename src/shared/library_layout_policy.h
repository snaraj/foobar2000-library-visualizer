// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include "library_table_interaction_policy.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace samuel::library_visualizer::layout_policy {

// All coordinates use physical client pixels. A zero-area rectangle is valid.
// right()/bottom() deliberately return 64-bit values so hostile INT_MAX host
// dimensions cannot overflow while invariants are checked.
struct Rect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;

    constexpr std::int64_t right() const noexcept {
        return static_cast<std::int64_t>(x) + width;
    }

    constexpr std::int64_t bottom() const noexcept {
        return static_cast<std::int64_t>(y) + height;
    }

    constexpr bool empty() const noexcept {
        return width <= 0 || height <= 0;
    }
};

constexpr bool operator==(const Rect& left, const Rect& right) noexcept {
    return left.x == right.x && left.y == right.y &&
           left.width == right.width && left.height == right.height;
}

constexpr bool operator!=(const Rect& left, const Rect& right) noexcept {
    return !(left == right);
}

struct HorizontalBand {
    int x = 0;
    int width = 0;

    constexpr std::int64_t right() const noexcept {
        return static_cast<std::int64_t>(x) + width;
    }
};

enum class Breakpoint : std::uint8_t {
    compact,
    narrow,
    standard,
    wide,
    expansive
};

enum class ColumnId : std::uint8_t {
    none,
    thumbnail,
    artist,
    album,
    year,
    tracks
};

struct ColumnLayout {
    HorizontalBand thumbnail{};
    HorizontalBand artist{};
    HorizontalBand album{};
    HorizontalBand year{};
    HorizontalBand tracks{};
    bool show_thumbnail = false;
    bool show_artist = false;
    bool show_album = false;
    bool show_year = false;
    bool show_tracks = false;
};

inline constexpr int minimum_toolbar_height_dip = 32;
inline constexpr int maximum_toolbar_height_dip = 96;
inline constexpr int default_toolbar_height_dip = 36;
inline constexpr int search_toolbar_vertical_gap_dip = 4;

// Input values are normalized rather than trusted. artwork_percent is always
// constrained to 20..85; DPI is always constrained to 50..400 percent.
struct Options {
    int artwork_percent = 55;
    int artwork_table_gap_dip = 0;
    int toolbar_height_dip = default_toolbar_height_dip;
    int column_header_height_dip = 34;
    int row_height_dip = 44;
    int thumbnail_width_dip = 56;
    int horizontal_padding_dip = 12;
    int column_gap_dip = 8;
    // User visibility gates are combined with responsive breakpoints before
    // any gaps, width budgets, bands, hit targets, or drag policy are built.
    bool show_thumbnail = true;
    bool show_year = true;
    bool show_tracks = true;
    // Zero preserves the exact legacy responsive widths. A nonzero value is
    // the compact five-column profile committed by direct header dragging.
    std::uint64_t column_width_profile =
        table_interaction_policy::automatic_width_profile;
};

struct Layout {
    Rect client{};
    Rect artwork{};
    Rect artwork_table_gap{};
    Rect browser{};
    Rect column_header{};
    Rect rows_viewport{};
    Rect toolbar{};
    Rect view_selector{};
    Rect search_field{};
    ColumnLayout columns{};
    Breakpoint breakpoint = Breakpoint::compact;
    int dpi_percent = 100;
    int artwork_percent = 55;
    int row_height_px = 1;
};

enum class HitRegion : std::uint8_t {
    none,
    splitter,
    toolbar_splitter,
    artwork,
    browser_background,
    column_header,
    row,
    toolbar,
    view_selector,
    search_field
};

inline constexpr std::size_t no_row =
    std::numeric_limits<std::size_t>::max();

struct HitResult {
    HitRegion region = HitRegion::none;
    ColumnId column = ColumnId::none;
    std::size_t row = no_row;
};

struct ColumnSeparatorHit {
    bool hit = false;
    ColumnId left = ColumnId::none;
    ColumnId right = ColumnId::none;
    int boundary_x = 0;
};

struct WheelResult {
    std::size_t first_row = 0U;
    int remainder = 0;
};

namespace detail {

inline int clamp_int(int value, int minimum, int maximum) noexcept {
    return std::max(minimum, std::min(value, maximum));
}

inline int nonnegative_extent(int value) noexcept {
    return value > 0 ? value : 0;
}

inline int scaled_dip(int dip, int dpi_percent) noexcept {
    const auto bounded_dip = clamp_int(dip, 0, 4096);
    const auto bounded_dpi = clamp_int(dpi_percent, 50, 400);
    const auto value =
        (static_cast<std::int64_t>(bounded_dip) * bounded_dpi + 50) /
        100;
    return static_cast<int>(std::min<std::int64_t>(
        value, std::numeric_limits<int>::max()));
}

inline int effective_width_dip(int width, int dpi_percent) noexcept {
    const auto bounded_width = nonnegative_extent(width);
    const auto bounded_dpi = clamp_int(dpi_percent, 50, 400);
    const auto value =
        static_cast<std::int64_t>(bounded_width) * 100 / bounded_dpi;
    return static_cast<int>(std::min<std::int64_t>(
        value, std::numeric_limits<int>::max()));
}

inline int percent_of(int value, int percent) noexcept {
    const auto bounded_value = nonnegative_extent(value);
    const auto bounded_percent = clamp_int(percent, 0, 100);
    return static_cast<int>(
        static_cast<std::int64_t>(bounded_value) *
        bounded_percent / 100);
}

inline Rect clipped_rect(
    std::int64_t x,
    std::int64_t y,
    std::int64_t width,
    std::int64_t height,
    const Rect& client) noexcept {
    const auto client_right = client.right();
    const auto client_bottom = client.bottom();
    const auto left = std::max<std::int64_t>(
        client.x, std::min(x, client_right));
    const auto top = std::max<std::int64_t>(
        client.y, std::min(y, client_bottom));
    const auto requested_right =
        width > 0 ? std::min<std::int64_t>(
                        x + width, std::numeric_limits<int>::max())
                  : x;
    const auto requested_bottom =
        height > 0 ? std::min<std::int64_t>(
                         y + height, std::numeric_limits<int>::max())
                   : y;
    const auto right = std::max(
        left, std::min(requested_right, client_right));
    const auto bottom = std::max(
        top, std::min(requested_bottom, client_bottom));
    return {
        static_cast<int>(left),
        static_cast<int>(top),
        static_cast<int>(right - left),
        static_cast<int>(bottom - top)};
}

inline int visible_column_count(const ColumnLayout& columns) noexcept {
    return static_cast<int>(columns.show_thumbnail) +
           static_cast<int>(columns.show_artist) +
           static_cast<int>(columns.show_album) +
           static_cast<int>(columns.show_year) +
           static_cast<int>(columns.show_tracks);
}

inline HorizontalBand empty_band_at(int x) noexcept {
    return {x, 0};
}

inline Breakpoint choose_breakpoint(
    int client_width,
    int dpi_percent) noexcept {
    const auto width_dip =
        effective_width_dip(client_width, dpi_percent);
    if (width_dip < 300) {
        return Breakpoint::compact;
    }
    if (width_dip < 520) {
        return Breakpoint::narrow;
    }
    if (width_dip < 760) {
        return Breakpoint::standard;
    }
    if (width_dip < 1120) {
        return Breakpoint::wide;
    }
    return Breakpoint::expansive;
}

inline void set_column_visibility(
    Breakpoint breakpoint,
    ColumnLayout& columns) noexcept {
    columns.show_album = true;
    if (breakpoint == Breakpoint::compact) {
        return;
    }
    columns.show_artist = true;
    if (breakpoint == Breakpoint::narrow) {
        return;
    }
    columns.show_thumbnail = true;
    columns.show_year = true;
    if (breakpoint == Breakpoint::standard) {
        return;
    }
    columns.show_tracks = true;
}

inline HorizontalBand next_band(
    int& cursor,
    int width,
    int gap,
    bool has_following) noexcept {
    const HorizontalBand result{cursor, std::max(0, width)};
    const auto advanced =
        static_cast<std::int64_t>(cursor) + result.width +
        (has_following ? gap : 0);
    cursor = static_cast<int>(std::min<std::int64_t>(
        advanced, std::numeric_limits<int>::max()));
    return result;
}

inline void calculate_columns(
    Layout& layout,
    const Options& options) noexcept {
    auto& columns = layout.columns;
    set_column_visibility(layout.breakpoint, columns);
    columns.show_thumbnail =
        columns.show_thumbnail && options.show_thumbnail;
    columns.show_year = columns.show_year && options.show_year;
    columns.show_tracks = columns.show_tracks && options.show_tracks;
    const auto client_width = layout.client.width;
    const auto desired_padding =
        scaled_dip(options.horizontal_padding_dip, layout.dpi_percent);
    const auto padding = std::min(
        desired_padding, client_width / 4);
    const auto inner_width = std::max(
        0, client_width - padding * 2);
    const auto visible_count = visible_column_count(columns);
    const auto desired_gap =
        scaled_dip(options.column_gap_dip, layout.dpi_percent);
    const auto gap_count = std::max(0, visible_count - 1);
    const auto maximum_gap =
        gap_count > 0
            ? inner_width / std::max(1, visible_count * 2)
            : 0;
    const auto gap = std::min(desired_gap, maximum_gap);
    const auto gap_width = gap * gap_count;
    const auto column_space = std::max(0, inner_width - gap_width);

    const auto desired_thumbnail =
        scaled_dip(options.thumbnail_width_dip, layout.dpi_percent);
    const auto desired_year = scaled_dip(76, layout.dpi_percent);
    const auto desired_tracks = scaled_dip(68, layout.dpi_percent);
    const auto fixed_requested =
        (columns.show_thumbnail ? desired_thumbnail : 0) +
        (columns.show_year ? desired_year : 0) +
        (columns.show_tracks ? desired_tracks : 0);
    const auto flexible_count =
        static_cast<int>(columns.show_artist) +
        static_cast<int>(columns.show_album);
    const auto maximum_fixed =
        flexible_count > 0
            ? percent_of(column_space, 45)
            : column_space;
    const auto fixed_budget = std::min(fixed_requested, maximum_fixed);

    auto proportional_fixed = [fixed_requested, fixed_budget](
                                  int requested) noexcept {
        if (requested <= 0 || fixed_requested <= 0) {
            return 0;
        }
        return static_cast<int>(
            static_cast<std::int64_t>(fixed_budget) * requested /
            fixed_requested);
    };

    auto thumbnail_width = columns.show_thumbnail
                               ? proportional_fixed(desired_thumbnail)
                               : 0;
    auto year_width =
        columns.show_year ? proportional_fixed(desired_year) : 0;
    auto tracks_width =
        columns.show_tracks ? proportional_fixed(desired_tracks) : 0;
    // Give any integer-division remainder to the last visible fixed column.
    const auto assigned_fixed =
        thumbnail_width + year_width + tracks_width;
    const auto fixed_remainder =
        std::max(0, fixed_budget - assigned_fixed);
    if (columns.show_tracks) {
        tracks_width += fixed_remainder;
    } else if (columns.show_year) {
        year_width += fixed_remainder;
    } else if (columns.show_thumbnail) {
        thumbnail_width += fixed_remainder;
    }

    const auto flexible_space =
        std::max(0, column_space - fixed_budget);
    auto artist_width = columns.show_artist
                            ? percent_of(flexible_space, 38)
                            : 0;
    auto album_width = columns.show_album
                           ? flexible_space - artist_width
                           : 0;


    if (table_interaction_policy::normalize_width_profile(
            options.column_width_profile) !=
        table_interaction_policy::automatic_width_profile) {
        const table_interaction_policy::Visibility visibility{{
            columns.show_thumbnail,
            columns.show_artist,
            columns.show_album,
            columns.show_year,
            columns.show_tracks}};
        const auto resolved =
            table_interaction_policy::resolve_widths(
                column_space,
                layout.dpi_percent,
                visibility,
                options.column_width_profile);
        thumbnail_width = resolved.pixels[0U];
        artist_width = resolved.pixels[1U];
        album_width = resolved.pixels[2U];
        year_width = resolved.pixels[3U];
        tracks_width = resolved.pixels[4U];
    }
    auto cursor = padding;
    auto remaining_columns = visible_count;
    auto assign = [&cursor, gap, &remaining_columns](
                      bool visible,
                      int width,
                      HorizontalBand& destination) noexcept {
        if (!visible) {
            destination = empty_band_at(cursor);
            return;
        }
        --remaining_columns;
        destination = next_band(
            cursor, width, gap, remaining_columns > 0);
    };
    assign(
        columns.show_thumbnail,
        thumbnail_width,
        columns.thumbnail);
    assign(columns.show_artist, artist_width, columns.artist);
    assign(columns.show_album, album_width, columns.album);
    assign(columns.show_year, year_width, columns.year);
    assign(columns.show_tracks, tracks_width, columns.tracks);
}

inline Rect band_rect(
    const HorizontalBand& band,
    int y,
    int height,
    const Rect& client) noexcept {
    return clipped_rect(
        band.x, y, band.width, height, client);
}

inline ColumnId column_at_x(
    const ColumnLayout& columns,
    int x) noexcept {
    const auto in_band = [x](const HorizontalBand& band) noexcept {
        return band.width > 0 &&
               static_cast<std::int64_t>(x) >= band.x &&
               static_cast<std::int64_t>(x) < band.right();
    };
    if (columns.show_thumbnail && in_band(columns.thumbnail)) {
        return ColumnId::thumbnail;
    }
    if (columns.show_artist && in_band(columns.artist)) {
        return ColumnId::artist;
    }
    if (columns.show_album && in_band(columns.album)) {
        return ColumnId::album;
    }
    if (columns.show_year && in_band(columns.year)) {
        return ColumnId::year;
    }
    if (columns.show_tracks && in_band(columns.tracks)) {
        return ColumnId::tracks;
    }
    return ColumnId::none;
}

} // namespace detail

inline bool contains(const Rect& rect, int x, int y) noexcept {
    return !rect.empty() &&
           static_cast<std::int64_t>(x) >= rect.x &&
           static_cast<std::int64_t>(y) >= rect.y &&
           static_cast<std::int64_t>(x) < rect.right() &&
           static_cast<std::int64_t>(y) < rect.bottom();
}

inline bool is_inside(const Rect& outer, const Rect& inner) noexcept {
    return inner.width >= 0 && inner.height >= 0 &&
           static_cast<std::int64_t>(inner.x) >= outer.x &&
           static_cast<std::int64_t>(inner.y) >= outer.y &&
           inner.right() <= outer.right() &&
           inner.bottom() <= outer.bottom();
}

inline constexpr int splitter_hit_height_dip = 8;
inline constexpr int splitter_grip_width_dip = 28;
inline constexpr int splitter_grip_height_dip = 4;
inline constexpr int column_separator_hit_width_dip = 10;

// The interaction strip is deliberately larger than its visual grip. Both
// are derived from the published layout so painting, cursor feedback, and hit
// testing cannot disagree about the table's top edge.
inline Rect splitter_hit_rect(const Layout& layout) noexcept {
    const auto width = detail::nonnegative_extent(layout.client.width);
    const auto height = detail::nonnegative_extent(layout.client.height);
    if (width == 0 || height == 0) {
        return {layout.client.x, layout.client.y, 0, 0};
    }
    const auto requested = std::max(
        1,
        detail::scaled_dip(
            splitter_hit_height_dip, layout.dpi_percent));
    const auto strip_height = std::min(height, requested);
    const auto boundary = detail::clamp_int(
        layout.browser.y,
        layout.client.y,
        layout.client.y + height);
    const auto y = detail::clamp_int(
        boundary - strip_height / 2,
        layout.client.y,
        layout.client.y + height - strip_height);
    return {layout.client.x, y, width, strip_height};
}

inline Rect splitter_grip_rect(const Layout& layout) noexcept {
    const auto hit = splitter_hit_rect(layout);
    if (hit.empty()) {
        return {hit.x, hit.y, 0, 0};
    }
    const auto width = std::min(
        hit.width,
        std::max(
            1,
            detail::scaled_dip(
                splitter_grip_width_dip, layout.dpi_percent)));
    const auto height = std::min(
        hit.height,
        std::max(
            1,
            detail::scaled_dip(
                splitter_grip_height_dip, layout.dpi_percent)));
    return {
        hit.x + (hit.width - width) / 2,
        hit.y + (hit.height - height) / 2,
        width,
        height};
}

// The search toolbar owns a second top-edge splitter. Clip its full-width hit
// strip to the browser so even degenerate hosts cannot steal artwork input.
inline Rect toolbar_splitter_hit_rect(const Layout& layout) noexcept {
    const auto width = detail::nonnegative_extent(layout.browser.width);
    const auto height = detail::nonnegative_extent(layout.browser.height);
    if (width == 0 || height == 0 || layout.toolbar.empty()) {
        return {layout.browser.x, layout.browser.y, 0, 0};
    }
    const auto requested = std::max(
        1,
        detail::scaled_dip(
            splitter_hit_height_dip, layout.dpi_percent));
    const auto strip_height = std::min(height, requested);
    const auto browser_bottom = layout.browser.y + height;
    const auto boundary = detail::clamp_int(
        layout.toolbar.y, layout.browser.y, browser_bottom);
    const auto y = detail::clamp_int(
        boundary - strip_height / 2,
        layout.browser.y,
        browser_bottom - strip_height);
    return {layout.browser.x, y, width, strip_height};
}


// Maps pointer travel to the persisted 20..85 percentage without converting
// an unbounded intermediate to int. Win32 coordinates fit comfortably in the
// signed 64-bit multiplication, but the saturating branches also make the
// helper safe for synthetic hostile tests.
inline int shifted_artwork_percent(
    int starting_percent,
    std::int64_t pointer_delta_y,
    int client_height) noexcept {
    constexpr int minimum = 20;
    constexpr int maximum = 85;
    const auto starting = detail::clamp_int(
        starting_percent, minimum, maximum);
    if (client_height <= 0) {
        return starting;
    }

    const auto height = static_cast<std::int64_t>(client_height);
    constexpr auto maximum_delta =
        std::numeric_limits<std::int64_t>::max() / 100;
    if (pointer_delta_y >= maximum_delta) {
        return maximum;
    }
    if (pointer_delta_y <= -maximum_delta) {
        return minimum;
    }
    const auto scaled = pointer_delta_y * 100;
    auto rounded = scaled / height;
    const auto remainder = scaled % height;
    const auto rounding_threshold = (height + 1) / 2;
    if (remainder >= rounding_threshold) {
        ++rounded;
    } else if (remainder <= -rounding_threshold) {
        --rounded;
    }
    if (rounded >=
        static_cast<std::int64_t>(maximum - starting)) {
        return maximum;
    }
    if (rounded <=
        static_cast<std::int64_t>(minimum - starting)) {
        return minimum;
    }
    return starting + static_cast<int>(rounded);
}

// Convert physical pointer travel back to the persisted DIP height. The
// calculation always uses the capture baseline: downward motion shrinks the
// toolbar, upward motion grows it, and hostile deltas saturate before the
// signed multiplication can overflow.
inline int shifted_toolbar_height_dip(
    int starting_height_dip,
    std::int64_t pointer_delta_y_px,
    int dpi_percent) noexcept {
    const auto starting = detail::clamp_int(
        starting_height_dip,
        minimum_toolbar_height_dip,
        maximum_toolbar_height_dip);
    const auto normalized_dpi = detail::clamp_int(
        dpi_percent, 50, 400);
    constexpr auto maximum_delta =
        std::numeric_limits<std::int64_t>::max() / 100;
    if (pointer_delta_y_px >= maximum_delta) {
        return minimum_toolbar_height_dip;
    }
    if (pointer_delta_y_px <= -maximum_delta) {
        return maximum_toolbar_height_dip;
    }

    const auto scaled = pointer_delta_y_px * 100;
    auto rounded = scaled / normalized_dpi;
    const auto remainder = scaled % normalized_dpi;
    const auto rounding_threshold = (normalized_dpi + 1) / 2;
    if (remainder >= rounding_threshold) {
        ++rounded;
    } else if (remainder <= -rounding_threshold) {
        --rounded;
    }
    if (rounded >= static_cast<std::int64_t>(
                       starting - minimum_toolbar_height_dip)) {
        return minimum_toolbar_height_dip;
    }
    if (rounded <= static_cast<std::int64_t>(
                       starting - maximum_toolbar_height_dip)) {
        return maximum_toolbar_height_dip;
    }
    return starting - static_cast<int>(rounded);
}

// Produces a complete, non-overlapping vertical partition:
// artwork + optional cover/table gap + browser == client height. For clients
// at least two pixels tall, the top visual region and browser each retain at
// least one pixel. The gap is carved from the visual region so adding padding
// never pushes the table farther down the host panel.
inline Layout calculate(
    int client_width,
    int client_height,
    int dpi_percent,
    Options options = {}) noexcept {
    Layout result;
    result.client = {
        0,
        0,
        detail::nonnegative_extent(client_width),
        detail::nonnegative_extent(client_height)};
    result.dpi_percent =
        detail::clamp_int(dpi_percent, 50, 400);
    result.artwork_percent =
        detail::clamp_int(options.artwork_percent, 20, 85);
    options.artwork_table_gap_dip =
        detail::clamp_int(options.artwork_table_gap_dip, 0, 96);
    options.toolbar_height_dip =
        detail::clamp_int(
            options.toolbar_height_dip,
            minimum_toolbar_height_dip,
            maximum_toolbar_height_dip);
    options.column_header_height_dip =
        detail::clamp_int(options.column_header_height_dip, 18, 80);
    options.row_height_dip =
        detail::clamp_int(options.row_height_dip, 20, 96);
    options.thumbnail_width_dip =
        detail::clamp_int(options.thumbnail_width_dip, 32, 160);
    options.horizontal_padding_dip =
        detail::clamp_int(options.horizontal_padding_dip, 0, 64);
    options.column_gap_dip =
        detail::clamp_int(options.column_gap_dip, 0, 32);

    const auto height = result.client.height;
    auto artwork_region_height = static_cast<int>(
        (static_cast<std::int64_t>(height) *
             result.artwork_percent +
         50) /
        100);
    if (height == 1) {
        artwork_region_height = 1;
    } else if (height >= 2) {
        artwork_region_height =
            detail::clamp_int(artwork_region_height, 1, height - 1);
    }
    const auto requested_artwork_gap =
        detail::scaled_dip(
            options.artwork_table_gap_dip, result.dpi_percent);
    const auto artwork_gap_height = std::min(
        requested_artwork_gap,
        std::max(0, artwork_region_height - 1));
    const auto artwork_height =
        artwork_region_height - artwork_gap_height;
    const auto browser_height = height - artwork_region_height;
    result.artwork = {
        0, 0, result.client.width, artwork_height};
    result.artwork_table_gap = {
        0,
        artwork_height,
        result.client.width,
        artwork_gap_height};
    result.browser = {
        0,
        artwork_region_height,
        result.client.width,
        browser_height};

    const auto ideal_toolbar =
        detail::scaled_dip(
            options.toolbar_height_dip, result.dpi_percent);
    const auto ideal_header =
        detail::scaled_dip(
            options.column_header_height_dip, result.dpi_percent);
    auto toolbar_height = 0;
    auto header_height = 0;
    if (browser_height == 1) {
        toolbar_height = 1;
    } else if (browser_height == 2) {
        toolbar_height = 1;
        header_height = 1;
    } else if (browser_height >= 3) {
        // Header geometry depends only on the browser, never on the requested
        // toolbar height. A live toolbar drag can therefore invalidate exactly
        // the rows/toolbar union while the requested height remains monotonic.
        header_height = detail::clamp_int(
            std::max(
                1, detail::percent_of(browser_height, 25)),
            1,
            std::min(ideal_header, browser_height - 2));
        toolbar_height = detail::clamp_int(
            ideal_toolbar,
            1,
            browser_height - header_height - 1);
    }
    const auto rows_height = std::max(
        0, browser_height - toolbar_height - header_height);
    result.column_header = {
        0,
        artwork_region_height,
        result.client.width,
        header_height};
    result.rows_viewport = {
        0,
        artwork_region_height + header_height,
        result.client.width,
        rows_height};
    result.toolbar = {
        0,
        height - toolbar_height,
        result.client.width,
        toolbar_height};

    result.breakpoint = detail::choose_breakpoint(
        result.client.width, result.dpi_percent);
    result.row_height_px = std::max(
        1,
        detail::scaled_dip(
            options.row_height_dip, result.dpi_percent));
    detail::calculate_columns(result, options);

    const auto toolbar_padding = std::min(
        detail::scaled_dip(10, result.dpi_percent),
        result.toolbar.width / 4);
    const auto toolbar_splitter = toolbar_splitter_hit_rect(result);
    const auto splitter_clearance = static_cast<int>(std::clamp<std::int64_t>(
        toolbar_splitter.bottom() - result.toolbar.y,
        0,
        result.toolbar.height));
    const auto requested_toolbar_padding = detail::scaled_dip(
        search_toolbar_vertical_gap_dip, result.dpi_percent);
    // Clear the invisible resize strip by its actual physical-pixel extent.
    // Odd scaled hit heights can reach one pixel farther into the toolbar
    // than a separately rounded DIP inset.
    const auto toolbar_top_padding = std::min(
        result.toolbar.height,
        std::max(requested_toolbar_padding, splitter_clearance));
    const auto toolbar_bottom_padding = std::min(
        requested_toolbar_padding,
        std::max(0, result.toolbar.height - toolbar_top_padding));
    const auto toolbar_inner_x =
        result.toolbar.x + toolbar_padding;
    const auto toolbar_inner_width =
        std::max(0, result.toolbar.width - toolbar_padding * 2);
    const auto field_y =
        result.toolbar.y + toolbar_top_padding;
    const auto field_height = std::max(
        0,
        result.toolbar.height - toolbar_top_padding -
            toolbar_bottom_padding);
    // Grouping is intentionally a right-click-only action. The toolbar keeps
    // no selector pill, leaving one predictable, full-width search surface at
    // every supported breakpoint.
    result.view_selector = {
        toolbar_inner_x, field_y, 0, field_height};
    result.search_field = detail::clipped_rect(
        toolbar_inner_x,
        field_y,
        toolbar_inner_width,
        field_height,
        result.client);
    return result;
}

inline bool column_visible(
    const Layout& layout,
    ColumnId column) noexcept {
    switch (column) {
    case ColumnId::thumbnail:
        return layout.columns.show_thumbnail;
    case ColumnId::artist:
        return layout.columns.show_artist;
    case ColumnId::album:
        return layout.columns.show_album;
    case ColumnId::year:
        return layout.columns.show_year;
    case ColumnId::tracks:
        return layout.columns.show_tracks;
    default:
        return false;
    }
}

inline HorizontalBand column_band(
    const Layout& layout,
    ColumnId column) noexcept {
    switch (column) {
    case ColumnId::thumbnail:
        return layout.columns.thumbnail;
    case ColumnId::artist:
        return layout.columns.artist;
    case ColumnId::album:
        return layout.columns.album;
    case ColumnId::year:
        return layout.columns.year;
    case ColumnId::tracks:
        return layout.columns.tracks;
    default:
        return {};
    }
}
inline table_interaction_policy::Column table_column(
    ColumnId column) noexcept {
    switch (column) {
    case ColumnId::thumbnail:
        return table_interaction_policy::Column::cover;
    case ColumnId::artist:
        return table_interaction_policy::Column::artist;
    case ColumnId::album:
        return table_interaction_policy::Column::album;
    case ColumnId::year:
        return table_interaction_policy::Column::year;
    case ColumnId::tracks:
        return table_interaction_policy::Column::tracks;
    default:
        return table_interaction_policy::Column::count;
    }
}

inline ColumnId layout_column(
    table_interaction_policy::Column column) noexcept {
    switch (column) {
    case table_interaction_policy::Column::cover:
        return ColumnId::thumbnail;
    case table_interaction_policy::Column::artist:
        return ColumnId::artist;
    case table_interaction_policy::Column::album:
        return ColumnId::album;
    case table_interaction_policy::Column::year:
        return ColumnId::year;
    case table_interaction_policy::Column::tracks:
        return ColumnId::tracks;
    default:
        return ColumnId::none;
    }
}

inline table_interaction_policy::Visibility table_column_visibility(
    const Layout& layout) noexcept {
    return {{
        layout.columns.show_thumbnail,
        layout.columns.show_artist,
        layout.columns.show_album,
        layout.columns.show_year,
        layout.columns.show_tracks}};
}

inline table_interaction_policy::Widths table_column_widths(
    const Layout& layout) noexcept {
    table_interaction_policy::Widths result;
    constexpr std::array<ColumnId, 5> columns{{
        ColumnId::thumbnail,
        ColumnId::artist,
        ColumnId::album,
        ColumnId::year,
        ColumnId::tracks}};
    std::int64_t total = 0;
    for (std::size_t index = 0U; index < columns.size(); ++index) {
        if (!column_visible(layout, columns[index])) {
            continue;
        }
        result.pixels[index] =
            std::max(0, column_band(layout, columns[index]).width);
        total += result.pixels[index];
    }
    result.total_px = static_cast<int>(std::min<std::int64_t>(
        total, std::numeric_limits<int>::max()));
    return result;
}

inline std::array<table_interaction_policy::Band, 5>
table_column_bands(const Layout& layout) noexcept {
    return {{{
        layout.columns.thumbnail.x, layout.columns.thumbnail.width},
        {layout.columns.artist.x, layout.columns.artist.width},
        {layout.columns.album.x, layout.columns.album.width},
        {layout.columns.year.x, layout.columns.year.width},
        {layout.columns.tracks.x, layout.columns.tracks.width}}};
}

inline ColumnSeparatorHit column_separator_hit(
    const Layout& layout,
    int x,
    int y) noexcept {
    if (!contains(layout.column_header, x, y)) {
        return {};
    }
    const auto hit = table_interaction_policy::find_separator(
        table_column_bands(layout),
        table_column_visibility(layout),
        x,
        std::max(
            1,
            detail::scaled_dip(
                column_separator_hit_width_dip,
                layout.dpi_percent) / 2));
    return {
        hit.hit,
        layout_column(hit.left),
        layout_column(hit.right),
        hit.boundary_x};
}

inline table_interaction_policy::ResizeResult preview_column_resize(
    const Layout& layout,
    std::uint64_t starting_profile,
    ColumnId left,
    ColumnId right,
    int delta_px) noexcept {
    return table_interaction_policy::resize_adjacent(
        starting_profile,
        table_column_widths(layout),
        layout.dpi_percent,
        table_column_visibility(layout),
        table_column(left),
        table_column(right),
        delta_px);
}


inline Rect column_header_cell(
    const Layout& layout,
    ColumnId column) noexcept {
    if (!column_visible(layout, column)) {
        return {
            layout.column_header.x,
            layout.column_header.y,
            0,
            layout.column_header.height};
    }
    return detail::band_rect(
        column_band(layout, column),
        layout.column_header.y,
        layout.column_header.height,
        layout.client);
}

inline std::size_t visible_row_capacity(
    const Layout& layout) noexcept {
    if (layout.rows_viewport.height <= 0 ||
        layout.row_height_px <= 0) {
        return 0U;
    }
    const auto height =
        static_cast<std::uint64_t>(layout.rows_viewport.height);
    const auto row =
        static_cast<std::uint64_t>(layout.row_height_px);
    // Only count fully visible rows. Reporting a clipped trailing row makes
    // keyboard reveal, end-of-list clamping, and hit testing disagree about
    // what the user can actually see above the fixed search toolbar.
    return static_cast<std::size_t>(height / row);
}

// Navigation remains based on fully visible rows, while paint and hit testing
// may use one clipped trailing row to consume the otherwise inconsistent
// black remainder above the search toolbar. The extra work is fixed at one
// row and is exposed only when at least one complete row already fits.
inline std::size_t painted_row_capacity(
    const Layout& layout) noexcept {
    const auto complete = visible_row_capacity(layout);
    if (complete == 0U) {
        return 0U;
    }
    const auto height =
        static_cast<std::uint64_t>(layout.rows_viewport.height);
    const auto row =
        static_cast<std::uint64_t>(layout.row_height_px);
    return complete +
           static_cast<std::size_t>(height % row != 0U);
}

inline Rect visible_row_rect(
    const Layout& layout,
    std::size_t visible_offset) noexcept {
    if (layout.rows_viewport.empty() ||
        layout.row_height_px <= 0) {
        return {
            layout.rows_viewport.x,
            layout.rows_viewport.y,
            0,
            0};
    }
    const auto capacity = painted_row_capacity(layout);
    if (visible_offset >= capacity) {
        return {
            layout.rows_viewport.x,
            static_cast<int>(layout.rows_viewport.bottom()),
            0,
            0};
    }
    const auto offset_y =
        static_cast<std::uint64_t>(visible_offset) *
        static_cast<std::uint64_t>(layout.row_height_px);
    if (offset_y >=
        static_cast<std::uint64_t>(layout.rows_viewport.height)) {
        return {
            layout.rows_viewport.x,
            static_cast<int>(layout.rows_viewport.bottom()),
            0,
            0};
    }
    const auto remaining =
        static_cast<std::uint64_t>(layout.rows_viewport.height) -
        offset_y;
    const auto height = static_cast<int>(std::min<std::uint64_t>(
        static_cast<std::uint64_t>(layout.row_height_px),
        remaining));
    return {
        layout.rows_viewport.x,
        layout.rows_viewport.y + static_cast<int>(offset_y),
        layout.rows_viewport.width,
        height};
}

inline Rect visible_row_cell(
    const Layout& layout,
    std::size_t visible_offset,
    ColumnId column) noexcept {
    const auto row = visible_row_rect(layout, visible_offset);
    if (row.empty() || !column_visible(layout, column)) {
        return {row.x, row.y, 0, row.height};
    }
    return detail::band_rect(
        column_band(layout, column),
        row.y,
        row.height,
        layout.client);
}

inline std::size_t maximum_first_row(
    std::size_t total_rows,
    std::size_t visible_rows) noexcept {
    return visible_rows > 0U && total_rows > visible_rows
               ? total_rows - visible_rows
               : 0U;
}

inline std::size_t scroll_by_rows(
    std::size_t first_row,
    std::size_t total_rows,
    std::size_t visible_rows,
    std::int64_t delta_rows) noexcept {
    const auto maximum =
        maximum_first_row(total_rows, visible_rows);
    first_row = std::min(first_row, maximum);
    if (delta_rows >= 0) {
        const auto step =
            static_cast<std::uint64_t>(delta_rows);
        const auto remaining =
            static_cast<std::uint64_t>(maximum - first_row);
        return step >= remaining
                   ? maximum
                   : first_row + static_cast<std::size_t>(step);
    }
    const auto magnitude =
        static_cast<std::uint64_t>(-(delta_rows + 1)) + 1U;
    return magnitude >= static_cast<std::uint64_t>(first_row)
               ? 0U
               : first_row - static_cast<std::size_t>(magnitude);
}

// Positive direction pages down; negative direction pages up. A page keeps
// one context row when possible, matching familiar list-view behavior.
inline std::size_t page_by(
    std::size_t first_row,
    std::size_t total_rows,
    std::size_t visible_rows,
    int direction) noexcept {
    if (direction == 0) {
        return std::min(
            first_row,
            maximum_first_row(total_rows, visible_rows));
    }
    const auto page = std::max<std::size_t>(
        1U, visible_rows > 1U ? visible_rows - 1U : 1U);
    const auto bounded_page = std::min<std::size_t>(
        page,
        static_cast<std::size_t>(
            std::numeric_limits<std::int64_t>::max()));
    const auto signed_page =
        static_cast<std::int64_t>(bounded_page);
    return scroll_by_rows(
        first_row,
        total_rows,
        visible_rows,
        direction < 0 ? -signed_page : signed_page);
}

// Returns the smallest legal first row that fully reveals selection while
// preserving the current scroll position whenever selection is already shown.
inline std::size_t reveal_selection(
    std::size_t first_row,
    std::size_t total_rows,
    std::size_t visible_rows,
    std::size_t selection) noexcept {
    const auto maximum =
        maximum_first_row(total_rows, visible_rows);
    first_row = std::min(first_row, maximum);
    if (total_rows == 0U || visible_rows == 0U ||
        selection >= total_rows) {
        return first_row;
    }
    if (selection < first_row) {
        return selection;
    }
    if (selection - first_row >= visible_rows) {
        return std::min(
            maximum, selection - visible_rows + 1U);
    }
    return first_row;
}

// Accumulates high-resolution wheel deltas. Positive Win32 wheel deltas move
// toward earlier rows. Remainder is always in -119..119.
inline WheelResult apply_wheel(
    std::size_t first_row,
    std::size_t total_rows,
    std::size_t visible_rows,
    int wheel_delta,
    int prior_remainder,
    int rows_per_notch = 3) noexcept {
    constexpr std::int64_t wheel_delta_unit = 120;
    const auto normalized_remainder =
        detail::clamp_int(prior_remainder, -119, 119);
    const auto accumulated =
        static_cast<std::int64_t>(normalized_remainder) +
        wheel_delta;
    const auto notches = accumulated / wheel_delta_unit;
    const auto remainder = static_cast<int>(
        accumulated % wheel_delta_unit);
    const auto bounded_lines =
        detail::clamp_int(rows_per_notch, 1, 100);
    const auto row_delta =
        -notches * static_cast<std::int64_t>(bounded_lines);
    return {
        scroll_by_rows(
            first_row, total_rows, visible_rows, row_delta),
        remainder};
}

inline HitResult hit_test(
    const Layout& layout,
    int x,
    int y,
    std::size_t first_row,
    std::size_t total_rows) noexcept {
    if (!contains(layout.client, x, y)) {
        return {};
    }
    if (contains(splitter_hit_rect(layout), x, y)) {
        return {HitRegion::splitter, ColumnId::none, no_row};
    }
    if (contains(layout.artwork, x, y)) {
        return {HitRegion::artwork, ColumnId::none, no_row};
    }
    if (contains(toolbar_splitter_hit_rect(layout), x, y)) {
        return {
            HitRegion::toolbar_splitter, ColumnId::none, no_row};
    }
    if (contains(layout.search_field, x, y)) {
        return {HitRegion::search_field, ColumnId::none, no_row};
    }
    if (contains(layout.view_selector, x, y)) {
        return {HitRegion::view_selector, ColumnId::none, no_row};
    }
    if (contains(layout.toolbar, x, y)) {
        return {HitRegion::toolbar, ColumnId::none, no_row};
    }
    if (contains(layout.column_header, x, y)) {
        return {
            HitRegion::column_header,
            detail::column_at_x(layout.columns, x),
            no_row};
    }
    if (contains(layout.rows_viewport, x, y) &&
        layout.row_height_px > 0) {
        const auto offset = static_cast<std::size_t>(
            (y - layout.rows_viewport.y) /
            layout.row_height_px);
        if (offset < painted_row_capacity(layout) &&
            offset <=
            std::numeric_limits<std::size_t>::max() - first_row) {
            const auto row = first_row + offset;
            if (row < total_rows) {
                return {
                    HitRegion::row,
                    detail::column_at_x(layout.columns, x),
                    row};
            }
        }
        return {
            HitRegion::browser_background,
            ColumnId::none,
            no_row};
    }
    if (contains(layout.browser, x, y)) {
        return {
            HitRegion::browser_background,
            ColumnId::none,
            no_row};
    }
    return {};
}

// Cheap defensive invariant for debug assertions and property tests.
inline bool validate(const Layout& layout) noexcept {
    const std::array<Rect, 9> rectangles{
        layout.artwork,
        layout.artwork_table_gap,
        layout.browser,
        layout.column_header,
        layout.rows_viewport,
        layout.toolbar,
        layout.view_selector,
        layout.search_field,
        layout.client};
    for (const auto& rectangle : rectangles) {
        if (!is_inside(layout.client, rectangle)) {
            return false;
        }
    }
    if (layout.artwork.y != 0 ||
        layout.artwork_table_gap.y != layout.artwork.height ||
        layout.browser.y != layout.artwork_table_gap.bottom() ||
        layout.artwork.width != layout.client.width ||
        layout.artwork_table_gap.width != layout.client.width ||
        layout.browser.width != layout.client.width ||
        static_cast<std::int64_t>(layout.artwork.height) +
                layout.artwork_table_gap.height +
                layout.browser.height !=
            layout.client.height) {
        return false;
    }
    if (!is_inside(layout.browser, layout.column_header) ||
        !is_inside(layout.browser, layout.rows_viewport) ||
        !is_inside(layout.browser, layout.toolbar) ||
        layout.column_header.bottom() !=
            layout.rows_viewport.y ||
        layout.rows_viewport.bottom() != layout.toolbar.y) {
        return false;
    }
    if (layout.dpi_percent < 50 ||
        layout.dpi_percent > 400 ||
        layout.artwork_percent < 20 ||
        layout.artwork_percent > 85 ||
        layout.row_height_px < 1) {
        return false;
    }
    const std::array<ColumnId, 5> columns{
        ColumnId::thumbnail,
        ColumnId::artist,
        ColumnId::album,
        ColumnId::year,
        ColumnId::tracks};
    std::int64_t previous_right = 0;
    bool found_visible = false;
    for (const auto column : columns) {
        if (!column_visible(layout, column)) {
            continue;
        }
        const auto band = column_band(layout, column);
        if (band.x < 0 || band.width < 0 ||
            band.right() > layout.client.right() ||
            (found_visible && band.x < previous_right)) {
            return false;
        }
        found_visible = true;
        previous_right = band.right();
    }
    return layout.client.width == 0 ||
           (layout.columns.show_album && found_visible);
}

} // namespace samuel::library_visualizer::layout_policy
