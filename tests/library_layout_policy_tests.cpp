// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#include "../src/shared/library_layout_policy.h"
#include "../src/shared/library_menu_policy.h"
#include "../src/shared/library_drilldown_policy.h"
#include "../src/shared/library_visual_style.h"
#include "../src/shared/library_mosaic_policy.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <random>

namespace {

using namespace samuel::library_visualizer::layout_policy;
namespace visual_style =
    samuel::library_visualizer::visual_style;
namespace artwork_frame_style =
    samuel::library_visualizer::artwork_frame_style;
using samuel::library_visualizer::RenderMode;
namespace drilldown =
    samuel::library_visualizer::drilldown_policy;
namespace menu_policy =
    samuel::library_visualizer::menu_policy;
namespace mosaic_policy =
    samuel::library_visualizer::mosaic_policy;
namespace table_policy =
    samuel::library_visualizer::table_interaction_policy;

std::uint64_t assertions = 0U;
std::uint64_t failures = 0U;

void expect(bool condition, const char* message) {
    ++assertions;
    if (!condition) {
        ++failures;
        if (failures <= 32U) {
            std::cerr << "FAIL: " << message << '\n';
        }
    }
}

void expect_inside(
    const Rect& client,
    const Rect& rectangle,
    const char* message) {
    expect(is_inside(client, rectangle), message);
    expect(rectangle.width >= 0, "rectangle width is nonnegative");
    expect(rectangle.height >= 0, "rectangle height is nonnegative");
}

void verify_layout(const Layout& layout) {
    expect(validate(layout), "layout satisfies public invariant");
    expect_inside(layout.client, layout.artwork, "artwork is in client");
    expect_inside(
        layout.client,
        layout.artwork_table_gap,
        "artwork-to-table gap is in client");
    expect_inside(layout.client, layout.browser, "browser is in client");
    expect_inside(
        layout.client,
        layout.column_header,
        "column header is in client");
    expect_inside(
        layout.client,
        layout.rows_viewport,
        "rows viewport is in client");
    expect_inside(layout.client, layout.toolbar, "toolbar is in client");
    expect_inside(
        layout.client,
        layout.view_selector,
        "view selector is in client");
    expect_inside(
        layout.client,
        layout.search_field,
        "search field is in client");
    expect(
        layout.artwork.bottom() == layout.artwork_table_gap.y &&
            layout.artwork_table_gap.bottom() == layout.browser.y,
        "artwork, optional gap, and browser meet without overlap");
    expect(
        layout.column_header.bottom() == layout.rows_viewport.y,
        "header and rows meet without overlap");
    expect(
        layout.rows_viewport.bottom() == layout.toolbar.y,
        "rows and toolbar meet without overlap");
    expect(
        layout.toolbar.bottom() == layout.client.bottom(),
        "toolbar ends exactly at the client bottom");
    expect(
        layout.artwork_percent >= 20 &&
            layout.artwork_percent <= 85,
        "artwork setting remains in 20..85");
    expect(
        layout.dpi_percent >= 50 && layout.dpi_percent <= 400,
        "DPI remains in 50..400");
    expect(layout.row_height_px >= 1, "row height is always usable");

    const auto complete_rows = visible_row_capacity(layout);
    const auto painted_rows = painted_row_capacity(layout);
    expect(
        painted_rows >= complete_rows &&
            painted_rows <= complete_rows + 1U,
        "paint capacity adds at most one clipped trailing row");
    if (painted_rows > 0U) {
        const auto trailing = visible_row_rect(
            layout, painted_rows - 1U);
        expect(
            layout.rows_viewport.width == 0
                ? trailing.empty()
                : !trailing.empty() &&
                      trailing.bottom() ==
                          layout.rows_viewport.bottom(),
            "painted rows consume the viewport through the toolbar seam");
    }

    constexpr std::array<ColumnId, 5> columns{
        ColumnId::thumbnail,
        ColumnId::artist,
        ColumnId::album,
        ColumnId::year,
        ColumnId::tracks};
    std::int64_t last_right = 0;
    bool have_column = false;
    for (const auto column : columns) {
        const auto band = column_band(layout, column);
        const auto header = column_header_cell(layout, column);
        const auto row = visible_row_cell(layout, 0U, column);
        expect_inside(
            layout.client, header, "header cell is in client");
        expect_inside(layout.client, row, "row cell is in client");
        if (column_visible(layout, column)) {
            expect(band.width >= 0, "visible column has bounded width");
            expect(
                band.x >= 0 &&
                    band.right() <= layout.client.right(),
                "column horizontal band is in client");
            expect(
                !have_column || band.x >= last_right,
                "columns are monotonically ordered");
            have_column = true;
            last_right = band.right();
        }
    }
}

void test_exact_geometry() {
    const auto layout = calculate(1920, 1080, 100);
    verify_layout(layout);
    expect(
        layout.artwork ==
            Rect{0, 0, 1920, 594},
        "55 percent of 1080 is the exact art split");
    expect(
        layout.artwork_table_gap == Rect{0, 594, 1920, 0},
        "default layout spends no caption or gap pixels");
    expect(
        layout.browser ==
            Rect{0, 594, 1920, 486},
        "browser consumes the exact remainder");
    expect(
        layout.column_header ==
            Rect{0, 594, 1920, 34},
        "normal header uses configured DIP height");
    expect(
        layout.rows_viewport ==
            Rect{0, 628, 1920, 416},
        "normal rows consume the flexible middle");
    expect(
        layout.toolbar ==
            Rect{0, 1044, 1920, 36},
        "normal toolbar is bottom anchored");
    expect(
        layout.breakpoint == Breakpoint::expansive,
        "1920 DIP uses expansive breakpoint");
    expect(
        layout.columns.show_thumbnail &&
            layout.columns.show_artist &&
            layout.columns.show_album &&
            layout.columns.show_year &&
            layout.columns.show_tracks,
        "expansive layout exposes every requested column");
    expect(
        contains(layout.search_field, layout.search_field.x,
                 layout.search_field.y),
        "search field contains its first pixel");
    expect(
        !contains(
            layout.search_field,
            static_cast<int>(layout.search_field.right()),
            layout.search_field.y),
        "containment uses an exclusive right edge");
    expect(
        layout.view_selector.width == 0 &&
            layout.search_field.x == 10 &&
            layout.search_field.width == 1900,
        "right-click-only grouping leaves one full-width search field");
}

void test_artwork_table_gap() {
    Options options;
    options.artwork_table_gap_dip = 24;
    const auto layout = calculate(1000, 800, 150, options);
    verify_layout(layout);
    expect(
        layout.artwork_table_gap.height == 36,
        "configured cover-to-table gap scales from DIPs");
    expect(
        layout.artwork.height +
                layout.artwork_table_gap.height ==
            440,
        "gap is carved from the artwork region, not the table");
    expect(
        layout.column_header.y ==
            layout.artwork_table_gap.bottom(),
        "table begins immediately after the requested gap");

    options.artwork_table_gap_dip =
        std::numeric_limits<int>::max();
    const auto tiny = calculate(40, 3, 400, options);
    verify_layout(tiny);
    expect(
        tiny.artwork.height >= 1 &&
            tiny.artwork_table_gap.height <= 1,
        "hostile gap input preserves at least one artwork pixel");
}

void test_splitter_policy() {
    const auto layout = calculate(1000, 800, 100);
    const auto hit = splitter_hit_rect(layout);
    const auto grip = splitter_grip_rect(layout);
    expect(
        hit == Rect{0, 436, 1000, 8},
        "splitter hit strip is eight DIPs around the table edge");
    expect(
        grip == Rect{486, 438, 28, 4},
        "splitter grip is centered inside the larger hit strip");
    expect(
        hit_test(
            layout,
            hit.x,
            layout.browser.y,
            0U,
            100U).region == HitRegion::splitter,
        "splitter hit testing wins over artwork and table regions");

    const auto scaled = calculate(1000, 800, 150);
    const auto scaled_hit = splitter_hit_rect(scaled);
    const auto scaled_grip = splitter_grip_rect(scaled);
    expect(
        scaled_hit.height == 12 &&
            scaled_grip.width == 42 &&
            scaled_grip.height == 6,
        "splitter hit and grip geometry scale from DIPs");

    const auto tiny = calculate(1, 1, 400);
    expect(
        splitter_hit_rect(tiny) == Rect{0, 0, 1, 1} &&
            splitter_grip_rect(tiny) == Rect{0, 0, 1, 1},
        "tiny clients clip splitter geometry without losing containment");

    expect(
        shifted_artwork_percent(55, 80, 800) == 65 &&
            shifted_artwork_percent(55, -80, 800) == 45,
        "vertical pointer travel maps symmetrically to artwork percent");
    expect(
        shifted_artwork_percent(55, 4, 800) == 56 &&
            shifted_artwork_percent(55, -4, 800) == 54 &&
            shifted_artwork_percent(55, 3, 800) == 55,
        "half-percent travel rounds predictably without jitter");
    expect(
        shifted_artwork_percent(
            std::numeric_limits<int>::min(), 0, 800) == 20 &&
            shifted_artwork_percent(
                std::numeric_limits<int>::max(), 0, 800) == 85,
        "hostile starting percentages normalize before dragging");
    expect(
        shifted_artwork_percent(
            55,
            std::numeric_limits<std::int64_t>::max(),
            std::numeric_limits<int>::max()) == 85 &&
            shifted_artwork_percent(
                55,
                std::numeric_limits<std::int64_t>::min(),
                std::numeric_limits<int>::max()) == 20,
        "hostile pointer deltas saturate without multiplication overflow");
    expect(
        shifted_artwork_percent(55, 1000, 0) == 55 &&
            shifted_artwork_percent(55, -1000, -1) == 55,
        "zero and hostile client heights preserve the normalized start");

    constexpr auto near_limit =
        std::numeric_limits<std::int64_t>::max() / 100 - 1;
    constexpr std::array<std::int64_t, 9> deltas{
        std::numeric_limits<std::int64_t>::min(),
        -near_limit,
        -1000000,
        -1,
        0,
        1,
        1000000,
        near_limit,
        std::numeric_limits<std::int64_t>::max()};
    constexpr std::array<int, 5> heights{
        std::numeric_limits<int>::min(), 0, 1, 800,
        std::numeric_limits<int>::max()};
    for (const auto delta : deltas) {
        for (const auto height : heights) {
            const auto value =
                shifted_artwork_percent(55, delta, height);
            expect(
                value >= 20 && value <= 85,
                "every hostile splitter drag stays normalized");
        }
    }
}

void test_toolbar_splitter_policy() {
    expect(
        Options{}.toolbar_height_dip == default_toolbar_height_dip &&
            minimum_toolbar_height_dip == 32 &&
            default_toolbar_height_dip == 36 &&
            maximum_toolbar_height_dip == 96 &&
            search_toolbar_vertical_gap_dip == 4,
        "toolbar geometry uses one named 32..96 DIP policy and a slim four-DIP seam");

    const auto layout = calculate(1000, 800, 100);
    const auto hit = toolbar_splitter_hit_rect(layout);
    expect(
        layout.toolbar == Rect{0, 764, 1000, 36} &&
            hit == Rect{0, 760, 1000, 8},
        "toolbar splitter retains an invisible eight-DIP full-width hit strip");
    expect(
        layout.search_field.y == hit.bottom() &&
            layout.search_field.bottom() ==
                layout.toolbar.bottom() - 4,
        "the slim search field begins exactly below the invisible hit strip");
    expect(
        hit_test(
            layout,
            layout.client.width / 2,
            layout.toolbar.y - 1,
            0U,
            100U).region == HitRegion::toolbar_splitter &&
            hit_test(
                layout,
                layout.client.width / 2,
                layout.toolbar.y + 1,
                0U,
                100U).region == HitRegion::toolbar_splitter,
        "toolbar splitter wins hit testing before toolbar, search, and rows");

    const auto scaled = calculate(1000, 800, 150);
    const auto scaled_hit = toolbar_splitter_hit_rect(scaled);
    expect(
        scaled_hit.height == 12 &&
            scaled.search_field.y == scaled_hit.bottom() &&
            scaled.search_field.bottom() ==
                scaled.toolbar.bottom() - 6,
        "the invisible hit strip and slim seam scale together from DIPs");

    for (int dpi = 50; dpi <= 400; ++dpi) {
        const auto dpi_layout = calculate(1600, 1200, dpi);
        const auto dpi_hit = toolbar_splitter_hit_rect(dpi_layout);
        expect(
            dpi_layout.search_field.empty() ||
                dpi_layout.search_field.y >= dpi_hit.bottom(),
            "search input never overlaps the invisible splitter at arbitrary DPI");
    }

    Options constrained_minimum_options;
    constrained_minimum_options.toolbar_height_dip =
        minimum_toolbar_height_dip;
    Options constrained_default_options;
    constrained_default_options.toolbar_height_dip =
        default_toolbar_height_dip;
    Options constrained_tall_options;
    constrained_tall_options.toolbar_height_dip = 64;
    const auto constrained_minimum = calculate(
        800, 200, 100, constrained_minimum_options);
    const auto constrained_default = calculate(
        800, 200, 100, constrained_default_options);
    const auto constrained_tall = calculate(
        800, 200, 100, constrained_tall_options);
    expect(
        constrained_minimum.browser.height == 90 &&
            constrained_minimum.column_header.height == 22 &&
            constrained_default.column_header.height == 22 &&
            constrained_tall.column_header.height == 22 &&
            constrained_minimum.toolbar.height == 32 &&
            constrained_default.toolbar.height == 36 &&
            constrained_tall.toolbar.height == 64 &&
            constrained_minimum.rows_viewport.height == 36 &&
            constrained_default.rows_viewport.height == 32 &&
            constrained_tall.rows_viewport.height == 4,
        "constrained toolbar requests remain monotonic while the header stays fixed");

    const auto constrained_scaled_minimum = calculate(
        800, 300, 200, constrained_minimum_options);
    const auto constrained_scaled_default = calculate(
        800, 300, 200, constrained_default_options);
    const auto constrained_scaled_tall = calculate(
        800, 300, 200, constrained_tall_options);
    expect(
        constrained_scaled_minimum.column_header.height == 33 &&
            constrained_scaled_default.column_header.height == 33 &&
            constrained_scaled_tall.column_header.height == 33 &&
            constrained_scaled_minimum.toolbar.height == 64 &&
            constrained_scaled_default.toolbar.height == 72 &&
            constrained_scaled_tall.toolbar.height == 101 &&
            constrained_scaled_minimum.rows_viewport.height == 38 &&
            constrained_scaled_default.rows_viewport.height == 30 &&
            constrained_scaled_tall.rows_viewport.height == 1,
        "constrained toolbar drag remains effective and bounded at 200 percent DPI");

    const auto no_browser = calculate(1, 1, 400);
    const auto one_pixel_browser = calculate(1, 2, 400);
    expect(
        toolbar_splitter_hit_rect(no_browser) == Rect{0, 1, 0, 0},
        "a client without a browser exposes no toolbar splitter");
    expect(
        toolbar_splitter_hit_rect(one_pixel_browser) ==
                Rect{0, 1, 1, 1},
        "tiny browsers clip toolbar splitter geometry without escape");

    expect(
        shifted_toolbar_height_dip(48, 12, 100) == 36 &&
            shifted_toolbar_height_dip(48, -12, 100) == 60,
        "downward toolbar drag shrinks and upward drag grows symmetrically");
    expect(
        shifted_toolbar_height_dip(48, 6, 150) == 44 &&
            shifted_toolbar_height_dip(48, -6, 150) == 52 &&
            shifted_toolbar_height_dip(48, 1, 200) == 47 &&
            shifted_toolbar_height_dip(48, -1, 200) == 49,
        "physical pointer deltas round symmetrically across DPI scales");
    expect(
        shifted_toolbar_height_dip(
            std::numeric_limits<int>::min(), 0, 100) ==
                minimum_toolbar_height_dip &&
            shifted_toolbar_height_dip(
                std::numeric_limits<int>::max(), 0, 100) ==
                maximum_toolbar_height_dip,
        "hostile starting toolbar heights normalize before dragging");
    expect(
        shifted_toolbar_height_dip(
            48,
            std::numeric_limits<std::int64_t>::max(),
            std::numeric_limits<int>::min()) ==
                minimum_toolbar_height_dip &&
            shifted_toolbar_height_dip(
                48,
                std::numeric_limits<std::int64_t>::min(),
                std::numeric_limits<int>::max()) ==
                maximum_toolbar_height_dip,
        "hostile toolbar pointer deltas saturate without overflow");

    constexpr std::array<std::int64_t, 9> deltas{
        std::numeric_limits<std::int64_t>::min(),
        -1000000,
        -100,
        -1,
        0,
        1,
        100,
        1000000,
        std::numeric_limits<std::int64_t>::max()};
    constexpr std::array<int, 6> dpis{
        std::numeric_limits<int>::min(), 0, 50, 100, 400,
        std::numeric_limits<int>::max()};
    for (const auto delta : deltas) {
        for (const auto dpi : dpis) {
            const auto value = shifted_toolbar_height_dip(
                default_toolbar_height_dip, delta, dpi);
            expect(
                value >= minimum_toolbar_height_dip &&
                    value <= maximum_toolbar_height_dip,
                "every hostile toolbar drag stays normalized");
        }
    }
}

void test_table_column_resize_policy() {
    const auto legacy = calculate(1920, 1080, 100);
    expect(
        Options{}.column_width_profile ==
                table_policy::automatic_width_profile &&
            legacy.columns.thumbnail.x == 12 &&
            legacy.columns.thumbnail.width == 56 &&
            legacy.columns.artist.x == 76 &&
            legacy.columns.artist.width == 632 &&
            legacy.columns.album.x == 716 &&
            legacy.columns.album.width == 1032 &&
            legacy.columns.year.x == 1756 &&
            legacy.columns.year.width == 76 &&
            legacy.columns.tracks.x == 1840 &&
            legacy.columns.tracks.width == 68,
        "automatic profile zero preserves bit-for-bit legacy columns");

    constexpr std::array<ColumnId, 5> columns{{
        ColumnId::thumbnail,
        ColumnId::artist,
        ColumnId::album,
        ColumnId::year,
        ColumnId::tracks}};
    ColumnId previous = ColumnId::none;
    std::size_t separator_count = 0U;
    for (const auto column : columns) {
        if (!column_visible(legacy, column)) {
            continue;
        }
        if (previous != ColumnId::none) {
            const auto left = column_band(legacy, previous);
            const auto right = column_band(legacy, column);
            const auto boundary = static_cast<int>(
                left.right() + (right.x - left.right()) / 2);
            const auto hit = column_separator_hit(
                legacy,
                boundary,
                legacy.column_header.y +
                    legacy.column_header.height / 2);
            expect(
                hit.hit && hit.left == previous &&
                    hit.right == column &&
                    hit.boundary_x == boundary,
                "every visible adjacent column exposes one header separator");
            ++separator_count;
        }
        previous = column;
    }
    expect(separator_count == 4U,
        "the expansive five-column header exposes four separators");
    expect(
        !column_separator_hit(
             legacy,
             legacy.columns.album.x,
             legacy.rows_viewport.y)
             .hit,
        "separator hit testing is confined to the column header");

    const auto starting_widths = table_column_widths(legacy);
    const auto visibility = table_column_visibility(legacy);
    const auto resized = preview_column_resize(
        legacy,
        table_policy::automatic_width_profile,
        ColumnId::artist,
        ColumnId::album,
        120);
    const auto resized_left = preview_column_resize(
        legacy,
        table_policy::automatic_width_profile,
        ColumnId::artist,
        ColumnId::album,
        -120);
    expect(
        resized.valid && resized.changed &&
            resized_left.valid && resized_left.changed &&
            resized.profile != table_policy::automatic_width_profile,
        "either first drag direction promotes automatic geometry to a compact profile");
    expect(
        resized.widths.total_px == starting_widths.total_px &&
            resized.widths.pixels[1U] > starting_widths.pixels[1U] &&
            resized.widths.pixels[2U] < starting_widths.pixels[2U],
        "rightward drag transfers bounded width without changing table extent");
    expect(
        resized_left.widths.total_px == starting_widths.total_px &&
            resized_left.widths.pixels[1U] < starting_widths.pixels[1U] &&
            resized_left.widths.pixels[2U] > starting_widths.pixels[2U],
        "leftward drag from automatic geometry remains responsive and bounded");

    Options custom_options;
    custom_options.column_width_profile = resized.profile;
    const auto custom = calculate(1920, 1080, 100, custom_options);
    verify_layout(custom);
    expect(
        custom.columns.thumbnail.width == resized.widths.pixels[0U] &&
            custom.columns.artist.width == resized.widths.pixels[1U] &&
            custom.columns.album.width == resized.widths.pixels[2U] &&
            custom.columns.year.width == resized.widths.pixels[3U] &&
            custom.columns.tracks.width == resized.widths.pixels[4U],
        "committed profile reproduces the O(5) drag preview exactly");

    for (const int width : {320, 600, 900, 1920}) {
        const auto responsive = calculate(
            width, 720, 100, custom_options);
        verify_layout(responsive);
        const auto responsive_visibility =
            table_column_visibility(responsive);
        const auto responsive_widths = table_column_widths(responsive);
        std::int64_t sum = 0;
        for (std::size_t index = 0U;
             index < table_policy::column_count;
             ++index) {
            if (responsive_visibility.values[index]) {
                sum += responsive_widths.pixels[index];
            } else {
                expect(
                    responsive_widths.pixels[index] == 0,
                    "hidden responsive columns consume no width");
            }
        }
        expect(
            sum == responsive_widths.total_px,
            "dynamic visible-column normalization retains the exact width budget");
    }
    const auto custom_again =
        calculate(1920, 1080, 100, custom_options);
    expect(
        custom_again.columns.artist.width == custom.columns.artist.width &&
            custom_again.columns.album.width == custom.columns.album.width,
        "temporarily hidden columns retain their persisted preferences");

    Options optional_hidden = custom_options;
    optional_hidden.show_thumbnail = false;
    optional_hidden.show_year = false;
    optional_hidden.show_tracks = false;
    const auto hidden = calculate(1920, 1080, 100, optional_hidden);
    verify_layout(hidden);
    expect(
        !hidden.columns.show_thumbnail &&
            !hidden.columns.show_year &&
            !hidden.columns.show_tracks &&
            hidden.columns.thumbnail.width == 0 &&
            hidden.columns.year.width == 0 &&
            hidden.columns.tracks.width == 0,
        "user-hidden optional columns consume neither bands nor width");
    const auto hidden_boundary = static_cast<int>(
        hidden.columns.artist.right() +
        (hidden.columns.album.x - hidden.columns.artist.right()) / 2);
    const auto hidden_separator = column_separator_hit(
        hidden,
        hidden_boundary,
        hidden.column_header.y + hidden.column_header.height / 2);
    expect(
        hidden_separator.hit &&
            hidden_separator.left == ColumnId::artist &&
            hidden_separator.right == ColumnId::album,
        "removing optional columns leaves only real visible neighbors draggable");
    const auto hidden_resized = preview_column_resize(
        hidden,
        custom_options.column_width_profile,
        ColumnId::artist,
        ColumnId::album,
        -80);
    const auto hidden_base_weights = table_policy::width_weights(
        custom_options.column_width_profile);
    const auto hidden_resized_weights = table_policy::width_weights(
        hidden_resized.profile);
    expect(
        hidden_resized.valid && hidden_resized.changed &&
            hidden_resized_weights[0U] == hidden_base_weights[0U] &&
            hidden_resized_weights[3U] == hidden_base_weights[3U] &&
            hidden_resized_weights[4U] == hidden_base_weights[4U],
        "dragging visible neighbors preserves every hidden column preference");
    Options restored_options = custom_options;
    restored_options.column_width_profile = hidden_resized.profile;
    const auto restored = calculate(1920, 1080, 100, restored_options);
    expect(
        restored.columns.show_thumbnail && restored.columns.show_year &&
            restored.columns.show_tracks &&
            restored.columns.thumbnail.width > 0 &&
            restored.columns.year.width > 0 &&
            restored.columns.tracks.width > 0,
        "re-enabled optional columns recover their persisted nonzero bands");

    const auto no_delta = preview_column_resize(
        legacy,
        table_policy::automatic_width_profile,
        ColumnId::artist,
        ColumnId::album,
        0);
    expect(
        no_delta.valid && !no_delta.changed &&
            no_delta.profile == table_policy::automatic_width_profile &&
            no_delta.widths.pixels == starting_widths.pixels,
        "zero drag is a true no-op and does not leave automatic geometry");
    const auto nonadjacent = preview_column_resize(
        legacy, resized.profile, ColumnId::thumbnail,
        ColumnId::album, 100);
    expect(
        !nonadjacent.valid && !nonadjacent.changed,
        "a drag cannot skip another visible column");

    for (const auto hostile_profile : {
             table_policy::automatic_width_profile,
             std::numeric_limits<std::uint64_t>::max(),
             table_policy::width_profile_mask |
                 (std::uint64_t{0x3FFFU} << 50U)}) {
        for (const int available : {
                 0, 1, 17, 320, 3840,
                 std::numeric_limits<int>::max()}) {
            const auto bounded = table_policy::resolve_widths(
                available,
                std::numeric_limits<int>::max(),
                visibility,
                hostile_profile);
            std::int64_t sum = 0;
            for (const auto value : bounded.pixels) {
                expect(value >= 0,
                    "hostile profile resolution never emits a negative width");
                sum += value;
            }
            expect(
                sum == std::max(0, available) &&
                    bounded.total_px == std::max(0, available),
                "hostile profile resolution conserves its bounded pixel budget");
        }
    }
    const auto saturated_left = preview_column_resize(
        legacy, table_policy::automatic_width_profile,
        ColumnId::artist,
        ColumnId::album, std::numeric_limits<int>::min());
    const auto saturated_right = preview_column_resize(
        legacy, table_policy::automatic_width_profile,
        ColumnId::artist,
        ColumnId::album, std::numeric_limits<int>::max());
    expect(
        saturated_left.valid && saturated_left.changed &&
            saturated_right.valid && saturated_right.changed &&
            saturated_left.widths.total_px ==
                starting_widths.total_px &&
            saturated_right.widths.total_px ==
                starting_widths.total_px,
        "hostile drag deltas saturate while preserving the table extent");
    expect(
        saturated_left.widths.pixels[1U] >=
                table_policy::minimum_column_width_dip[1U] &&
            saturated_left.widths.pixels[1U] <=
                table_policy::minimum_column_width_dip[1U] + 1 &&
            saturated_right.widths.pixels[2U] >=
                table_policy::minimum_column_width_dip[2U] &&
            saturated_right.widths.pixels[2U] <=
                table_policy::minimum_column_width_dip[2U] + 1 &&
            saturated_left.widths.pixels[1U] <
                starting_widths.pixels[1U] &&
            saturated_right.widths.pixels[2U] <
                starting_widths.pixels[2U],
        "hostile drag saturation respects both adjacent DIP minima");
}

void test_generalized_title_marquee_policy() {
    expect(
        table_policy::default_marquee_hover_delay_ms == 800 &&
            table_policy::normalize_marquee_hover_delay_ms(
                std::numeric_limits<std::int64_t>::min()) == 250 &&
            table_policy::normalize_marquee_hover_delay_ms(
                std::numeric_limits<std::int64_t>::max()) == 3000,
        "marquee dwell defaults to 800 ms and clamps hostile values");
    expect(
        std::find(
            table_policy::marquee_hover_delay_ms.begin(),
            table_policy::marquee_hover_delay_ms.end(),
            800) != table_policy::marquee_hover_delay_ms.end() &&
            std::find(
                table_policy::marquee_hover_delay_ms.begin(),
                table_policy::marquee_hover_delay_ms.end(),
                1100) != table_policy::marquee_hover_delay_ms.end(),
        "direct marquee presets include both 800 and 1100 ms");

    using table_policy::MarqueeItem;
    using table_policy::MarqueeSource;
    using table_policy::MarqueeTarget;

    constexpr MarqueeTarget highlighted_album{
        MarqueeSource::highlighted,
        MarqueeItem::album,
        10U,
        table_policy::no_row,
        4U,
        220,
        120};
    constexpr MarqueeTarget focused_track{
        MarqueeSource::highlighted,
        MarqueeItem::track,
        10U,
        2U,
        5U,
        260,
        120};
    constexpr MarqueeTarget fitting_hover{
        MarqueeSource::hovered,
        MarqueeItem::album,
        11U,
        table_policy::no_row,
        6U,
        100,
        120};
    constexpr MarqueeTarget overflowing_hover{
        MarqueeSource::hovered,
        MarqueeItem::track,
        12U,
        3U,
        7U,
        240,
        120};

    expect(
        highlighted_album.valid() && focused_track.valid() &&
            fitting_hover.valid() && overflowing_hover.valid() &&
            !MarqueeTarget{}.valid(),
        "album, expanded-track, and pointer title targets have explicit valid identities");
    expect(
        table_policy::choose_marquee_target(
            MarqueeTarget{}, highlighted_album) == highlighted_album,
        "the highlighted album owns marquee when no pointer title is present");
    expect(
        table_policy::choose_marquee_target(
            MarqueeTarget{}, focused_track) == focused_track,
        "the focused expanded track owns marquee when no pointer title is present");
    expect(
        table_policy::choose_marquee_target(
            fitting_hover, focused_track) == fitting_hover,
        "a fitting hovered title suppresses highlighted scrolling by ownership precedence");
    expect(
        table_policy::choose_marquee_target(
            overflowing_hover, highlighted_album) == overflowing_hover,
        "an overflowing hovered title takes precedence over the highlighted album");

    table_policy::MarqueeState marquee;
    expect(
        marquee.resolve(highlighted_album, 1000U) &&
            marquee.active() &&
            marquee.target() == highlighted_album &&
            marquee.source() == MarqueeSource::highlighted &&
            marquee.item() == MarqueeItem::album &&
            marquee.stable_album_token() == 10U &&
            marquee.row() == 4U,
        "one generalized state accepts the highlighted overflowing album");
    expect(
        !marquee.resolve(highlighted_album, 1700U),
        "unchanged highlighted identity cannot restart its dwell");
    const auto before = marquee.sample(1799U, 800, 100);
    expect(
        before.eligible && before.waiting_for_dwell &&
            !before.animating && before.offset_px == 0.0F &&
            before.next_wake_ms == 1U,
        "overflow uses one bounded wake and remains still before 800 ms");
    const auto threshold = marquee.sample(1800U, 800, 100);
    expect(
        threshold.eligible && !threshold.waiting_for_dwell &&
            threshold.animating && threshold.offset_px == 0.0F &&
            threshold.next_wake_ms <=
                table_policy::marquee_frame_interval_ms,
        "motion begins exactly at the configured dwell threshold");
    const auto moving = marquee.sample(2300U, 800, 100);
    expect(
        moving.animating && moving.offset_px > 0.0F &&
            moving.offset_px < 100.0F &&
            moving.next_wake_ms <=
                table_policy::marquee_frame_interval_ms,
        "active marquee advances one smooth bounded offset");

    constexpr std::uint64_t travel_ms = 3334U;
    const auto held = marquee.sample(
        1000U + 800U + travel_ms + 100U, 800, 100);
    expect(
        held.animating && held.offset_px == 100.0F &&
            held.next_wake_ms >
                table_policy::marquee_frame_interval_ms,
        "the completed pass pauses at the readable text end without frame wakes");

    expect(
        marquee.resolve(focused_track, 6000U) &&
            marquee.source() == MarqueeSource::highlighted &&
            marquee.item() == MarqueeItem::track &&
            marquee.track_index() == 2U &&
            marquee.row() == 5U,
        "the focused expanded track replaces the album in the same state");
    const auto replacement = marquee.sample(6799U, 800, 200);
    expect(
        replacement.waiting_for_dwell && !replacement.animating &&
            replacement.offset_px == 0.0F,
        "a focused track cannot inherit its highlighted album phase");
    expect(
        marquee.resolve(
            table_policy::choose_marquee_target(
                fitting_hover, focused_track),
            7000U) &&
            marquee.target() == fitting_hover,
        "pointer ownership replaces highlighted track ownership in-place");
    const auto fitting = marquee.sample(9000U, 800, 100);
    expect(
        !fitting.eligible && !fitting.waiting_for_dwell &&
            !fitting.animating && fitting.offset_px == 0.0F &&
            fitting.next_wake_ms == 0U,
        "a fitting hovered title owns the state but creates no movement or timer");
    expect(
        marquee.resolve(
            table_policy::choose_marquee_target(
                overflowing_hover, focused_track),
            10000U) &&
            marquee.target() == overflowing_hover,
        "an overflowing hovered track replaces the fitting pointer owner");
    expect(
        marquee.sample(10800U, 800, 100).animating,
        "the hovered track begins scrolling at the configured threshold");

    expect(
        marquee.resolve(
            table_policy::choose_marquee_target(
                MarqueeTarget{}, focused_track),
            11000U) &&
            marquee.target() == focused_track,
        "pointer leave restores the focused highlighted track as the sole owner");
    const auto restored = marquee.sample(11799U, 800, 100);
    expect(
        restored.waiting_for_dwell && !restored.animating &&
            restored.next_wake_ms == 1U,
        "restored highlight starts a fresh dwell instead of inheriting hover motion");

    const auto rollback = marquee.sample(10500U, 800, 100);
    expect(
        rollback.waiting_for_dwell &&
            rollback.next_wake_ms == 800U,
        "clock rollback safely restarts one bounded dwell");
    expect(
        marquee.resolve(MarqueeTarget{}, 12000U) &&
            !marquee.sample(10000U, 800, 100).eligible &&
            !marquee.resolve(MarqueeTarget{}, 13000U),
        "an absent pointer and offscreen highlight clear the only state idempotently");
}

void test_breakpoints_and_tiny_clients() {
    const auto compact = calculate(299, 500, 100);
    const auto narrow = calculate(300, 500, 100);
    const auto standard = calculate(520, 500, 100);
    const auto wide = calculate(760, 500, 100);
    const auto expansive = calculate(1120, 500, 100);
    expect(
        compact.breakpoint == Breakpoint::compact &&
            compact.columns.show_album &&
            !compact.columns.show_artist &&
            !compact.columns.show_thumbnail &&
            !compact.columns.show_year &&
            !compact.columns.show_tracks,
        "compact breakpoint keeps only the album column");
    expect(
        narrow.breakpoint == Breakpoint::narrow &&
            narrow.columns.show_artist &&
            narrow.columns.show_album &&
            !narrow.columns.show_thumbnail &&
            !narrow.columns.show_year &&
            !narrow.columns.show_tracks,
        "narrow breakpoint keeps artist and album");
    expect(
        standard.breakpoint == Breakpoint::standard &&
            standard.columns.show_thumbnail &&
            standard.columns.show_artist &&
            standard.columns.show_album &&
            standard.columns.show_year &&
            !standard.columns.show_tracks,
        "standard breakpoint adds art and year");
    expect(
        wide.breakpoint == Breakpoint::wide &&
            wide.columns.show_tracks,
        "wide breakpoint exposes the track count");
    expect(
        expansive.breakpoint == Breakpoint::expansive &&
            expansive.columns.show_tracks,
        "expansive breakpoint retains every column");

    const auto dpi_200 = calculate(1039, 500, 200);
    const auto dpi_200_boundary = calculate(1040, 500, 200);
    expect(
        dpi_200.breakpoint == Breakpoint::narrow &&
            dpi_200_boundary.breakpoint == Breakpoint::standard,
        "breakpoints are based on DIPs rather than physical pixels");

    const auto zero = calculate(-1, std::numeric_limits<int>::min(), -1);
    const auto one = calculate(1, 1, 400);
    const auto two = calculate(1, 2, 50);
    verify_layout(zero);
    verify_layout(one);
    verify_layout(two);
    expect(
        zero.client == Rect{},
        "negative host dimensions normalize to an empty client");
    expect(
        one.artwork.height == 1 && one.browser.height == 0,
        "one-pixel height is assigned without overflow");
    expect(
        two.artwork.height == 1 && two.browser.height == 1,
        "two-pixel height preserves both unified regions");

    constexpr std::array<int, 12> widths{
        1, 2, 299, 300, 519, 520,
        759, 760, 1119, 1120, 1920, 15360};
    constexpr std::array<int, 5> dpis{50, 75, 100, 200, 400};
    for (const auto width : widths) {
        for (const auto dpi : dpis) {
            const auto responsive = calculate(width, 500, dpi);
            const auto scaled_padding =
                std::clamp((10 * dpi + 50) / 100, 0, 4096);
            const auto padding =
                std::min(scaled_padding, width / 4);
            expect(
                responsive.view_selector.width == 0 &&
                    responsive.search_field.x == padding &&
                    responsive.search_field.width ==
                        width - padding * 2,
                "search remains the sole full-width toolbar control at every breakpoint");
        }
    }
}

void test_hostile_options() {
    Options options;
    options.artwork_percent = std::numeric_limits<int>::min();
    options.artwork_table_gap_dip =
        std::numeric_limits<int>::max();
    options.toolbar_height_dip = std::numeric_limits<int>::max();
    options.column_header_height_dip =
        std::numeric_limits<int>::min();
    options.row_height_dip = std::numeric_limits<int>::max();
    options.thumbnail_width_dip =
        std::numeric_limits<int>::max();
    options.horizontal_padding_dip =
        std::numeric_limits<int>::max();
    options.column_gap_dip =
        std::numeric_limits<int>::min();
    const auto low = calculate(
        std::numeric_limits<int>::max(),
        std::numeric_limits<int>::max(),
        std::numeric_limits<int>::min(),
        options);
    verify_layout(low);
    expect(
        low.artwork_percent == 20 && low.dpi_percent == 50,
        "hostile low art and DPI values clamp");
    expect(
        low.row_height_px == 48,
        "hostile row DIP clamps before applying 50 percent DPI");

    options.artwork_percent = std::numeric_limits<int>::max();
    const auto high = calculate(
        15360,
        8640,
        std::numeric_limits<int>::max(),
        options);
    verify_layout(high);
    expect(
        high.artwork_percent == 85 && high.dpi_percent == 400,
        "hostile high art and DPI values clamp");
    expect(
        high.artwork.height == 6960 &&
            high.artwork_table_gap.height == 384,
        "16K-class geometry retains bounded artwork after the gap");
    expect(
        high.breakpoint == Breakpoint::expansive,
        "16K at 400 percent remains an expansive layout");

    Options toolbar_options;
    toolbar_options.toolbar_height_dip =
        std::numeric_limits<int>::min();
    const auto minimum_toolbar =
        calculate(1000, 1000, 100, toolbar_options);
    toolbar_options.toolbar_height_dip =
        std::numeric_limits<int>::max();
    const auto maximum_toolbar =
        calculate(1000, 1000, 100, toolbar_options);
    expect(
        minimum_toolbar.toolbar.height ==
                minimum_toolbar_height_dip &&
            maximum_toolbar.toolbar.height ==
                maximum_toolbar_height_dip,
        "hostile toolbar options clamp to the named policy bounds");
}

void test_rows_scrolling_and_reveal() {
    const auto layout = calculate(900, 700, 100);
    const auto visible = visible_row_capacity(layout);
    const auto painted = painted_row_capacity(layout);
    expect(visible > 0U, "ordinary layout has visible rows");
    for (std::size_t offset = 0U; offset < painted; ++offset) {
        const auto row = visible_row_rect(layout, offset);
        expect_inside(
            layout.rows_viewport,
            row,
            "every reported painted row is clipped to viewport");
        expect(!row.empty(), "every reported painted row has pixels");
    }
    expect(
        visible_row_rect(layout, painted).empty(),
        "rows beyond the complete and optional clipped tail are excluded");
    Layout fractional = layout;
    fractional.rows_viewport.height =
        fractional.row_height_px * 2 +
        std::max(1, fractional.row_height_px / 2);
    expect(
        visible_row_capacity(fractional) == 2U &&
            painted_row_capacity(fractional) == 3U &&
            visible_row_rect(fractional, 2U).height ==
                fractional.rows_viewport.height -
                    fractional.row_height_px * 2 &&
            visible_row_rect(fractional, 2U).bottom() ==
                fractional.rows_viewport.bottom(),
        "paint exposes exactly one clipped row to consume the fractional tail");
    const auto fractional_tail = hit_test(
        fractional,
        fractional.rows_viewport.x,
        fractional.rows_viewport.y +
            fractional.row_height_px * 2,
        0U,
        100U);
    expect(
        fractional_tail.region == HitRegion::row &&
            fractional_tail.row == 2U,
        "the visible clipped row participates in deterministic hit testing");

    Layout too_short = layout;
    too_short.rows_viewport.height =
        std::max(0, too_short.row_height_px - 1);
    expect(
        visible_row_capacity(too_short) == 0U &&
            painted_row_capacity(too_short) == 0U &&
            visible_row_rect(too_short, 0U).empty(),
        "a viewport without one complete row admits no speculative partial row");
    expect(
        visible_row_rect(
            layout,
            std::numeric_limits<std::size_t>::max())
            .empty(),
        "SIZE_MAX visible row offset cannot wrap into the viewport");
    expect(
        maximum_first_row(100U, 10U) == 90U &&
            maximum_first_row(3U, 10U) == 0U &&
            maximum_first_row(
                std::numeric_limits<std::size_t>::max(), 1U) ==
                std::numeric_limits<std::size_t>::max() - 1U,
        "maximum first row is overflow safe");
    expect(
        scroll_by_rows(
            50U, 100U, 10U,
            std::numeric_limits<std::int64_t>::max()) == 90U,
        "huge positive scroll clamps to end");
    expect(
        scroll_by_rows(
            50U, 100U, 10U,
            std::numeric_limits<std::int64_t>::min()) == 0U,
        "INT64_MIN scroll clamps to start without negation overflow");
    expect(
        page_by(20U, 100U, 10U, 1) == 29U &&
            page_by(20U, 100U, 10U, -1) == 11U &&
            page_by(20U, 100U, 10U, 0) == 20U,
        "page movement retains one context row");
    expect(
        reveal_selection(20U, 100U, 10U, 25U) == 20U &&
            reveal_selection(20U, 100U, 10U, 5U) == 5U &&
            reveal_selection(20U, 100U, 10U, 35U) == 26U,
        "selection reveal preserves, raises, or lowers first row");
    expect(
        reveal_selection(
            std::numeric_limits<std::size_t>::max(),
            std::numeric_limits<std::size_t>::max(),
            1U,
            std::numeric_limits<std::size_t>::max() - 1U) ==
            std::numeric_limits<std::size_t>::max() - 1U,
        "selection reveal handles SIZE_MAX totals");

    auto wheel = apply_wheel(50U, 100U, 10U, 60, 0, 3);
    expect(
        wheel.first_row == 50U && wheel.remainder == 60,
        "high-resolution half notch accumulates without movement");
    wheel = apply_wheel(
        wheel.first_row, 100U, 10U, 60, wheel.remainder, 3);
    expect(
        wheel.first_row == 47U && wheel.remainder == 0,
        "completed positive wheel notch moves three rows upward");
    wheel = apply_wheel(
        wheel.first_row, 100U, 10U, -240, 0, 3);
    expect(
        wheel.first_row == 53U && wheel.remainder == 0,
        "negative two-notch wheel delta moves six rows downward");
    wheel = apply_wheel(
        50U,
        100U,
        10U,
        std::numeric_limits<int>::min(),
        std::numeric_limits<int>::min(),
        std::numeric_limits<int>::max());
    expect(
        wheel.first_row == 90U &&
            wheel.remainder >= -119 &&
            wheel.remainder <= 119,
        "hostile wheel values clamp position and remainder");
}

void test_hit_testing() {
    const auto layout = calculate(1280, 900, 100);
    const auto art = hit_test(layout, 0, 0, 0U, 100U);
    expect(
        art.region == HitRegion::artwork,
        "art pixels hit artwork");

    const auto search = hit_test(
        layout,
        layout.search_field.x,
        layout.search_field.y,
        0U,
        100U);
    expect(
        search.region == HitRegion::search_field,
        "search pixels hit search before toolbar");

    const auto album_header = column_header_cell(
        layout, ColumnId::album);
    const auto splitter = splitter_hit_rect(layout);
    const auto splitter_hit = hit_test(
        layout,
        layout.client.width / 2,
        layout.browser.y,
        0U,
        100U);
    expect(
        splitter_hit.region == HitRegion::splitter,
        "table-edge pixels select the splitter before the header");
    const auto header = hit_test(
        layout,
        album_header.x,
        album_header.y + splitter.height,
        0U,
        100U);
    expect(
        header.region == HitRegion::column_header &&
            header.column == ColumnId::album,
        "album header hit returns the exact column");

    const auto album_row = visible_row_cell(
        layout, 0U, ColumnId::album);
    const auto row = hit_test(
        layout,
        album_row.x,
        album_row.y,
        37U,
        100U);
    expect(
        row.region == HitRegion::row &&
            row.column == ColumnId::album &&
            row.row == 37U,
        "row hit returns virtual absolute row and column");

    const auto beyond_data = hit_test(
        layout,
        album_row.x,
        album_row.y,
        100U,
        100U);
    expect(
        beyond_data.region == HitRegion::browser_background &&
            beyond_data.row == no_row,
        "viewport pixels beyond data never invent a row");
    expect(
        hit_test(layout, -1, -1, 0U, 100U).region ==
            HitRegion::none,
        "negative point is outside client");
    expect(
        hit_test(
            layout,
            std::numeric_limits<int>::max(),
            std::numeric_limits<int>::max(),
            std::numeric_limits<std::size_t>::max(),
            std::numeric_limits<std::size_t>::max())
                .region == HitRegion::none,
        "hostile point cannot escape containment");
}

void test_exhaustive_small_clients() {
    constexpr std::array<int, 5> dpis{50, 75, 100, 200, 400};
    constexpr std::array<int, 4> art_percentages{20, 37, 55, 85};
    for (int width = 0; width <= 192; ++width) {
        for (int height = 0; height <= 192; ++height) {
            for (const auto dpi : dpis) {
                for (const auto art : art_percentages) {
                    Options options;
                    options.artwork_percent = art;
                    const auto layout =
                        calculate(width, height, dpi, options);
                    verify_layout(layout);
                    const auto splitter = splitter_hit_rect(layout);
                    const auto grip = splitter_grip_rect(layout);
                    const auto toolbar_splitter =
                        toolbar_splitter_hit_rect(layout);
                    expect_inside(
                        layout.client,
                        splitter,
                        "splitter hit strip remains inside tiny clients");
                    expect_inside(
                        layout.client,
                        grip,
                        "splitter grip remains inside tiny clients");
                    expect_inside(
                        layout.browser,
                        toolbar_splitter,
                        "toolbar splitter hit strip remains inside tiny browsers");
                    if (width > 0 && height > 0) {
                        const auto x = width / 2;
                        const auto y = height / 2;
                        const auto hit =
                            hit_test(layout, x, y, 0U, 100U);
                        expect(
                            hit.region != HitRegion::none,
                            "every in-client center point is classified");
                    }
                }
            }
        }
    }
}

void test_visual_style_policy() {
    expect(
        visual_style::comfortable_row_height_dip(30) == 33,
        "default rows gain ten percent breathing room");
    expect(
        visual_style::comfortable_row_height_dip(
            std::numeric_limits<int>::min()) == 22,
        "hostile low row height normalizes and remains comfortable");
    expect(
        visual_style::comfortable_row_height_dip(
            std::numeric_limits<int>::max()) == 80,
        "hostile high row height remains under the public maximum");
    expect(
        visual_style::valid(visual_style::search_text) &&
            visual_style::valid(visual_style::column_header) &&
            visual_style::valid(visual_style::row_primary) &&
            visual_style::valid(visual_style::row_secondary),
        "all production text tones are visible");
    expect(
        visual_style::row_primary.alpha >= 248U &&
            visual_style::row_secondary.alpha >= 210U &&
            visual_style::column_header.alpha >= 180U &&
            visual_style::row_font_size_dip >= 13.5f &&
            visual_style::secondary_font_size_dip >= 12.25f &&
            visual_style::expanded_track_rail_alpha >= 80U &&
            visual_style::focused_track_rail_alpha >= 220U,
        "row and header text retain the brighter readability floor");

    struct Surface {
        int width;
        int height;
    };
    constexpr std::array<Surface, 9> surfaces{{
        {0, 0},
        {1, 1},
        {16, 9},
        {320, 180},
        {768, 1024},
        {1920, 1080},
        {3840, 2160},
        {7680, 4320},
        {15360, 8640},
    }};
    constexpr std::array<int, 8> dpis{
        50, 75, 100, 125, 150, 200, 300, 400};
    constexpr std::array<RenderMode, 2> modes{
        RenderMode::single_cover,
        RenderMode::mosaic_wall};

    for (const auto surface : surfaces) {
        for (const int dpi : dpis) {
            Options options;
            options.row_height_dip =
                visual_style::comfortable_row_height_dip(30);
            const auto layout = calculate(
                surface.width, surface.height, dpi, options);
            verify_layout(layout);
            expect(
                layout.row_height_px >= 1,
                "comfortable row remains renderable from tiny to 16K");

            const float stage_y =
                static_cast<float>(layout.artwork.y);
            const float stage_height =
                static_cast<float>(layout.artwork.height);
            const float content_height = std::min(
                stage_height,
                std::max(
                    0.0f,
                    std::min(
                        static_cast<float>(layout.artwork.width),
                        stage_height) -
                        24.0f * visual_style::dpi_scale(dpi)));
            const float free_space =
                std::max(0.0f, stage_height - content_height);
            const float expected_inset = std::min(
                free_space,
                visual_style::artwork_top_inset_dip *
                    visual_style::dpi_scale(dpi));

            for (const auto mode : modes) {
                const float y = visual_style::artwork_content_y(
                    mode,
                    stage_y,
                    stage_height,
                    content_height,
                    dpi);
                expect(
                    std::isfinite(y),
                    "artwork top placement is finite");
                expect(
                    y >= stage_y &&
                        y + content_height <=
                            stage_y + stage_height + 0.001f,
                    "top-biased artwork remains inside every stage");
                expect(
                    std::abs(y - (stage_y + expected_inset)) <=
                        0.001f,
                    "all five artwork modes share the bounded top inset");
            }
        }
    }

    const float hostile_y = visual_style::artwork_content_y(
        RenderMode::single_cover,
        std::numeric_limits<float>::quiet_NaN(),
        std::numeric_limits<float>::infinity(),
        -std::numeric_limits<float>::infinity(),
        std::numeric_limits<int>::max());
    expect(
        hostile_y == 0.0f,
        "non-finite artwork geometry fails closed");
}

void test_numeric_menu_policy() {
    expect(
        menu_policy::row_height_dip.front() == 20 &&
            menu_policy::row_height_dip.back() == 80 &&
            menu_policy::strictly_increasing(
                menu_policy::row_height_dip),
        "row-height choices are direct, ordered, and bounded");
    expect(
        menu_policy::artwork_region_percent.front() == 20 &&
            menu_policy::artwork_region_percent.back() == 85 &&
            menu_policy::strictly_increasing(
                menu_policy::artwork_region_percent),
        "artwork-region choices are direct, ordered, and bounded");
    expect(
        menu_policy::artwork_table_gap_dip.front() == 0 &&
            menu_policy::artwork_table_gap_dip.back() == 96 &&
            menu_policy::strictly_increasing(
                menu_policy::artwork_table_gap_dip),
        "cover-to-table choices are direct, ordered, and bounded");
    expect(
        menu_policy::percentage.front() == 0 &&
            menu_policy::percentage.back() == 100 &&
            menu_policy::strictly_increasing(
                menu_policy::percentage),
        "background percentage choices are direct, ordered, and bounded");
    expect(
        menu_policy::single_cover_size_percent.size() == 7U &&
            menu_policy::single_cover_size_percent.front() == 40 &&
            menu_policy::single_cover_size_percent.back() == 100 &&
            menu_policy::strictly_increasing(
                menu_policy::single_cover_size_percent),
        "Single Cover exposes exactly six smaller sizes plus maximum");
    expect(
        menu_policy::marquee_hover_delay_ms.front() == 400 &&
            menu_policy::marquee_hover_delay_ms.back() == 2000 &&
            menu_policy::strictly_increasing(
                menu_policy::marquee_hover_delay_ms) &&
            std::find(menu_policy::marquee_hover_delay_ms.begin(),
                menu_policy::marquee_hover_delay_ms.end(), 800) !=
                menu_policy::marquee_hover_delay_ms.end() &&
            std::find(menu_policy::marquee_hover_delay_ms.begin(),
                menu_policy::marquee_hover_delay_ms.end(), 1100) !=
                menu_policy::marquee_hover_delay_ms.end(),
        "marquee dwell choices are direct and include 800/1100 ms");
    expect(
        menu_policy::border_weight.size() == 7U &&
            menu_policy::border_weight.front() ==
                artwork_frame_style::BorderWeight::off &&
            menu_policy::border_weight.back() ==
                artwork_frame_style::BorderWeight::maximum &&
            menu_policy::shadow_depth.size() == 6U &&
            menu_policy::shadow_depth.front() ==
                artwork_frame_style::ShadowDepth::off &&
            menu_policy::shadow_depth.back() ==
                artwork_frame_style::ShadowDepth::maximum &&
            menu_policy::border_tone.size() == 4U &&
            menu_policy::border_tone.front() ==
                artwork_frame_style::BorderTone::album_accent &&
            menu_policy::border_tone.back() ==
                artwork_frame_style::BorderTone::dark_neutral,
        "typed frame menus expose every bounded policy choice");
    expect(
        menu_policy::id(
            menu_policy::Command::single_cover_size_value_base) == 1700U &&
            menu_policy::id(
                menu_policy::Command::border_weight_value_base) == 1800U &&
            menu_policy::id(
                menu_policy::Command::shadow_depth_value_base) == 1900U &&
            menu_policy::id(
                menu_policy::Command::border_tone_value_base) == 2000U &&
            menu_policy::id(
                menu_policy::Command::marquee_hover_delay_value_base) == 2100U,
        "v9 direct menu ranges retain fixed disjoint command bases");

    for (std::size_t index = 0U;
         index < menu_policy::single_cover_size_percent.size();
         ++index) {
        const auto command =
            menu_policy::single_cover_size_command(index);
        expect(
            menu_policy::is_single_cover_size_command(command) &&
                menu_policy::command_index(
                    command,
                    menu_policy::Command::single_cover_size_value_base) ==
                    index &&
                menu_policy::group_of(command) ==
                    menu_policy::Group::appearance_layout &&
                menu_policy::kind_of(command) ==
                    menu_policy::ItemKind::radio,
            "every Single Cover size command is typed and reversible");
    }
    for (std::size_t index = 0U;
         index < menu_policy::border_weight.size();
         ++index) {
        const auto command = menu_policy::border_weight_command(index);
        expect(
            menu_policy::is_border_weight_command(command) &&
                menu_policy::command_index(
                    command,
                    menu_policy::Command::border_weight_value_base) ==
                    index &&
                menu_policy::group_of(command) ==
                    menu_policy::Group::appearance_frame &&
                menu_policy::kind_of(command) ==
                    menu_policy::ItemKind::radio,
            "every border-weight command is typed and reversible");
    }
    for (std::size_t index = 0U;
         index < menu_policy::shadow_depth.size();
         ++index) {
        const auto command = menu_policy::shadow_depth_command(index);
        expect(
            menu_policy::is_shadow_depth_command(command) &&
                menu_policy::command_index(
                    command,
                    menu_policy::Command::shadow_depth_value_base) ==
                    index &&
                menu_policy::group_of(command) ==
                    menu_policy::Group::appearance_frame &&
                menu_policy::kind_of(command) ==
                    menu_policy::ItemKind::radio,
            "every shadow-depth command is typed and reversible");
    }
    for (std::size_t index = 0U;
         index < menu_policy::border_tone.size();
         ++index) {
        const auto command = menu_policy::border_tone_command(index);
        expect(
            menu_policy::is_border_tone_command(command) &&
                menu_policy::command_index(
                    command,
                    menu_policy::Command::border_tone_value_base) ==
                    index &&
                menu_policy::group_of(command) ==
                    menu_policy::Group::appearance_frame &&
                menu_policy::kind_of(command) ==
                    menu_policy::ItemKind::radio,
            "every border-tone command is typed and reversible");
    }
    for (std::size_t index = 0U;
         index < menu_policy::marquee_hover_delay_ms.size();
         ++index) {
        const auto command =
            menu_policy::marquee_hover_delay_command(index);
        expect(
            menu_policy::is_marquee_hover_delay_command(command) &&
                menu_policy::command_index(
                    command,
                    menu_policy::Command::marquee_hover_delay_value_base) ==
                    index &&
                menu_policy::group_of(command) ==
                    menu_policy::Group::appearance_motion &&
                menu_policy::kind_of(command) ==
                    menu_policy::ItemKind::radio,
            "every marquee dwell command is typed and reversible");
    }
    expect(
        !menu_policy::is_single_cover_size_command(
            menu_policy::single_cover_size_command(
                menu_policy::single_cover_size_percent.size())) &&
            !menu_policy::is_border_weight_command(
                menu_policy::border_weight_command(
                    menu_policy::border_weight.size())) &&
            !menu_policy::is_shadow_depth_command(
                menu_policy::shadow_depth_command(
                    menu_policy::shadow_depth.size())) &&
            !menu_policy::is_border_tone_command(
                menu_policy::border_tone_command(
                    menu_policy::border_tone.size())) &&
            !menu_policy::is_marquee_hover_delay_command(
                menu_policy::marquee_hover_delay_command(
                    menu_policy::marquee_hover_delay_ms.size())),
        "one-past-end typed commands are rejected by every v9 range");
    expect(
        menu_policy::empty(menu_policy::if_changed(
            false, menu_policy::full_layout_and_artwork)),
        "reselecting a current menu value produces no runtime work");
    expect(
        menu_policy::stage_only.invalidation ==
                menu_policy::Invalidation::stage &&
            !menu_policy::stage_only.update_animation_timer &&
            !menu_policy::stage_only.advance_artwork_generation &&
            !menu_policy::stage_only.schedule_artwork,
        "appearance-only changes invalidate only the artwork stage");
    expect(
        menu_policy::stage_motion.invalidation ==
                menu_policy::Invalidation::stage &&
            menu_policy::stage_motion.update_animation_timer &&
            !menu_policy::stage_motion.advance_artwork_generation &&
            !menu_policy::stage_motion.schedule_artwork,
        "motion changes rearm timing without refreshing artwork");
    expect(
        menu_policy::marquee_timing.invalidation ==
                menu_policy::Invalidation::table &&
            menu_policy::marquee_timing.reset_marquee &&
            !menu_policy::marquee_timing.update_animation_timer &&
            !menu_policy::marquee_timing.reveal_selection &&
            !menu_policy::marquee_timing.advance_artwork_generation &&
            !menu_policy::marquee_timing.schedule_artwork,
        "marquee dwell changes reset one row policy without heavy work");
    expect(
        menu_policy::empty(menu_policy::if_changed(
            false, menu_policy::marquee_timing)),
        "reselecting the active marquee dwell is an exact no-op");
    expect(
        menu_policy::table_and_artwork.invalidation ==
                menu_policy::Invalidation::table &&
            menu_policy::table_and_artwork.advance_artwork_generation &&
            menu_policy::table_and_artwork.schedule_artwork &&
            !menu_policy::table_and_artwork.update_animation_timer,
        "thumbnail changes refresh table artwork without full repaint");
    expect(
        menu_policy::row_layout_and_artwork.invalidation ==
                menu_policy::Invalidation::table &&
            menu_policy::row_layout_and_artwork.reveal_selection &&
            menu_policy::row_layout_and_artwork.advance_artwork_generation &&
            menu_policy::row_layout_and_artwork.schedule_artwork,
        "row-height changes retain selection and refresh table artwork");
    expect(
        menu_policy::full_layout_and_artwork.invalidation ==
                menu_policy::Invalidation::full &&
            menu_policy::full_layout_and_artwork.reveal_selection &&
            menu_policy::full_layout_and_artwork
                .advance_artwork_generation &&
            menu_policy::full_layout_and_artwork.schedule_artwork,
        "stage-layout changes use the explicit full artwork effect");
    expect(
        menu_policy::empty(menu_policy::state_only),
        "state-only menu changes schedule no rendering work");
    expect(
        menu_policy::fixed_commands_are_unique() &&
            menu_policy::command_ranges_are_disjoint(),
        "typed menu commands and direct-value ranges never alias");
    expect(
        menu_policy::topology.front().command ==
                menu_policy::Command::enqueue &&
            menu_policy::topology.back().command ==
                menu_policy::Command::console_snapshot &&
            menu_policy::group_of(
                menu_policy::Command::clear_search) ==
                menu_policy::Group::browse_search,
        "typed topology preserves visible group ownership");
    expect(
        menu_policy::kind_of(
            menu_policy::Command::sort_descending) ==
                menu_policy::ItemKind::radio &&
            menu_policy::kind_of(
                menu_policy::Command::wrap) ==
                menu_policy::ItemKind::toggle &&
            menu_policy::kind_of(
                menu_policy::Command::native_actions) ==
                menu_policy::ItemKind::action,
        "typed topology distinguishes radios, checks, and actions");
    expect(
        menu_policy::group_of(menu_policy::row_command(0U)) ==
                menu_policy::Group::appearance_layout &&
            menu_policy::group_of(
                menu_policy::scrim_command(
                    menu_policy::percentage.size() - 1U)) ==
                menu_policy::Group::background_appearance &&
            menu_policy::kind_of(menu_policy::tint_command(0U)) ==
                menu_policy::ItemKind::radio,
        "numeric command ranges retain typed layout/background ownership");
}

void test_resize_selection_responsiveness() {
    constexpr std::array<int, 10> widths{
        0, 1, 240, 320, 519, 520, 760, 1920, 3840, 7680};
    constexpr std::array<int, 9> heights{
        0, 1, 120, 240, 480, 720, 1080, 2160, 4320};
    constexpr std::array<int, 6> dpis{
        50, 75, 100, 150, 200, 400};
    constexpr std::array<std::size_t, 5> selections{
        0U, 1U, 499U, 5000U, 9999U};
    constexpr std::size_t total = 10000U;

    for (const int width : widths) {
        for (const int height : heights) {
            for (const int dpi : dpis) {
                Options base_options;
                const auto layout =
                    calculate(width, height, dpi, base_options);
                verify_layout(layout);
                const auto visible = visible_row_capacity(layout);
                for (const auto selected : selections) {
                    const auto first = reveal_selection(
                        maximum_first_row(total, visible),
                        total,
                        visible,
                        selected);
                    expect(
                        first <= maximum_first_row(total, visible),
                        "resize reveal remains within the virtual row bound");
                    if (visible > 0U &&
                        !layout.rows_viewport.empty()) {
                        const auto visible_end = std::min(
                            total,
                            first + visible);
                        expect(
                            selected >= first &&
                                selected < visible_end,
                            "resize reveal keeps the selected album visible");
                        const auto offset = selected - first;
                        const auto row =
                            visible_row_rect(layout, offset);
                        expect(
                            !row.empty() &&
                                is_inside(layout.rows_viewport, row),
                            "selected row geometry remains clipped after resize");
                    }
                }
            }
        }
    }
}

void test_album_drilldown_policy() {
    constexpr std::size_t albums = 12U;
    constexpr std::size_t selected = 4U;
    constexpr std::size_t tracks = 5U;

    auto state = drilldown::expand(selected, albums, tracks);
    expect(
        drilldown::is_expanded(state, albums) &&
            state.expanded_album == selected &&
            state.focused_track == 0U,
        "Right expands the selected album and focuses its first track");
    const auto repeated_right =
        drilldown::navigate_right(
            state, selected, albums, tracks, false);
    expect(
        !drilldown::is_expanded(
            repeated_right.state, albums) &&
            repeated_right.selected_album == selected + 1U,
        "repeated Right collapses and advances to the next album");
    const auto expand_next =
        drilldown::navigate_right(
            repeated_right.state,
            repeated_right.selected_album,
            albums,
            tracks,
            false);
    expect(
        drilldown::is_expanded(expand_next.state, albums) &&
            expand_next.state.expanded_album == selected + 1U &&
            expand_next.state.focused_track == 0U,
        "Right on the next album expands and focuses its first track");
    const auto collapse_next =
        drilldown::navigate_left(
            expand_next.state,
            expand_next.selected_album,
            albums,
            false);
    expect(
        !drilldown::is_expanded(collapse_next.state, albums) &&
            collapse_next.selected_album == selected + 1U,
        "Left collapses an expanded album without losing album focus");
    const auto previous =
        drilldown::navigate_left(
            collapse_next.state,
            collapse_next.selected_album,
            albums,
            false);
    expect(
        previous.selected_album == selected,
        "a second Left backtracks to the previous album");
    expect(
        drilldown::visual_row_count(
            albums, state, tracks) ==
            albums + tracks,
        "one expansion adds only its bounded track rows");

    const auto album_row = drilldown::visual_row_at(
        selected, albums, state, tracks);
    const auto first_track = drilldown::visual_row_at(
        selected + 1U, albums, state, tracks);
    const auto last_track = drilldown::visual_row_at(
        selected + tracks, albums, state, tracks);
    const auto following_album = drilldown::visual_row_at(
        selected + tracks + 1U, albums, state, tracks);
    expect(
        album_row.kind == drilldown::RowKind::album &&
            album_row.album == selected,
        "expanded album retains its album row");
    expect(
        first_track.kind == drilldown::RowKind::track &&
            first_track.album == selected &&
            first_track.track == 0U,
        "first inline row maps to the first track");
    expect(
        last_track.kind == drilldown::RowKind::track &&
            last_track.track == tracks - 1U,
        "last inline row maps to the final track");
    expect(
        following_album.kind == drilldown::RowKind::album &&
            following_album.album == selected + 1U,
        "albums after an expansion retain stable projection identity");
    expect(
        drilldown::expanded_group_first_row(
            albums, state, tracks, 4U) == selected,
        "expanded groups anchor their album header at the viewport top");
    const auto last_album_state =
        drilldown::expand(albums - 1U, albums, 2U);
    expect(
        drilldown::expanded_group_first_row(
            albums, last_album_state, 2U, 6U) ==
                albums + 2U - 6U,
        "last album shifts only enough to show its header and all tracks");
    expect(
        drilldown::expanded_group_first_row(
            albums, state, tracks, 0U) == 0U,
        "zero-row hostile viewports fail closed");

    state = drilldown::move_track(
        state, -100, albums, tracks);
    expect(
        state.focused_track == 0U,
        "Up clamps at the first inline track");
    state = drilldown::move_track(
        state, 100, albums, tracks);
    expect(
        state.focused_track == tracks - 1U,
        "Down clamps at the final inline track");
    state = drilldown::move_track(
        state, -2, albums, tracks);
    expect(
        state.focused_track == tracks - 3U,
        "Up moves within inline tracks");
    expect(
        drilldown::focused_visual_row(
            selected, albums, state, tracks) ==
            selected + 1U + state.focused_track,
        "focused track maps to its virtual row");

    state = drilldown::collapsed();
    expect(
        !drilldown::is_expanded(state, albums) &&
            drilldown::focused_visual_row(
                selected, albums, state, 0U) == selected,
        "Left collapse restores focus to the original album row");
    state = drilldown::collapsed();
    expect(
        !drilldown::is_expanded(state, albums),
        "repeated Left remains a safe no-op");

    const auto empty =
        drilldown::expand(selected, albums, 0U);
    expect(
        !drilldown::is_expanded(empty, albums) &&
            drilldown::visual_row_count(
                albums, empty, 0U) == albums,
        "empty albums do not enter an invalid expanded state");

    constexpr std::size_t large_albums = 250000U;
    constexpr std::size_t large_selected = 125000U;
    constexpr std::size_t bounded_tracks = 256U;
    const auto large = drilldown::expand(
        large_selected, large_albums, bounded_tracks);
    expect(
        drilldown::visual_row_count(
            large_albums, large, bounded_tracks) ==
            large_albums + bounded_tracks,
        "large libraries add only the selected album's bounded tracks");
    const auto last_album_visual =
        drilldown::album_visual_row(
            large_albums - 1U,
            large_albums,
            large,
            bounded_tracks);
    const auto last_album = drilldown::visual_row_at(
        last_album_visual,
        large_albums,
        large,
        bounded_tracks);
    expect(
        last_album.kind == drilldown::RowKind::album &&
            last_album.album == large_albums - 1U,
        "O(1) mapping remains correct at the large-library boundary");

    const auto invalid = drilldown::visual_row_at(
        large_albums + bounded_tracks,
        large_albums,
        large,
        bounded_tracks);
    expect(
        !invalid.valid(),
        "one-past-end virtual rows are rejected");

    const auto wrapped = drilldown::navigate_right(
        drilldown::expand(
            albums - 1U, albums, tracks),
        albums - 1U,
        albums,
        tracks,
        true);
    expect(
        wrapped.selected_album == 0U &&
            !drilldown::is_expanded(
                wrapped.state, albums),
        "repeated Right wraps only when cover navigation is configured to wrap");
    const auto clamped = drilldown::navigate_right(
        drilldown::expand(
            albums - 1U, albums, tracks),
        albums - 1U,
        albums,
        tracks,
        false);
    expect(
        clamped.selected_album == albums - 1U &&
            !drilldown::is_expanded(
                clamped.state, albums),
        "repeated Right on the final album collapses safely when wrapping is off");

    expect(
        drilldown::is_track_queue_shortcut(
            true, false, false, true,
            drilldown::expand(
                selected, albums, tracks),
            albums, tracks),
        "Shift+Enter queues the focused inline track");
    expect(
        !drilldown::is_track_queue_shortcut(
            false, false, false, true,
            drilldown::expand(
                selected, albums, tracks),
            albums, tracks) &&
            !drilldown::is_track_queue_shortcut(
                true, true, false, true,
                drilldown::expand(
                    selected, albums, tracks),
                albums, tracks) &&
            !drilldown::is_track_queue_shortcut(
                true, false, true, true,
                drilldown::expand(
                    selected, albums, tracks),
                albums, tracks) &&
            !drilldown::is_track_queue_shortcut(
                true, false, false, true,
                drilldown::collapsed(),
                albums, tracks),
        "queue shortcut is track-only and never steals other modified keys");
}

void test_rapid_horizontal_drilldown_navigation() {
    constexpr std::size_t albums = 250000U;
    constexpr std::size_t tracks = 256U;
    constexpr std::size_t visible = 11U;
    std::size_t selected = 0U;
    auto state = drilldown::collapsed();

    // Model 50,000 rapid expand/advance pairs. The transition performs no
    // allocation or library walk, and every reveal remains in the one virtual
    // album-plus-expanded-group coordinate system.
    for (std::size_t step = 0U; step < 50000U; ++step) {
        const auto expanded = drilldown::navigate_right(
            state, selected, albums, tracks, false);
        expect(
            expanded.selected_album == selected &&
                drilldown::is_expanded(
                    expanded.state, albums) &&
                expanded.state.focused_track == 0U,
            "rapid Right expands exactly the selected album");
        state = expanded.state;

        const auto total = drilldown::visual_row_count(
            albums, state, tracks);
        const auto focused = drilldown::focused_visual_row(
            selected, albums, state, tracks);
        const auto first =
            reveal_selection(
                drilldown::expanded_group_first_row(
                    albums, state, tracks, visible),
                total,
                visible,
                focused);
        expect(
            focused >= first &&
                focused < first + visible &&
                first <= maximum_first_row(total, visible),
            "rapid expanded focus remains inside the bounded viewport");

        const auto advanced = drilldown::navigate_right(
            state, selected, albums, tracks, false);
        const auto expected =
            std::min(selected + 1U, albums - 1U);
        expect(
            !drilldown::is_expanded(
                advanced.state, albums) &&
                advanced.selected_album == expected,
            "rapid repeated Right collapses and advances deterministically");
        state = advanced.state;
        selected = advanced.selected_album;
    }

    constexpr std::array<std::size_t, 8> hostile_album_counts{
        0U, 1U, 2U, 3U, 50U, 10000U, 250000U,
        std::numeric_limits<std::size_t>::max()};
    constexpr std::array<std::size_t, 7> hostile_track_counts{
        0U, 1U, 2U, 50U, 256U, 257U,
        std::numeric_limits<std::size_t>::max()};
    for (const auto album_count : hostile_album_counts) {
        for (const auto track_count : hostile_track_counts) {
            for (const bool wrap : {false, true}) {
                const auto chosen =
                    album_count == 0U
                        ? drilldown::no_index
                        : album_count - 1U;
                const auto expanded =
                    drilldown::navigate_right(
                        drilldown::collapsed(),
                        chosen,
                        album_count,
                        track_count,
                        wrap);
                expect(
                    album_count == 0U
                        ? expanded.selected_album ==
                              drilldown::no_index
                        : expanded.selected_album <
                              album_count,
                    "hostile horizontal selection remains bounded");
                const auto advanced =
                    drilldown::navigate_right(
                        expanded.state,
                        expanded.selected_album,
                        album_count,
                        track_count,
                        wrap);
                expect(
                    album_count == 0U
                        ? advanced.selected_album ==
                              drilldown::no_index
                        : advanced.selected_album <
                              album_count,
                    "hostile repeated Right remains bounded");
            }
        }
    }
}

void test_deterministic_fuzz() {
    std::mt19937_64 random(0x4C49425241525955ULL);
    constexpr std::array<int, 12> edge_dimensions{
        std::numeric_limits<int>::min(),
        -1,
        0,
        1,
        2,
        319,
        520,
        1920,
        7680,
        15360,
        32768,
        std::numeric_limits<int>::max()};
    constexpr std::size_t iterations = 240000U;
    for (std::size_t iteration = 0U; iteration < iterations; ++iteration) {
        const auto edge = (random() & 7U) == 0U;
        const auto width = edge
                               ? edge_dimensions[
                                     static_cast<std::size_t>(
                                         random() %
                                         edge_dimensions.size())]
                               : static_cast<int>(random());
        const auto height = edge
                                ? edge_dimensions[
                                      static_cast<std::size_t>(
                                          random() %
                                          edge_dimensions.size())]
                                : static_cast<int>(random());
        const auto dpi = static_cast<int>(random());
        Options options;
        options.artwork_percent = static_cast<int>(random());
        options.artwork_table_gap_dip = static_cast<int>(random());
        options.toolbar_height_dip = static_cast<int>(random());
        options.column_header_height_dip =
            static_cast<int>(random());
        options.row_height_dip = static_cast<int>(random());
        options.thumbnail_width_dip = static_cast<int>(random());
        options.horizontal_padding_dip =
            static_cast<int>(random());
        options.column_gap_dip = static_cast<int>(random());
        const auto layout =
            calculate(width, height, dpi, options);
        verify_layout(layout);

        const auto visible = visible_row_capacity(layout);
        const auto total = static_cast<std::size_t>(random());
        const auto requested = static_cast<std::size_t>(random());
        const auto first =
            scroll_by_rows(
                requested,
                total,
                visible,
                static_cast<std::int64_t>(random()));
        expect(
            first <= maximum_first_row(total, visible),
            "fuzzed scroll result is always legal");
        const auto selected = static_cast<std::size_t>(random());
        const auto revealed =
            reveal_selection(first, total, visible, selected);
        expect(
            revealed <= maximum_first_row(total, visible),
            "fuzzed reveal result is always legal");
        const auto wheel = apply_wheel(
            first,
            total,
            visible,
            static_cast<int>(random()),
            static_cast<int>(random()),
            static_cast<int>(random()));
        expect(
            wheel.first_row <= maximum_first_row(total, visible) &&
                wheel.remainder >= -119 &&
                wheel.remainder <= 119,
            "fuzzed wheel state is bounded");
    }
}

void test_stable_mosaic_policy() {
    constexpr std::size_t album_count = 250U;
    auto plan = mosaic_policy::calculate(
        0.0F,
        0.0F,
        1280.0F,
        720.0F,
        100,
        album_count,
        37U,
        samuel::library_visualizer::no_album);
    expect(
        plan.valid() &&
            plan.capacity <=
                mosaic_policy::maximum_visible_covers &&
            plan.first % plan.columns == 0U &&
            plan.selected_item() !=
                samuel::library_visualizer::no_album,
        "Mosaic plan is bounded, row aligned, and reveals selection");
    expect(
        plan.paint_row_at(plan.visible_count() - 1U) ==
            plan.selected,
        "Mosaic paints the selected album last");
    const auto selected_bounds =
        plan.bounds_for_row(plan.selected);
    expect(
        selected_bounds.valid() &&
            plan.hit_row(
                selected_bounds.x +
                    selected_bounds.width * 0.5F,
                selected_bounds.y +
                    selected_bounds.height * 0.5F) ==
                plan.selected,
        "Mosaic selected bounds win hit testing");

    const auto retained = mosaic_policy::calculate(
        0.0F,
        0.0F,
        1280.0F,
        720.0F,
        100,
        album_count,
        plan.end - 1U,
        plan.first);
    expect(
        retained.first == plan.first,
        "Mosaic window stays fixed while selection remains visible");

    if (plan.end < album_count) {
        const auto shifted = mosaic_policy::calculate(
            0.0F,
            0.0F,
            1280.0F,
            720.0F,
            100,
            album_count,
            plan.end,
            plan.first);
        expect(
            shifted.first == plan.first + plan.columns &&
                shifted.first % shifted.columns == 0U &&
                shifted.selected_item() !=
                    samuel::library_visualizer::no_album,
            "Mosaic advances by the minimum whole row");
        if (shifted.first > 0U) {
            const auto reversed = mosaic_policy::calculate(
                0.0F,
                0.0F,
                1280.0F,
                720.0F,
                100,
                album_count,
                shifted.first - 1U,
                shifted.first);
            expect(
                reversed.first + reversed.columns ==
                    shifted.first,
                "Mosaic reverses by the minimum whole row");
        }
    }

    auto first = samuel::library_visualizer::no_album;
    for (std::size_t selected = 0U;
         selected < 100000U;
         ++selected) {
        const auto row = selected % album_count;
        const auto burst = mosaic_policy::calculate(
            0.0F,
            0.0F,
            3840.0F,
            1080.0F,
            100,
            album_count,
            row,
            first);
        first = burst.first;
        expect(
            burst.capacity <=
                    mosaic_policy::maximum_visible_covers &&
                burst.first % burst.columns == 0U &&
                burst.selected_item() !=
                    samuel::library_visualizer::no_album &&
                burst.paint_row_at(
                    burst.visible_count() - 1U) == row,
            "rapid Mosaic navigation remains bounded and coherent");
    }

    const auto tail = mosaic_policy::calculate(
        0.0F,
        0.0F,
        900.0F,
        500.0F,
        400,
        album_count,
        album_count - 1U,
        samuel::library_visualizer::no_album);
    expect(
        tail.end == album_count &&
            tail.selected_item() !=
                samuel::library_visualizer::no_album &&
            tail.first % tail.columns == 0U,
        "partial Mosaic tail remains row aligned and selectable");

    constexpr std::array<float, 6> hostile{
        -1.0F,
        0.0F,
        1.0F,
        std::numeric_limits<float>::infinity(),
        -std::numeric_limits<float>::infinity(),
        std::numeric_limits<float>::quiet_NaN()};
    for (const auto width : hostile) {
        for (const auto height : hostile) {
            const auto bounded = mosaic_policy::calculate(
                width,
                height,
                width,
                height,
                std::numeric_limits<int>::max(),
                std::numeric_limits<std::size_t>::max(),
                0U,
                samuel::library_visualizer::no_album);
            expect(
                bounded.capacity <=
                        mosaic_policy::maximum_visible_covers &&
                    bounded.first <= bounded.end,
                "hostile Mosaic geometry remains bounded");
        }
    }
}

} // namespace

int main() {
    test_exact_geometry();
    test_artwork_table_gap();
    test_splitter_policy();
    test_toolbar_splitter_policy();
    test_table_column_resize_policy();
    test_generalized_title_marquee_policy();
    test_stable_mosaic_policy();
    test_breakpoints_and_tiny_clients();
    test_hostile_options();
    test_rows_scrolling_and_reveal();
    test_hit_testing();
    test_exhaustive_small_clients();
    test_visual_style_policy();
    test_numeric_menu_policy();
    test_resize_selection_responsiveness();
    test_album_drilldown_policy();
    test_rapid_horizontal_drilldown_navigation();
    test_deterministic_fuzz();

    if (failures != 0U) {
        std::cerr << failures << " of " << assertions
                  << " assertions failed\n";
        return 1;
    }
    std::cout << assertions
              << " layout-policy assertions passed\n";
    return 0;
}
