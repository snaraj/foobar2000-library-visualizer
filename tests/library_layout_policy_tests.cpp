// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#include "../src/shared/library_layout_policy.h"
#include "../src/shared/library_menu_policy.h"
#include "../src/shared/library_drilldown_policy.h"
#include "../src/shared/library_visual_style.h"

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
using samuel::library_visualizer::RenderMode;
namespace drilldown =
    samuel::library_visualizer::drilldown_policy;
namespace menu_policy =
    samuel::library_visualizer::menu_policy;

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
            Rect{0, 628, 1920, 410},
        "normal rows consume the flexible middle");
    expect(
        layout.toolbar ==
            Rect{0, 1038, 1920, 42},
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

void test_artwork_height_cap() {
    Options options;
    options.artwork_region_height_cap_px = 430;
    const auto capped = calculate(820, 1200, 100, options);
    verify_layout(capped);
    expect(
        capped.artwork.height == 430 &&
            capped.browser.y == 430 &&
            capped.browser.height == 770,
        "derived artwork cap gives reclaimed height to the browser");

    options.artwork_table_gap_dip = 20;
    const auto capped_with_gap =
        calculate(820, 1200, 150, options);
    verify_layout(capped_with_gap);
    expect(
        capped_with_gap.artwork.height == 400 &&
            capped_with_gap.artwork_table_gap.height == 30 &&
            capped_with_gap.browser.y == 430,
        "derived cap preserves the separately configured DIP gap");

    options.artwork_region_height_cap_px =
        std::numeric_limits<int>::min();
    const auto hostile = calculate(820, 1200, 100, options);
    verify_layout(hostile);
    expect(
        hostile.artwork.height == 1 &&
            hostile.artwork_table_gap.height == 0 &&
            hostile.browser.height == 1199,
        "hostile cap retains one artwork pixel and a valid browser");

    Options uncapped;
    const auto baseline = calculate(820, 1200, 100, uncapped);
    expect(
        baseline.artwork.height == 660,
        "default INT_MAX cap preserves the public percentage split");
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
}

void test_rows_scrolling_and_reveal() {
    const auto layout = calculate(900, 700, 100);
    const auto visible = visible_row_capacity(layout);
    expect(visible > 0U, "ordinary layout has visible rows");
    for (std::size_t offset = 0U; offset < visible; ++offset) {
        const auto row = visible_row_rect(layout, offset);
        expect_inside(
            layout.rows_viewport,
            row,
            "every reported visible row is clipped to viewport");
        expect(!row.empty(), "every reported visible row has pixels");
    }
    expect(
        visible_row_rect(layout, visible).empty(),
        "clipped trailing row is excluded from capacity");
    Layout fractional = layout;
    fractional.rows_viewport.height =
        fractional.row_height_px * 2 +
        std::max(1, fractional.row_height_px / 2);
    expect(
        visible_row_capacity(fractional) == 2U &&
            visible_row_rect(fractional, 2U).empty(),
        "only complete rows are visible or hit-testable above the toolbar");
    const auto fractional_tail = hit_test(
        fractional,
        fractional.rows_viewport.x,
        fractional.rows_viewport.y +
            fractional.row_height_px * 2,
        0U,
        100U);
    expect(
        fractional_tail.region == HitRegion::browser_background &&
            fractional_tail.row == no_row,
        "the unused fractional tail cannot activate a clipped third row");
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
    const auto header = hit_test(
        layout,
        album_header.x,
        album_header.y,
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

    expect(
        visual_style::compact_artwork_region_height_px(
            RenderMode::single_cover, 820, 900, 100) == 818,
        "portrait Spotlight reclaims eighty-five percent of its "
        "width-limited trailing space");
    expect(
        visual_style::compact_artwork_region_height_px(
            RenderMode::single_cover, 820, 800, 100) == 800,
        "height-limited Spotlight never shrinks its cover");
    expect(
        visual_style::compact_artwork_region_height_px(
            RenderMode::cover_flow, 820, 900, 100) == 900,
        "alternate artwork modes preserve their authored stage geometry");
    expect(
        visual_style::compact_artwork_region_height_px(
            RenderMode::single_cover,
            std::numeric_limits<int>::min(),
            std::numeric_limits<int>::max(),
            std::numeric_limits<int>::max()) ==
            std::numeric_limits<int>::max(),
        "hostile compact-stage inputs remain finite and bounded");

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
    constexpr std::array<RenderMode, 5> modes{
        RenderMode::single_cover,
        RenderMode::binder_flip,
        RenderMode::cover_flow,
        RenderMode::shelf,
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
                auto layout =
                    calculate(width, height, dpi, base_options);
                const int compact_height =
                    visual_style::compact_artwork_region_height_px(
                        RenderMode::single_cover,
                        width,
                        layout.artwork.height,
                        dpi);
                if (compact_height < layout.artwork.height) {
                    base_options.artwork_region_height_cap_px =
                        compact_height +
                        layout.artwork_table_gap.height;
                    layout =
                        calculate(width, height, dpi, base_options);
                }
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
        options.artwork_region_height_cap_px =
            static_cast<int>(random());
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

} // namespace

int main() {
    test_exact_geometry();
    test_artwork_table_gap();
    test_artwork_height_cap();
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
