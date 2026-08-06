// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#include "../src/shared/gpu_render_bridge.h"
#include "../src/shared/gpu_scene_resources.h"
#include "../src/shared/gpu_artwork_frame_index.h"
#include "../src/shared/album_art_backdrop_policy.h"
#include "../src/shared/artwork_cache_policy.h"
#include "../src/shared/artwork_frame_style.h"
#include "../src/shared/library_background_policy.h"
#include "../src/shared/library_artwork_size_policy.h"
#include "../src/shared/library_interaction_performance_policy.h"
#include "../src/shared/library_layout_policy.h"
#include "../src/shared/library_stage_artwork_policy.h"
#include "../src/shared/library_mosaic_policy.h"
#include "../src/shared/library_paint_policy.h"
#include "../src/shared/library_types.h"
#include "../src/shared/render_mode_state.h"
#include "../src/shared/resource_policy.h"
#include "../src/shared/virtualization_policy.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <memory>
#include <string_view>
#include <vector>

namespace {
std::size_t assertions = 0U;
std::size_t failures = 0U;

void expect(bool condition, std::string_view message) {
    ++assertions;
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}

bool fill_bitmap(
    Gdiplus::Bitmap& bitmap,
    Gdiplus::Color color) {
    if (bitmap.GetLastStatus() != Gdiplus::Ok) {
        return false;
    }
    Gdiplus::Graphics graphics(&bitmap);
    return graphics.GetLastStatus() == Gdiplus::Ok &&
           graphics.Clear(color) == Gdiplus::Ok;
}

const char* backend_name(
    samuel::fb2kui::GpuRenderBackend backend) noexcept {
    switch (backend) {
    case samuel::fb2kui::GpuRenderBackend::hardware:
        return "hardware";
    case samuel::fb2kui::GpuRenderBackend::software_fallback:
        return "software-fallback";
    default:
        return "unavailable";
    }
}

double percentile(
    std::vector<double> values,
    double requested) {
    if (values.empty()) {
        return 0.0;
    }
    std::sort(values.begin(), values.end());
    const double position = std::clamp(
        requested, 0.0, 1.0) *
        static_cast<double>(values.size() - 1U);
    const auto lower = static_cast<std::size_t>(
        std::floor(position));
    const auto upper = static_cast<std::size_t>(
        std::ceil(position));
    const double fraction =
        position - static_cast<double>(lower);
    return values[lower] +
           (values[upper] - values[lower]) * fraction;
}

void run_maximum_realistic_profile(HWND window) {
    using namespace samuel::library_visualizer;
    constexpr UINT client_width = 3840U;
    constexpr UINT client_height = 2160U;
    constexpr auto backdrop_size =
        album_art_backdrop_policy::working_size(1920U, 1080U);
    constexpr UINT media_width = backdrop_size.width;
    constexpr UINT media_height = backdrop_size.height;
    constexpr int dpi_percent = 200;
    constexpr std::size_t warmup_frames = 12U;
    constexpr std::size_t measured_frames = 120U;
    constexpr double frame_budget_ms = 1000.0 / 120.0;
    const auto assertions_before = assertions;
    const auto failures_before = failures;

    (void)SetWindowPos(
        window,
        nullptr,
        0,
        0,
        static_cast<int>(client_width),
        static_cast<int>(client_height),
        SWP_NOMOVE | SWP_NOACTIVATE | SWP_NOZORDER);

    layout_policy::Options options;
    options.artwork_percent = 55;
    options.row_height_dip = 30;
    const auto layout = layout_policy::calculate(
        static_cast<int>(client_width),
        static_cast<int>(client_height),
        dpi_percent,
        options);
    const auto complete_rows =
        layout_policy::visible_row_capacity(layout);
    const auto painted_rows =
        layout_policy::painted_row_capacity(layout);
    const auto virtual_window =
        virtualization_policy::calculate_preserving_first(
        max_library_albums,
        max_library_albums / 2U,
        painted_rows,
        64U);
    const auto mosaic_metrics = artwork_size_policy::stage_metrics(
        RenderMode::mosaic_wall,
        static_cast<double>(layout.artwork.width),
        static_cast<double>(layout.artwork.height),
        static_cast<double>(dpi_percent) / 100.0);
    const auto mosaic_mode_policy =
        render_mode_state::policy(RenderMode::mosaic_wall);
    const auto visible_covers = std::min(
        mosaic_mode_policy.maximum_visible_covers,
        mosaic_metrics.columns * mosaic_metrics.rows);
    const auto cover_edge = static_cast<UINT>(std::max(
        1.0,
        std::ceil(mosaic_metrics.cover_extent_px)));
    const float scale =
        static_cast<float>(dpi_percent) / 100.0F;
    const auto frame_metrics = artwork_frame_style::metrics(
        static_cast<float>(mosaic_metrics.cover_extent_px),
        static_cast<float>(mosaic_metrics.cover_extent_px),
        scale);
    const auto backdrop_plan = background_policy::compose(
        static_cast<std::int32_t>(
            background_policy::SourceMode::album_art_backdrop),
        true,
        24,
        34,
        25);
    const auto stage = D2D1::RectF(
        static_cast<float>(layout.artwork.x),
        static_cast<float>(layout.artwork.y),
        static_cast<float>(
            layout.artwork.x + layout.artwork.width),
        static_cast<float>(
            layout.artwork.y + layout.artwork.height));
    const auto selected = max_library_albums / 2U;
    const auto initial_mosaic = mosaic_policy::calculate(
        stage.left,
        stage.top,
        stage.right - stage.left,
        stage.bottom - stage.top,
        dpi_percent,
        max_library_albums,
        selected);

    expect(
        layout_policy::validate(layout) && complete_rows > 0U,
        "maximum-realistic profile uses a valid production 4K layout");
    expect(
        virtual_window.visible_count() == painted_rows &&
            virtual_window.render_count() <= painted_rows + 128U &&
            virtual_window.render_end <= max_library_albums,
        "250k-album profile keeps virtual-row work independent of library size");
    expect(
        backdrop_size.valid() &&
            std::max(media_width, media_height) ==
                album_art_backdrop_policy::working_dimension &&
            initial_mosaic.valid() &&
            initial_mosaic.visible_count() == visible_covers &&
            visible_covers > 0U &&
            visible_covers <=
                mosaic_mode_policy.maximum_visible_covers &&
            cover_edge <=
                samuel::fb2kui::artwork_cache_policy::
                    maximum_pixel_extent &&
            frame_metrics.valid() &&
            backdrop_plan.draw_album_art &&
            !backdrop_plan.draw_custom_raster &&
            backdrop_plan.tint_alpha > 0U &&
            backdrop_plan.scrim_alpha == 0U &&
            backdrop_plan.glass_alpha > 0U,
        "4K Mosaic work remains inside production cover, frame, backdrop, and decode bounds");
    expect(
        resource_policy::surface_strategy(
            static_cast<std::int64_t>(client_width),
            static_cast<std::int64_t>(client_height)) ==
            resource_policy::SurfaceStrategy::buffered,
        "a UHD surface remains inside the retained-surface policy");

    samuel::fb2kui::GpuRenderBridge bridge;
    samuel::fb2kui::GpuSceneResources scene;
    Gdiplus::Bitmap media_frame(
        static_cast<INT>(media_width),
        static_cast<INT>(media_height),
        PixelFormat32bppPARGB);
    bool cpu_surfaces_ready = fill_bitmap(
        media_frame,
        Gdiplus::Color(255, 28, 52, 88));
    std::vector<std::unique_ptr<Gdiplus::Bitmap>> covers;
    covers.reserve(visible_covers);
    for (std::size_t index = 0U;
         index < visible_covers && cpu_surfaces_ready;
         ++index) {
        auto cover = std::make_unique<Gdiplus::Bitmap>(
            cover_edge,
            cover_edge,
            PixelFormat32bppPARGB);
        cpu_surfaces_ready =
            cover &&
            fill_bitmap(
                *cover,
                Gdiplus::Color(
                    255,
                    static_cast<BYTE>(
                        32U + (index * 17U) % 192U),
                    static_cast<BYTE>(
                        48U + (index * 29U) % 176U),
                    static_cast<BYTE>(
                        64U + (index * 43U) % 160U)));
        if (cpu_surfaces_ready) {
            covers.push_back(std::move(cover));
        }
    }

    const auto cover_bytes =
        static_cast<std::uint64_t>(cover_edge) *
        cover_edge * 4U * visible_covers;

    const auto rows_rect = D2D1::RectF(
        static_cast<float>(layout.rows_viewport.x),
        static_cast<float>(layout.rows_viewport.y),
        static_cast<float>(
            layout.rows_viewport.x +
            layout.rows_viewport.width),
        static_cast<float>(
            layout.rows_viewport.y +
            layout.rows_viewport.height));
    const float row_height =
        static_cast<float>(layout.row_height_px);
    const auto row_count = painted_rows;
    const float configured_thumbnail = 42.0F * scale;
    const float thumbnail_extent = std::max(
        1.0F,
        std::min(
            std::clamp(
                configured_thumbnail,
                18.0F * scale,
                std::max(
                    18.0F * scale,
                    row_height - 4.0F * scale)),
            row_height - 4.0F * scale));
    const auto thumbnail_edge = static_cast<UINT>(
        std::max(1.0F, std::ceil(thumbnail_extent)));
    const auto thumbnail_pool_count =
        row_count == 0U
            ? 0U
            : row_count + warmup_frames - 1U;
    const auto thumbnail_row_base =
        selected + initial_mosaic.capacity + 1024U;
    std::vector<std::unique_ptr<Gdiplus::Bitmap>> thumbnails;
    thumbnails.reserve(thumbnail_pool_count);
    for (std::size_t index = 0U;
         index < thumbnail_pool_count && cpu_surfaces_ready;
         ++index) {
        auto thumbnail = std::make_unique<Gdiplus::Bitmap>(
            thumbnail_edge,
            thumbnail_edge,
            PixelFormat32bppPARGB);
        cpu_surfaces_ready =
            thumbnail &&
            fill_bitmap(
                *thumbnail,
                Gdiplus::Color(
                    255,
                    static_cast<BYTE>(
                        40U + (index * 13U) % 180U),
                    static_cast<BYTE>(
                        52U + (index * 23U) % 168U),
                    static_cast<BYTE>(
                        68U + (index * 31U) % 152U)));
        if (cpu_surfaces_ready) {
            thumbnails.push_back(std::move(thumbnail));
        }
    }
    const auto expected_bitmap_count =
        1U + visible_covers + thumbnail_pool_count;
    expect(
        cpu_surfaces_ready &&
            covers.size() == visible_covers &&
            layout.columns.show_thumbnail &&
            row_count > 0U &&
            thumbnails.size() == thumbnail_pool_count &&
            expected_bitmap_count <=
                samuel::fb2kui::GpuFrameWorkingSet::
                    max_bitmap_count,
        "maximum-realistic authoritative backdrop, global-row covers, and resident thumbnails allocate coherently");

    const auto thumbnail_bytes =
        static_cast<std::uint64_t>(thumbnail_edge) *
        thumbnail_edge * 4U * thumbnail_pool_count;
    const auto expected_upload_bytes =
        static_cast<std::uint64_t>(media_width) *
            media_height * 4U +
        cover_bytes + thumbnail_bytes;
    auto fixture_revision = [](
                                std::size_t row,
                                std::uint8_t render_class) noexcept {
        const auto value =
            (static_cast<std::uint64_t>(row) + 1U) *
                0x9E3779B97F4A7C15ULL ^
            (static_cast<std::uint64_t>(render_class) + 1U) *
                0xBF58476D1CE4E5B9ULL;
        return value == 0U ? 1U : value;
    };
    const auto backdrop_revision = fixture_revision(selected, 2U);
    using FrameIndex = gpu_artwork_frame_index::GpuArtworkFrameIndex<
        samuel::fb2kui::GpuFrameWorkingSet::max_bitmap_count>;
    FrameIndex artwork_frame_index;
    std::size_t mosaic_window_first = initial_mosaic.first;

    bool all_frames_present =
        bridge.initialize(window);
    std::vector<double> preparation_ms;
    std::vector<double> presentation_ms;
    preparation_ms.reserve(measured_frames);
    presentation_ms.reserve(measured_frames);
    samuel::fb2kui::GpuUploadStatistics warm_uploads{};
    samuel::fb2kui::GpuSceneStatistics warm_scene{};
    std::size_t missed_frames = 0U;
    std::size_t measured_presentations = 0U;

    for (std::size_t frame = 0U;
         frame < warmup_frames + measured_frames;
         ++frame) {
        const auto current_mosaic = mosaic_policy::calculate(
            stage.left,
            stage.top,
            stage.right - stage.left,
            stage.bottom - stage.top,
            dpi_percent,
            max_library_albums,
            selected,
            mosaic_window_first);
        mosaic_window_first = current_mosaic.first;
        const auto thumbnail_offset = frame % warmup_frames;
        const auto first_visible =
            thumbnail_row_base + thumbnail_offset;
        artwork_frame_index.reset();
        const auto preparation_begin =
            std::chrono::steady_clock::now();
        bool frame_ready =
            all_frames_present &&
            current_mosaic.valid() &&
            current_mosaic.visible_count() == covers.size() &&
            bridge.prepare_frame_resources(
                client_width, client_height) &&
            bridge.prepare_bitmap(
                &media_frame, backdrop_revision);
        for (std::size_t item = 0U;
             item < covers.size() && frame_ready;
             ++item) {
            const auto row = current_mosaic.row_at(item);
            auto* bitmap = covers[item].get();
            const auto revision =
                artwork_frame_index.canonical_revision(
                    bitmap, fixture_revision(row, 0U));
            bool first_bitmap_revision = false;
            frame_ready =
                row != no_album &&
                artwork_frame_index.insert(
                    row,
                    0U,
                    bitmap,
                    revision,
                    artwork_frame_index.entry_count(),
                    first_bitmap_revision);
            if (frame_ready && first_bitmap_revision) {
                frame_ready = bridge.prepare_bitmap(
                    bitmap, revision);
            }
        }
        for (std::size_t row_offset = 0U;
             row_offset < row_count && frame_ready;
             ++row_offset) {
            const auto pool_index =
                thumbnail_offset + row_offset;
            const auto row = first_visible + row_offset;
            auto* bitmap = thumbnails[pool_index].get();
            const auto revision =
                artwork_frame_index.canonical_revision(
                    bitmap, fixture_revision(row, 1U));
            bool first_bitmap_revision = false;
            frame_ready = artwork_frame_index.insert(
                row,
                1U,
                bitmap,
                revision,
                artwork_frame_index.entry_count(),
                first_bitmap_revision);
            if (frame_ready && first_bitmap_revision) {
                frame_ready = bridge.prepare_bitmap(
                    bitmap, revision);
            }
        }
        frame_ready =
            frame_ready &&
            artwork_frame_index.entry_count() ==
                covers.size() + row_count &&
            artwork_frame_index.unique_bitmap_revision_count() ==
                covers.size() + row_count &&
            scene.prepare_target(
                bridge.target(),
                bridge.target_generation()) &&
            scene.prepare_text(
                13.0F * scale,
                samuel::fb2kui::GpuTextAlignment::leading) &&
            scene.prepare_text(
                12.0F * scale,
                samuel::fb2kui::GpuTextAlignment::trailing) &&
            scene.prepare_text(
                11.0F * scale,
                samuel::fb2kui::GpuTextAlignment::leading);
        const auto preparation_end =
            std::chrono::steady_clock::now();

        const auto presentation_begin = preparation_end;
        bool frame_presented =
            frame_ready &&
            bridge.begin_frame(
                client_width,
                client_height,
                D2D1::ColorF(D2D1::ColorF::Black));
        if (frame_presented) {
            frame_presented =
                bridge.draw_bitmap_aspect_fill(
                    &media_frame,
                    backdrop_revision,
                    stage);
            if (backdrop_plan.tint_alpha > 0U) {
                frame_presented &= scene.fill_rectangle(
                    stage,
                    D2D1::ColorF(
                        0.10F,
                        0.14F,
                        0.22F,
                        static_cast<float>(
                            backdrop_plan.tint_alpha) /
                            255.0F));
            }
            if (backdrop_plan.glass_alpha > 0U) {
                frame_presented &= scene.fill_rectangle(
                    stage,
                    D2D1::ColorF(
                        0.92F,
                        0.95F,
                        0.98F,
                        static_cast<float>(
                            backdrop_plan.glass_alpha) /
                            255.0F));
            }

            frame_presented &=
                current_mosaic.valid() &&
                current_mosaic.visible_count() == covers.size();
            for (std::size_t paint_index = 0U;
                 paint_index < covers.size();
                 ++paint_index) {
                const auto item =
                    current_mosaic.paint_item_at(paint_index);
                if (item == no_album || item >= covers.size()) {
                    frame_presented = false;
                    break;
                }
                const auto row = current_mosaic.row_at(item);
                std::size_t artwork_entry = 0U;
                if (!artwork_frame_index.find_row_class(
                        row, 0U, artwork_entry) ||
                    artwork_entry != item) {
                    frame_presented = false;
                    break;
                }
                const auto cell =
                    current_mosaic.cell_bounds_at(item);
                const bool selected_cell =
                    row == selected;
                const float opacity = selected_cell ? 1.0F : 0.82F;
                const auto bounds = D2D1::RectF(
                    cell.x,
                    cell.y,
                    cell.x + cell.width,
                    cell.y + cell.height);
                const auto surround = [&bounds](
                                                  float spread,
                                                  float offset_y) noexcept {
                    return D2D1::RectF(
                        bounds.left - spread,
                        bounds.top - spread + offset_y,
                        bounds.right + spread,
                        bounds.bottom + spread + offset_y);
                };
                frame_presented &=
                    scene.fill_rounded_rectangle(
                        surround(
                            frame_metrics.ambient_spread,
                            frame_metrics.ambient_offset_y),
                        frame_metrics.corner_radius +
                            frame_metrics.ambient_spread,
                        D2D1::ColorF(
                            0.0F,
                            0.0F,
                            0.0F,
                            opacity * (64.0F / 255.0F)));
                frame_presented &=
                    scene.fill_rounded_rectangle(
                        surround(
                            frame_metrics.contact_spread,
                            frame_metrics.contact_offset_y),
                        frame_metrics.corner_radius +
                            frame_metrics.contact_spread,
                        D2D1::ColorF(
                            0.0F,
                            0.0F,
                            0.0F,
                            opacity * (132.0F / 255.0F)));
                if (selected_cell) {
                    frame_presented &=
                        scene.draw_rounded_rectangle(
                            surround(
                                frame_metrics.selection_halo_spread,
                                0.0F),
                            frame_metrics.corner_radius +
                                frame_metrics.selection_halo_spread,
                            D2D1::ColorF(
                                0.78F,
                                0.88F,
                                1.0F,
                                220.0F / 255.0F),
                            frame_metrics.selection_halo_width);
                }
                frame_presented &=
                    scene.fill_rounded_rectangle(
                        bounds,
                        frame_metrics.corner_radius,
                        D2D1::ColorF(
                            0.025F,
                            0.035F,
                            0.055F,
                            opacity * (248.0F / 255.0F)));
                const auto image_bounds = D2D1::RectF(
                    bounds.left + frame_metrics.image_inset,
                    bounds.top + frame_metrics.image_inset,
                    bounds.right - frame_metrics.image_inset,
                    bounds.bottom - frame_metrics.image_inset);
                frame_presented &=
                    bridge.draw_bitmap(
                        covers[item].get(),
                        fixture_revision(row, 0U),
                        image_bounds,
                        opacity);
                frame_presented &=
                    scene.draw_rounded_rectangle(
                        bounds,
                        frame_metrics.corner_radius,
                        selected_cell
                            ? D2D1::ColorF(
                                  0.82F,
                                  0.91F,
                                  1.0F,
                                  232.0F / 255.0F)
                            : D2D1::ColorF(
                                  0.96F,
                                  0.97F,
                                  0.99F,
                                  opacity * (96.0F / 255.0F)),
                        frame_metrics.edge_width);
            }
            const auto toolbar = D2D1::RectF(
                static_cast<float>(layout.toolbar.x),
                static_cast<float>(layout.toolbar.y),
                static_cast<float>(
                    layout.toolbar.x + layout.toolbar.width),
                static_cast<float>(
                    layout.toolbar.y + layout.toolbar.height));
            frame_presented &=
                scene.fill_rectangle(
                    toolbar,
                    D2D1::ColorF(
                        0.03F, 0.04F, 0.06F, 1.0F));
            frame_presented &=
                scene.draw_text(
                    L"resident working-set search",
                    D2D1::RectF(
                        toolbar.left + 32.0F * scale,
                        toolbar.top,
                        toolbar.right - 16.0F * scale,
                        toolbar.bottom),
                    13.0F * scale,
                    samuel::fb2kui::GpuTextAlignment::leading,
                    D2D1::ColorF(
                        0.88F, 0.90F, 0.94F, 1.0F));

            for (std::size_t row = 0U;
                 row < row_count;
                 ++row) {
                const float top =
                    rows_rect.top +
                    static_cast<float>(row) * row_height;
                const auto bounds = D2D1::RectF(
                    rows_rect.left,
                    top,
                    rows_rect.right,
                    std::min(top + row_height, rows_rect.bottom));
                const bool focused =
                    row == (frame % std::max<std::size_t>(
                                      1U, row_count));
                frame_presented &=
                    scene.fill_rectangle(
                        bounds,
                        focused
                            ? D2D1::ColorF(
                                  0.10F,
                                  0.14F,
                                  0.22F,
                                  1.0F)
                            : D2D1::ColorF(
                                  row % 2U == 0U
                                      ? 0.027F
                                      : 0.039F,
                                  0.04F,
                                  0.06F,
                                  1.0F));
                const auto actual_row = first_visible + row;
                const auto pool_index = thumbnail_offset + row;
                std::size_t thumbnail_entry = 0U;
                if (!artwork_frame_index.find_row_class(
                        actual_row, 1U, thumbnail_entry) ||
                    thumbnail_entry != covers.size() + row) {
                    frame_presented = false;
                    break;
                }
                const float thumbnail_left =
                    static_cast<float>(
                        layout.columns.thumbnail.x) +
                    std::max(
                        0.0F,
                        (static_cast<float>(
                             layout.columns.thumbnail.width) -
                         thumbnail_extent) *
                            0.5F);
                frame_presented &= bridge.draw_bitmap(
                    thumbnails[pool_index].get(),
                    fixture_revision(actual_row, 1U),
                    D2D1::RectF(
                        thumbnail_left,
                        bounds.top +
                            (row_height - thumbnail_extent) *
                                0.5F,
                        thumbnail_left + thumbnail_extent,
                        bounds.top +
                            (row_height + thumbnail_extent) *
                                0.5F),
                    1.0F);
                frame_presented &=
                    scene.draw_text(
                        L"Maximum complexity artist",
                        D2D1::RectF(
                            bounds.left + 20.0F * scale,
                            bounds.top,
                            bounds.left + 900.0F * scale,
                            bounds.bottom),
                        13.0F * scale,
                        samuel::fb2kui::GpuTextAlignment::leading,
                        D2D1::ColorF(
                            0.92F, 0.93F, 0.95F, 1.0F));
                wchar_t album_label[96]{};
                const int album_label_length = swprintf_s(
                    album_label,
                    L"Album %llu with a long ellipsized suffix",
                    static_cast<unsigned long long>(
                        first_visible + row));
                frame_presented &=
                    scene.draw_text(
                        album_label_length > 0
                            ? std::wstring_view(
                                  album_label,
                                  static_cast<std::size_t>(
                                      album_label_length))
                            : std::wstring_view(L"Album"),
                        D2D1::RectF(
                            bounds.left + 930.0F * scale,
                            bounds.top,
                            bounds.right - 300.0F * scale,
                            bounds.bottom),
                        13.0F * scale,
                        samuel::fb2kui::GpuTextAlignment::leading,
                        D2D1::ColorF(
                            0.92F, 0.93F, 0.95F, 1.0F));
                frame_presented &=
                    scene.draw_text(
                        L"14 TRACKS  58 MIN",
                        D2D1::RectF(
                            bounds.right - 280.0F * scale,
                            bounds.top,
                            bounds.right - 16.0F * scale,
                            bounds.bottom),
                        12.0F * scale,
                        samuel::fb2kui::GpuTextAlignment::trailing,
                        D2D1::ColorF(
                            0.68F, 0.72F, 0.80F, 1.0F));
                frame_presented &=
                    scene.draw_line(
                        D2D1::Point2F(
                            bounds.left,
                            bounds.bottom - 1.0F),
                        D2D1::Point2F(
                            bounds.right,
                            bounds.bottom - 1.0F),
                        D2D1::ColorF(
                            1.0F, 1.0F, 1.0F, 0.09F));
            }
            frame_presented =
                bridge.end_frame() && frame_presented;
        }
        const auto presentation_end =
            std::chrono::steady_clock::now();
        all_frames_present &=
            frame_ready && frame_presented;

        if (frame + 1U == warmup_frames) {
            warm_uploads = bridge.upload_statistics();
            warm_scene = scene.statistics();
        }
        if (frame >= warmup_frames) {
            const double preparation =
                std::chrono::duration<double, std::milli>(
                    preparation_end - preparation_begin)
                    .count();
            const double presentation =
                std::chrono::duration<double, std::milli>(
                    presentation_end - presentation_begin)
                    .count();
            preparation_ms.push_back(preparation);
            presentation_ms.push_back(presentation);
            ++measured_presentations;
            if (preparation + presentation >
                frame_budget_ms) {
                ++missed_frames;
            }
        }
    }

    const auto final_uploads = bridge.upload_statistics();
    const auto final_scene = scene.statistics();
    expect(
        all_frames_present &&
            measured_presentations == measured_frames,
        "every warmed maximum-complexity native scene presents");
    expect(
        bridge.prepared_bitmap_count() == 0U &&
            bridge.cached_bitmap_count() ==
                expected_bitmap_count,
        "authoritative backdrop, global-row covers, and thumbnail pool remain bounded after presentation");
    expect(
        final_uploads.bitmap_creates ==
                expected_bitmap_count &&
            final_uploads.bitmap_updates == 0U &&
            final_uploads.uploaded_bytes ==
                expected_upload_bytes,
        "4K maximum profile uploads each bounded resident bitmap exactly once");
    expect(
        final_uploads.bitmap_creates ==
                warm_uploads.bitmap_creates &&
            final_uploads.bitmap_updates ==
                warm_uploads.bitmap_updates &&
            final_uploads.uploaded_bytes ==
                warm_uploads.uploaded_bytes &&
            final_scene.target_resource_creates ==
                warm_scene.target_resource_creates &&
            final_scene.text_format_creates ==
                warm_scene.text_format_creates,
        "after warmup bounded resident scrolling creates no target/text resources and uploads zero bytes");
    expect(
        final_scene.primitive_draws >
                warm_scene.primitive_draws &&
            final_scene.text_draws >
                warm_scene.text_draws,
        "measured frames execute native Direct2D primitives and DirectWrite rows");
    expect(
        bridge.backend() !=
                samuel::fb2kui::GpuRenderBackend::unavailable &&
            bridge.hardware_target_attempt_count_for_test() > 0U,
        "profile exercises the hardware-first production bridge");

    const auto profile_failures = failures - failures_before;
    const auto preparation_max = preparation_ms.empty()
                                     ? 0.0
                                     : *std::max_element(
                                           preparation_ms.begin(),
                                           preparation_ms.end());
    const auto presentation_max = presentation_ms.empty()
                                      ? 0.0
                                      : *std::max_element(
                                            presentation_ms.begin(),
                                            presentation_ms.end());
    std::cout
        << "perf_profile=maximum-realistic"
        << " assertions=" << assertions - assertions_before
        << " library_albums=" << max_library_albums
        << " client_pixels="
        << static_cast<std::uint64_t>(client_width) *
               client_height
        << " visible_rows=" << complete_rows
        << " painted_rows=" << painted_rows
        << " rendered_rows=" << virtual_window.render_count()
        << " visible_covers=" << visible_covers
        << " resident_row_thumbnails="
        << thumbnail_pool_count
        << " backdrop_edge="
        << std::max(media_width, media_height)
        << " cover_edge=" << cover_edge
        << " gpu_cache_entries="
        << bridge.cached_bitmap_count()
        << " gpu_bitmap_creates="
        << final_uploads.bitmap_creates
        << " gpu_bitmap_updates="
        << final_uploads.bitmap_updates
        << " gpu_uploaded_bytes="
        << final_uploads.uploaded_bytes
        << " warmup_frames=" << warmup_frames
        << " measured_frames=" << measured_frames
        << " frame_budget_hz=120"
        << " missed_frames=" << missed_frames
        << " prepare_p50_ms="
        << percentile(preparation_ms, 0.50)
        << " prepare_p95_ms="
        << percentile(preparation_ms, 0.95)
        << " prepare_p99_ms="
        << percentile(preparation_ms, 0.99)
        << " prepare_max_ms=" << preparation_max
        << " present_p50_ms="
        << percentile(presentation_ms, 0.50)
        << " present_p95_ms="
        << percentile(presentation_ms, 0.95)
        << " present_p99_ms="
        << percentile(presentation_ms, 0.99)
        << " present_max_ms=" << presentation_max
        << " post_warmup_upload_bytes="
        << final_uploads.uploaded_bytes -
               warm_uploads.uploaded_bytes
        << " post_warmup_bitmap_allocations="
        << final_uploads.bitmap_creates -
               warm_uploads.bitmap_creates
        << " post_warmup_target_allocations="
        << final_scene.target_resource_creates -
               warm_scene.target_resource_creates
        << " post_warmup_text_allocations="
        << final_scene.text_format_creates -
               warm_scene.text_format_creates
        << " backend=" << backend_name(bridge.backend())
        << " status="
        << (profile_failures == 0U ? "pass" : "fail")
        << '\n';
    scene.discard();
    bridge.discard();
}

void run_lightweight_static_profile(HWND window) {
    using namespace samuel::library_visualizer;
    constexpr UINT client_width = 800U;
    constexpr UINT client_height = 600U;
    constexpr std::size_t redundant_preflights = 32U;
    const auto assertions_before = assertions;
    const auto failures_before = failures;

    (void)SetWindowPos(
        window,
        nullptr,
        0,
        0,
        static_cast<int>(client_width),
        static_cast<int>(client_height),
        SWP_NOMOVE | SWP_NOACTIVATE | SWP_NOZORDER);

    samuel::fb2kui::GpuRenderBridge bridge;
    samuel::fb2kui::GpuSceneResources scene;
    Gdiplus::Bitmap static_cover(
        384, 384, PixelFormat32bppPARGB);
    bool cpu_surfaces_ready = fill_bitmap(
        static_cover,
        Gdiplus::Color(255, 54, 86, 128));
    expect(
        cpu_surfaces_ready,
        "lightweight static fixtures allocate coherently");

    const auto panel = D2D1::RectF(
        0.0F,
        0.0F,
        static_cast<float>(client_width),
        static_cast<float>(client_height));
    bool initial_frame =
        bridge.initialize(window) &&
        bridge.prepare_frame_resources(
            client_width,
            client_height) &&
        bridge.prepare_bitmap(&static_cover, 1U) &&
        scene.prepare_target(
            bridge.target(),
            bridge.target_generation()) &&
        scene.prepare_text(
            13.0F,
            samuel::fb2kui::GpuTextAlignment::leading) &&
        bridge.begin_frame(
            client_width,
            client_height,
            D2D1::ColorF(D2D1::ColorF::Black)) &&
        scene.fill_rectangle(
            panel,
            D2D1::ColorF(0.02F, 0.03F, 0.05F, 1.0F)) &&
        bridge.draw_bitmap(
            &static_cover,
            1U,
            D2D1::RectF(208.0F, 64.0F, 592.0F, 448.0F)) &&
        scene.draw_text(
            L"Static library",
            D2D1::RectF(24.0F, 500.0F, 776.0F, 540.0F),
            13.0F,
            samuel::fb2kui::GpuTextAlignment::leading,
            D2D1::ColorF(0.92F, 0.94F, 0.98F, 1.0F)) &&
        bridge.end_frame();
    expect(initial_frame, "lightweight static frame presents once");
    const auto initial_statistics = bridge.upload_statistics();
    const auto initial_scene = scene.statistics();

    interaction_performance_policy::EffectAccumulator frame_effects;
    interaction_performance_policy::HandoffEffectAccumulator
        handoff_effects;
    interaction_performance_policy::SettledEffectAccumulator
        settled_effects;
    const auto idle_frame = frame_effects.consume();
    const auto idle_handoff = handoff_effects.consume();
    const auto idle_settled = settled_effects.consume();
    const auto idle_paint = paint_policy::plan(
        {},
        {0.0, 0.0, 800.0, 330.0},
        {0.0, 550.0, 800.0, 600.0},
        {0.0, 330.0, 800.0, 370.0},
        {0.0, 370.0, 800.0, 550.0},
        30.0,
        6U);
    expect(
        idle_frame.empty() && idle_handoff.empty() &&
            idle_settled.empty() &&
            !idle_paint.draw_stage &&
            !idle_paint.draw_toolbar &&
            !idle_paint.draw_header &&
            !idle_paint.draw_rows &&
            idle_paint.dirty_pixels == 0U,
        "static idle policy admits zero presentation work");

    bool preflight_reuse = true;
    for (std::size_t iteration = 0U;
         iteration < redundant_preflights;
         ++iteration) {
        preflight_reuse =
            bridge.prepare_frame_resources(
                client_width,
                client_height) &&
            bridge.prepare_bitmap(&static_cover, 1U) &&
            scene.prepare_target(
                bridge.target(),
                bridge.target_generation()) &&
            scene.prepare_text(
                13.0F,
                samuel::fb2kui::GpuTextAlignment::leading) &&
            preflight_reuse;
    }
    const auto final_statistics = bridge.upload_statistics();
    const auto final_scene = scene.statistics();
    expect(
        preflight_reuse,
        "redundant static preflights remain coherent");
    expect(
        final_statistics.bitmap_creates ==
                initial_statistics.bitmap_creates &&
            final_statistics.bitmap_updates ==
                initial_statistics.bitmap_updates &&
            final_statistics.uploaded_bytes ==
                initial_statistics.uploaded_bytes &&
            final_statistics.cache_hits -
                    initial_statistics.cache_hits ==
                redundant_preflights &&
            final_scene.target_resource_creates ==
                initial_scene.target_resource_creates &&
            final_scene.text_format_creates ==
                initial_scene.text_format_creates &&
            bridge.cached_bitmap_count() == 1U,
        "static preflights cause zero new allocations, updates, or uploads");

    const auto profile_failures = failures - failures_before;
    std::cout
        << "perf_profile=lightweight-static"
        << " assertions=" << assertions - assertions_before
        << " idle_presentations=0"
        << " redundant_preflights=" << redundant_preflights
        << " gpu_cache_entries=" << bridge.cached_bitmap_count()
        << " gpu_bitmap_create_delta="
        << final_statistics.bitmap_creates -
               initial_statistics.bitmap_creates
        << " gpu_bitmap_update_delta="
        << final_statistics.bitmap_updates -
               initial_statistics.bitmap_updates
        << " gpu_cache_hit_delta="
        << final_statistics.cache_hits -
               initial_statistics.cache_hits
        << " gpu_uploaded_byte_delta="
        << final_statistics.uploaded_bytes -
               initial_statistics.uploaded_bytes
        << " gpu_target_resource_create_delta="
        << final_scene.target_resource_creates -
               initial_scene.target_resource_creates
        << " gpu_text_format_create_delta="
        << final_scene.text_format_creates -
               initial_scene.text_format_creates
        << " status="
        << (profile_failures == 0U ? "pass" : "fail")
        << '\n';
    scene.discard();
    bridge.discard();
}

void run_human_burst_profile(HWND window) {
    using namespace samuel::library_visualizer;
    namespace interaction = interaction_performance_policy;
    namespace cache = samuel::fb2kui::artwork_cache_policy;
    constexpr std::size_t deliberate_inputs = 20U;
    constexpr std::size_t held_inputs = 120U;
    constexpr std::uint64_t deliberate_spacing_ms = 150U;
    constexpr std::uint64_t held_spacing_ms = 8U;
    constexpr std::size_t held_inputs_per_frame =
        interaction::frame_interval_ms / held_spacing_ms;
    static_assert(
        deliberate_spacing_ms > interaction::frame_interval_ms);
    static_assert(held_inputs_per_frame == 2U);
    const auto assertions_before = assertions;
    const auto failures_before = failures;

    (void)SetWindowPos(
        window,
        nullptr,
        0,
        0,
        1280,
        720,
        SWP_NOMOVE | SWP_NOACTIVATE | SWP_NOZORDER);

    interaction::EffectAccumulator frame_effects;
    interaction::HandoffEffectAccumulator handoff_effects;
    interaction::SettledEffectAccumulator settled_effects;
    interaction::NavigationAnimationGate animation_gate;
    std::size_t deliberate_frame_commits = 0U;
    std::size_t deliberate_handoff_commits = 0U;
    std::size_t animated_steps = 0U;
    std::size_t maximum_rows_per_frame = 0U;
    for (std::size_t index = 0U;
         index < deliberate_inputs;
         ++index) {
        if (animation_gate.allow(
                static_cast<std::uint64_t>(index) *
                    deliberate_spacing_ms,
                true)) {
            ++animated_steps;
        }
        (void)frame_effects.note(
            interaction::DeferredEffect::repaint_rows |
                interaction::DeferredEffect::repaint_stage,
            index,
            index + 1U);
        (void)settled_effects.note(
            interaction::DeferredEffect::publish_selection |
            interaction::DeferredEffect::refresh_palette |
            interaction::DeferredEffect::
                refresh_artwork_requests);
        (void)handoff_effects.note(
            interaction::DeferredEffect::publish_selection);
        const auto batch = frame_effects.consume();
        if (!batch.empty()) {
            ++deliberate_frame_commits;
            maximum_rows_per_frame = std::max(
                maximum_rows_per_frame,
                batch.dirty_rows.end -
                    batch.dirty_rows.begin + 1U);
        }
        deliberate_handoff_commits +=
            handoff_effects.consume().empty() ? 0U : 1U;
    }
    const auto settled = settled_effects.consume();
    expect(
        deliberate_frame_commits == deliberate_inputs &&
            deliberate_handoff_commits == deliberate_inputs &&
            frame_effects.revision() == deliberate_inputs &&
            settled.revision == deliberate_inputs &&
            animated_steps == 1U &&
            maximum_rows_per_frame == 2U,
        "twenty inputs over three seconds preserve every local target and one final derived commit");

    interaction::EffectAccumulator held_frame_effects;
    interaction::HandoffEffectAccumulator held_handoff_effects;
    interaction::SettledEffectAccumulator held_settled_effects;
    std::size_t held_frame_commits = 0U;
    std::size_t held_handoff_commits = 0U;
    std::size_t held_maximum_rows = 0U;
    for (std::size_t index = 0U;
         index < held_inputs;
         ++index) {
        (void)held_frame_effects.note(
            interaction::DeferredEffect::repaint_rows,
            index,
            index + 1U);
        (void)held_settled_effects.note(
            interaction::DeferredEffect::publish_selection |
            interaction::DeferredEffect::
                refresh_artwork_requests);
        (void)held_handoff_effects.note(
            interaction::DeferredEffect::publish_selection);
        // The deterministic replay places two 8 ms repeats in each 16 ms
        // frame. This checks scheduling policy, not machine throughput.
        if ((index + 1U) % held_inputs_per_frame == 0U) {
            const auto batch = held_frame_effects.consume();
            ++held_frame_commits;
            held_maximum_rows = std::max(
                held_maximum_rows,
                batch.dirty_rows.end -
                    batch.dirty_rows.begin + 1U);
        }
        if ((index + 1U) % 8U == 0U) {
            held_handoff_commits +=
                held_handoff_effects.consume().empty() ? 0U : 1U;
        }
    }
    const auto held_settled = held_settled_effects.consume();
    expect(
        held_frame_commits == held_inputs / 2U &&
            held_handoff_commits == held_inputs / 8U &&
            held_frame_effects.revision() == held_inputs &&
            held_settled.revision == held_inputs &&
            held_maximum_rows == 3U,
        "held-key replay is frame-bounded without dropping input");

    auto first_row = max_library_albums / 2U;
    constexpr std::size_t visible_rows = 48U;
    for (std::size_t index = 0U;
         index < deliberate_inputs;
         ++index) {
        first_row = layout_policy::apply_wheel(
                        first_row,
                        max_library_albums,
                        visible_rows,
                        -120,
                        0)
                        .first_row;
    }
    expect(
        first_row == max_library_albums / 2U + 60U,
        "twenty fast wheel inputs converge exactly without scanning the library");

    std::size_t view_present_commits = 0U;
    std::size_t view_cache_only = 0U;
    std::size_t replaced_source_discards = 0U;
    std::size_t source_present_commits = 0U;
    for (std::size_t index = 0U;
         index < deliberate_inputs;
         ++index) {
        cache::RequestStamp view_request;
        view_request.key.album_token = index + 1U;
        view_request.key.size = {512U, 512U, 100U};
        view_request.library_generation = 1U;
        view_request.view_generation = index + 1U;
        const auto view_disposition = cache::classify_result(
            view_request,
            1U,
            deliberate_inputs,
            true,
            true,
            true,
            index + 1U == deliberate_inputs);
        view_present_commits +=
            view_disposition ==
            cache::ResultDisposition::cache_and_present;
        view_cache_only +=
            view_disposition ==
            cache::ResultDisposition::cache_only;

        auto source_request = view_request;
        source_request.library_generation = index + 1U;
        source_request.view_generation = 1U;
        const auto source_disposition = cache::classify_result(
            source_request,
            deliberate_inputs,
            1U,
            true,
            true,
            true,
            index + 1U == deliberate_inputs);
        replaced_source_discards +=
            source_disposition ==
            cache::ResultDisposition::discard;
        source_present_commits +=
            source_disposition ==
            cache::ResultDisposition::cache_and_present;
    }
    expect(
        view_present_commits == 1U &&
            view_cache_only == deliberate_inputs - 1U &&
            replaced_source_discards ==
                deliberate_inputs - 1U &&
            source_present_commits == 1U,
        "rapid target/source results admit only the latest presentation generation");

    samuel::fb2kui::GpuRenderBridge bridge;
    Gdiplus::Bitmap latest_cover(
        512,
        512,
        PixelFormat32bppPARGB);
    const bool latest_ready = fill_bitmap(
        latest_cover,
        Gdiplus::Color(255, 88, 126, 174));
    const auto destination =
        D2D1::RectF(384.0F, 104.0F, 896.0F, 616.0F);
    const bool latest_presented =
        latest_ready &&
        bridge.initialize(window) &&
        bridge.prepare_frame_resources(1280U, 720U) &&
        bridge.prepare_bitmap(
            &latest_cover,
            deliberate_inputs) &&
        bridge.begin_frame(
            1280U,
            720U,
            D2D1::ColorF(D2D1::ColorF::Black)) &&
        bridge.draw_bitmap(
            &latest_cover,
            deliberate_inputs,
            destination) &&
        bridge.end_frame();
    const auto statistics = bridge.upload_statistics();
    expect(
        latest_presented &&
            statistics.bitmap_creates == 1U &&
            statistics.bitmap_updates == 0U &&
            statistics.uploaded_bytes ==
                512U * 512U * 4U &&
            bridge.cached_bitmap_count() == 1U,
        "burst publishes and uploads only the final coherent target");

    const auto profile_failures = failures - failures_before;
    std::cout
        << "perf_profile=human-burst"
        << " assertions=" << assertions - assertions_before
        << " deliberate_inputs=" << deliberate_inputs
        << " deliberate_spacing_ms="
        << deliberate_spacing_ms
        << " deliberate_frame_commits="
        << deliberate_frame_commits
        << " held_inputs=" << held_inputs
        << " held_spacing_ms=" << held_spacing_ms
        << " frame_interval_ms="
        << interaction::frame_interval_ms
        << " held_frame_commits=" << held_frame_commits
        << " deliberate_settled_commits=1"
        << " deliberate_handoff_commits="
        << deliberate_handoff_commits
        << " held_settled_commits=1"
        << " held_handoff_commits="
        << held_handoff_commits
        << " latest_present_commits=" << view_present_commits
        << " latest_source_commits=" << source_present_commits
        << " stale_cache_only=" << view_cache_only
        << " replaced_source_discards="
        << replaced_source_discards
        << " gpu_bitmap_creates="
        << statistics.bitmap_creates
        << " gpu_cache_entries="
        << bridge.cached_bitmap_count()
        << " gpu_uploaded_bytes="
        << statistics.uploaded_bytes
        << " status="
        << (profile_failures == 0U ? "pass" : "fail")
        << '\n';
    bridge.discard();
}

void run_full_capacity_lookup_and_churn_checks(HWND window) {
    constexpr std::size_t capacity =
        samuel::fb2kui::GpuFrameWorkingSet::max_bitmap_count;
    constexpr auto admission_probe_count =
        static_cast<std::uint64_t>(capacity) *
        static_cast<std::uint64_t>(capacity - 1U) / 2U;
    constexpr auto resolve_probe_count =
        static_cast<std::uint64_t>(capacity) *
        static_cast<std::uint64_t>(capacity + 1U) / 2U;
    constexpr UINT client_width = 3840U;
    constexpr UINT client_height = 2160U;
    constexpr std::size_t warmup_frames = 8U;
    constexpr std::size_t measured_frames = 120U;
    constexpr double frame_budget_ms = 1000.0 / 120.0;
    (void)SetWindowPos(
        window,
        nullptr,
        0,
        0,
        static_cast<int>(client_width),
        static_cast<int>(client_height),
        SWP_NOMOVE | SWP_NOACTIVATE | SWP_NOZORDER);
    const auto failures_before = failures;

    samuel::fb2kui::GpuRenderBridge bridge;
    const auto resident_capacity =
        bridge.cached_bitmap_capacity_for_test();
    const auto prepared_capacity =
        bridge.prepared_bitmap_capacity_for_test();
    expect(
        resident_capacity >= capacity &&
            prepared_capacity >= capacity,
        "bridge reserves the complete 512-entry metadata domain before paint");

    std::vector<std::unique_ptr<Gdiplus::Bitmap>> surfaces;
    surfaces.reserve(capacity + 1U);
    bool surfaces_ready = true;
    for (std::size_t index = 0U;
         index <= capacity && surfaces_ready;
         ++index) {
        auto surface = std::make_unique<Gdiplus::Bitmap>(
            1, 1, PixelFormat32bppPARGB);
        surfaces_ready =
            surface &&
            fill_bitmap(
                *surface,
                Gdiplus::Color(
                    255,
                    static_cast<BYTE>(index & 0xFFU),
                    static_cast<BYTE>((index * 3U) & 0xFFU),
                    static_cast<BYTE>((index * 7U) & 0xFFU)));
        if (surfaces_ready) {
            surfaces.push_back(std::move(surface));
        }
    }
    expect(
        surfaces_ready && surfaces.size() == capacity + 1U,
        "full-capacity lookup fixture creates 513 bounded CPU surfaces");

    bool prepared =
        surfaces_ready && bridge.initialize(window) &&
        bridge.prepare_frame_resources(client_width, client_height);
    for (std::size_t index = 0U;
         index < capacity && prepared;
         ++index) {
        prepared = bridge.prepare_bitmap(
            surfaces[index].get(),
            static_cast<std::uint64_t>(index + 1U));
    }
    expect(
        prepared &&
            bridge.cached_bitmap_count() == capacity &&
            bridge.prepared_bitmap_count() == capacity,
        "all 512 unique resident and prepared identities are admitted coherently");

    bool presented = false;
    if (prepared &&
        bridge.begin_frame(
            client_width,
            client_height,
            D2D1::ColorF(D2D1::ColorF::Black))) {
        bool draws_ready = true;
        for (std::size_t index = 0U;
             index < capacity && draws_ready;
             ++index) {
            draws_ready = bridge.draw_bitmap(
                surfaces[index].get(),
                static_cast<std::uint64_t>(index + 1U),
                D2D1::RectF(0.0F, 0.0F, 1.0F, 1.0F));
        }
        const bool ended = bridge.end_frame();
        presented = draws_ready && ended;
    }
    const auto full = bridge.lookup_statistics_for_test();
    expect(
        presented &&
            full.prepared_admission_probes == admission_probe_count &&
            full.resident_admission_probes == admission_probe_count &&
            full.prepared_resolve_probes == resolve_probe_count &&
            full.resident_resolve_probes == resolve_probe_count,
        "full-capacity admission and draw lookup probe counts are deterministic");
    expect(
        bridge.cached_bitmap_capacity_for_test() == resident_capacity &&
            bridge.prepared_bitmap_capacity_for_test() == prepared_capacity,
        "full-capacity metadata admission performs no vector growth");

    bridge.reset_lookup_statistics_for_test();
    std::vector<double> preparation_ms;
    std::vector<double> presentation_ms;
    preparation_ms.reserve(measured_frames);
    presentation_ms.reserve(measured_frames);
    std::size_t missed_frames = 0U;
    bool measured_frames_presented = true;
    for (std::size_t frame = 0U;
         frame < warmup_frames + measured_frames;
         ++frame) {
        const auto preparation_begin =
            std::chrono::steady_clock::now();
        bool frame_ready = bridge.prepare_frame_resources(
            client_width, client_height);
        for (std::size_t index = 0U;
             index < capacity && frame_ready;
             ++index) {
            frame_ready = bridge.prepare_bitmap(
                surfaces[index].get(),
                static_cast<std::uint64_t>(index + 1U));
        }
        const auto preparation_end =
            std::chrono::steady_clock::now();
        bool frame_presented = false;
        if (frame_ready &&
            bridge.begin_frame(
                client_width,
                client_height,
                D2D1::ColorF(D2D1::ColorF::Black))) {
            bool draws_ready = true;
            for (std::size_t index = 0U;
                 index < capacity && draws_ready;
                 ++index) {
                draws_ready = bridge.draw_bitmap(
                    surfaces[index].get(),
                    static_cast<std::uint64_t>(index + 1U),
                    D2D1::RectF(
                        0.0F, 0.0F, 1.0F, 1.0F));
            }
            const bool ended = bridge.end_frame();
            frame_presented = draws_ready && ended;
        }
        const auto presentation_end =
            std::chrono::steady_clock::now();
        measured_frames_presented &= frame_presented;
        if (frame >= warmup_frames) {
            const double preparation =
                std::chrono::duration<double, std::milli>(
                    preparation_end - preparation_begin)
                    .count();
            const double presentation =
                std::chrono::duration<double, std::milli>(
                    presentation_end - preparation_end)
                    .count();
            preparation_ms.push_back(preparation);
            presentation_ms.push_back(presentation);
            if (preparation + presentation > frame_budget_ms) {
                ++missed_frames;
            }
        }
    }
    const auto measured = bridge.lookup_statistics_for_test();
    const auto total_frames = warmup_frames + measured_frames;
    expect(
        measured_frames_presented &&
            preparation_ms.size() == measured_frames &&
            presentation_ms.size() == measured_frames &&
            measured.prepared_admission_probes ==
                admission_probe_count * total_frames &&
            measured.resident_admission_probes ==
                resolve_probe_count * total_frames &&
            measured.prepared_resolve_probes ==
                resolve_probe_count * total_frames &&
            measured.resident_resolve_probes ==
                resolve_probe_count * total_frames,
        "every warmed full-capacity 4K frame performs the bounded expected lookup work");
    const auto prepare_p50 = percentile(preparation_ms, 0.50);
    const auto prepare_p95 = percentile(preparation_ms, 0.95);
    const auto prepare_p99 = percentile(preparation_ms, 0.99);
    const auto present_p50 = percentile(presentation_ms, 0.50);
    const auto present_p95 = percentile(presentation_ms, 0.95);
    const auto present_p99 = percentile(presentation_ms, 0.99);

    bridge.reset_lookup_statistics_for_test();
    bool churn_prepared =
        bridge.prepare_frame_resources(client_width, client_height) &&
        bridge.prepare_bitmap(
            surfaces.back().get(),
            static_cast<std::uint64_t>(capacity + 1U));
    bool churn_presented = false;
    if (churn_prepared &&
        bridge.begin_frame(
            client_width,
            client_height,
            D2D1::ColorF(D2D1::ColorF::Black))) {
        const bool drew = bridge.draw_bitmap(
            surfaces.back().get(),
            static_cast<std::uint64_t>(capacity + 1U),
            D2D1::RectF(0.0F, 0.0F, 1.0F, 1.0F));
        const bool ended = bridge.end_frame();
        churn_presented = drew && ended;
    }
    const auto churn = bridge.lookup_statistics_for_test();
    expect(
        churn_presented &&
            bridge.cached_bitmap_count() == capacity &&
            churn.prepared_admission_probes == 0U &&
            churn.resident_admission_probes == capacity &&
            churn.prepared_resolve_probes == 1U &&
            churn.resident_resolve_probes == capacity,
        "one full-cache churn admission has a deterministic bounded scan");

    const auto before_discard = bridge.cached_bitmap_count();
    bridge.discard_bitmap(surfaces.front().get());
    const bool oldest_was_evicted =
        bridge.cached_bitmap_count() == before_discard;
    bridge.discard_bitmap(surfaces.back().get());
    expect(
        oldest_was_evicted &&
            bridge.cached_bitmap_count() + 1U == before_discard,
        "full-cache churn evicts the deterministic oldest identity only");

    std::cout
        << "gpu_lookup_profile=full-capacity"
        << " entries=" << capacity
        << " admission_probes=" << admission_probe_count
        << " resolve_probes=" << resolve_probe_count
        << " warmup_frames=" << warmup_frames
        << " measured_frames=" << measured_frames
        << " frame_budget_hz=120"
        << " missed_frames=" << missed_frames
        << " prepare_p50_ms=" << prepare_p50
        << " prepare_p95_ms=" << prepare_p95
        << " prepare_p99_ms=" << prepare_p99
        << " present_p50_ms=" << present_p50
        << " present_p95_ms=" << present_p95
        << " present_p99_ms=" << present_p99
        << " status="
        << (failures == failures_before ? "pass" : "fail")
        << '\n';
    bridge.discard();
}

void run_cold_artwork_recovery_profile(HWND window) {
    constexpr UINT width_4k = 3840U;
    constexpr UINT height_4k = 2160U;
    constexpr UINT width_small = 1920U;
    constexpr UINT height_small = 1080U;
    constexpr UINT cover_edge =
        samuel::fb2kui::artwork_cache_policy::
            maximum_pixel_extent;
    constexpr std::size_t cold_samples = 3U;
    constexpr std::size_t cover_count = cold_samples + 2U;
    constexpr double frame_budget_ms = 1000.0 / 120.0;
    constexpr std::uint64_t cover_bytes =
        static_cast<std::uint64_t>(cover_edge) *
        cover_edge * 4U;
    const auto assertions_before = assertions;
    const auto failures_before = failures;

    (void)SetWindowPos(
        window,
        nullptr,
        0,
        0,
        static_cast<int>(width_4k),
        static_cast<int>(height_4k),
        SWP_NOMOVE | SWP_NOACTIVATE | SWP_NOZORDER);

    std::vector<std::unique_ptr<Gdiplus::Bitmap>> covers;
    covers.reserve(cover_count);
    bool fixtures_ready = true;
    for (std::size_t index = 0U;
         index < cover_count && fixtures_ready;
         ++index) {
        auto cover = std::make_unique<Gdiplus::Bitmap>(
            static_cast<INT>(cover_edge),
            static_cast<INT>(cover_edge),
            PixelFormat32bppPARGB);
        fixtures_ready =
            cover &&
            fill_bitmap(
                *cover,
                Gdiplus::Color(
                    255,
                    static_cast<BYTE>(40U + index * 31U),
                    static_cast<BYTE>(72U + index * 23U),
                    static_cast<BYTE>(104U + index * 19U)));
        if (fixtures_ready) {
            covers.push_back(std::move(cover));
        }
    }
    Gdiplus::Bitmap cpu_surface(
        static_cast<INT>(width_4k),
        static_cast<INT>(height_4k),
        PixelFormat32bppPARGB);
    fixtures_ready =
        fixtures_ready &&
        covers.size() == cover_count &&
        cpu_surface.GetLastStatus() == Gdiplus::Ok;
    expect(
        fixtures_ready,
        "maximum-size covers and the bounded 4K CPU fallback surface allocate coherently");

    samuel::fb2kui::GpuRenderBridge bridge;
    const bool bridge_ready =
        fixtures_ready && bridge.initialize(window);
    expect(
        bridge_ready,
        "cold-artwork recovery bridge initializes for the production 4K path");
    if (!bridge_ready) {
        bridge.discard();
        return;
    }

    struct TimedPresentation final {
        bool visible = false;
        bool used_gpu = false;
        std::size_t gpu_attempts = 0U;
        bool missed_budget = false;
        double preparation_ms = 0.0;
        double presentation_ms = 0.0;
        double fallback_ms = 0.0;
    };
    std::size_t logical_presentations = 0U;
    std::size_t gpu_attempts = 0U;
    std::size_t maximum_gpu_attempts = 0U;
    std::size_t gpu_presentations = 0U;
    std::size_t fallback_presentations = 0U;
    std::size_t full_quality_fallback_presentations = 0U;
    std::size_t domain_retry_attempts = 0U;
    std::size_t domain_retry_successes = 0U;
    std::size_t blank_frames = 0U;
    std::size_t timed_4k_frames = 0U;
    std::size_t missed_4k_frames = 0U;
    std::size_t peak_gpu_bitmap_bytes = 0U;

    auto gpu_attempt = [&bridge](
                           Gdiplus::Bitmap* cover,
                           std::uint64_t revision,
                           UINT width,
                           UINT height,
                           TimedPresentation& result,
                           bool inject_end_draw_loss) {
        ++result.gpu_attempts;
        const auto preparation_begin =
            std::chrono::steady_clock::now();
        const bool prepared =
            bridge.prepare_frame_resources(width, height) &&
            bridge.prepare_bitmap(cover, revision);
        const auto preparation_end =
            std::chrono::steady_clock::now();
        bool presented = false;
        if (prepared &&
            bridge.begin_frame(
                width,
                height,
                D2D1::ColorF(D2D1::ColorF::Black))) {
            const bool drew = bridge.draw_bitmap_aspect_fill(
                cover,
                revision,
                D2D1::RectF(
                    0.0F,
                    0.0F,
                    static_cast<float>(width),
                    static_cast<float>(height)));
            if (drew && inject_end_draw_loss && bridge.target()) {
                (void)bridge.target()->EndDraw();
            }
            const bool ended = bridge.end_frame();
            presented = drew && ended;
        }
        const auto presentation_end =
            std::chrono::steady_clock::now();
        result.preparation_ms +=
            std::chrono::duration<double, std::milli>(
                preparation_end - preparation_begin)
                .count();
        result.presentation_ms +=
            std::chrono::duration<double, std::milli>(
                presentation_end - preparation_end)
                .count();
        return presented;
    };

    auto cpu_attempt = [&cpu_surface](
                           Gdiplus::Bitmap* cover,
                           double& elapsed_ms) {
        const auto begin = std::chrono::steady_clock::now();
        Gdiplus::Graphics graphics(&cpu_surface);
        bool visible =
            cover &&
            graphics.GetLastStatus() == Gdiplus::Ok;
        if (visible) {
            visible =
                graphics.SetSmoothingMode(
                    Gdiplus::SmoothingModeAntiAlias) ==
                    Gdiplus::Ok &&
                graphics.SetInterpolationMode(
                    Gdiplus::InterpolationModeHighQualityBicubic) ==
                    Gdiplus::Ok &&
                graphics.SetPixelOffsetMode(
                    Gdiplus::PixelOffsetModeHighQuality) ==
                    Gdiplus::Ok;
        }
        visible =
            visible &&
            graphics.Clear(
                Gdiplus::Color(255, 4, 6, 10)) ==
                Gdiplus::Ok &&
            graphics.DrawImage(
                cover,
                Gdiplus::Rect(
                    0,
                    0,
                    static_cast<INT>(width_4k),
                    static_cast<INT>(height_4k)),
                0,
                0,
                static_cast<INT>(cover->GetWidth()),
                static_cast<INT>(cover->GetHeight()),
                Gdiplus::UnitPixel) == Gdiplus::Ok;
        Gdiplus::Color sample;
        visible =
            visible &&
            cpu_surface.GetPixel(
                static_cast<INT>(width_4k / 2U),
                static_cast<INT>(height_4k / 2U),
                &sample) == Gdiplus::Ok &&
            sample.GetA() != 0U &&
            (sample.GetR() != 0U ||
             sample.GetG() != 0U ||
             sample.GetB() != 0U);
        const auto end =
            std::chrono::steady_clock::now();
        elapsed_ms =
            std::chrono::duration<double, std::milli>(
                end - begin)
                .count();
        return visible;
    };

    auto note_budget =
        [&](TimedPresentation& result, bool is_4k) {
            if (!is_4k) {
                return;
            }
            ++timed_4k_frames;
            if (result.preparation_ms +
                    result.presentation_ms +
                    result.fallback_ms >
                frame_budget_ms) {
                ++missed_4k_frames;
                result.missed_budget = true;
            }
        };

    auto present = [&](Gdiplus::Bitmap* cover,
                       std::uint64_t revision,
                       UINT width,
                       UINT height,
                       bool is_4k,
                       bool inject_first_end_draw_loss = false,
                       bool inject_retry_bitmap_loss = false) {
        TimedPresentation result;
        ++logical_presentations;
        const bool domain_available_before =
            bridge.backend() !=
            samuel::fb2kui::GpuRenderBackend::unavailable;
        result.used_gpu = gpu_attempt(
            cover,
            revision,
            width,
            height,
            result,
            inject_first_end_draw_loss);
        if (!result.used_gpu && domain_available_before &&
            bridge.backend() ==
                samuel::fb2kui::GpuRenderBackend::unavailable) {
            ++domain_retry_attempts;
            if (inject_retry_bitmap_loss) {
                bridge.fail_next_bitmap_creation_for_test();
            }
            result.used_gpu = gpu_attempt(
                cover,
                revision,
                width,
                height,
                result,
                false);
            if (result.used_gpu) {
                ++domain_retry_successes;
            }
        }
        gpu_attempts += result.gpu_attempts;
        maximum_gpu_attempts = std::max(
            maximum_gpu_attempts, result.gpu_attempts);
        if (result.used_gpu) {
            result.visible = true;
            ++gpu_presentations;
            peak_gpu_bitmap_bytes = std::max(
                peak_gpu_bitmap_bytes,
                bridge.cached_bitmap_bytes());
        } else {
            result.visible =
                cpu_attempt(cover, result.fallback_ms);
            ++fallback_presentations;
            if (result.visible) {
                ++full_quality_fallback_presentations;
            }
            if (!result.visible) {
                ++blank_frames;
            }
        }
        note_budget(result, is_4k);
        return result;
    };

    const auto incumbent = present(
        covers[0U].get(),
        1U,
        width_4k,
        height_4k,
        true);
    expect(
        incumbent.visible && incumbent.used_gpu,
        "the incumbent maximum-size cover establishes a coherent 4K frame");

    const std::size_t initialization_missed_4k_frames =
        incumbent.missed_budget ? 1U : 0U;

    const samuel::library_visualizer::stage_artwork_policy::
        OwnerKey incumbent_owner{
            1U, 1U, cover_edge, cover_edge, 100U, 0U};
    const samuel::library_visualizer::stage_artwork_policy::
        OwnerKey pending_owner{
            1U, 2U, cover_edge, cover_edge, 100U, 0U};
    const auto pending_plan =
        samuel::library_visualizer::stage_artwork_policy::plan(
            pending_owner,
            samuel::library_visualizer::stage_artwork_policy::
                OwnerKey{},
            false,
            incumbent_owner,
            true,
            true);

    const auto before_pending = bridge.upload_statistics();
    const auto pending = present(
        covers[0U].get(),
        1U,
        width_4k,
        height_4k,
        true);
    const auto after_pending = bridge.upload_statistics();
    const std::size_t retained_presentations =
        pending.visible &&
                pending.used_gpu &&
                pending_plan.source ==
                    samuel::library_visualizer::
                        stage_artwork_policy::
                            DisplaySource::retained &&
                after_pending.bitmap_creates ==
                    before_pending.bitmap_creates &&
                after_pending.uploaded_bytes ==
                    before_pending.uploaded_bytes
            ? 1U
            : 0U;
    expect(
        retained_presentations == 1U,
        "an unseen pending owner retains the last coherent cover without another upload");

    std::vector<double> cold_preparation_ms;
    std::vector<double> cold_presentation_ms;
    std::vector<double> domain_retry_samples_ms;
    std::vector<double> recovery_samples_ms;
    cold_preparation_ms.reserve(cold_samples);
    cold_presentation_ms.reserve(cold_samples);
    domain_retry_samples_ms.reserve(3U);
    recovery_samples_ms.reserve(5U);
    bool cold_frames_coherent = true;
    for (std::size_t index = 1U;
         index <= cold_samples;
         ++index) {
        const auto cold = present(
            covers[index].get(),
            static_cast<std::uint64_t>(index + 1U),
            width_4k,
            height_4k,
            true);
        cold_frames_coherent &=
            cold.visible && cold.used_gpu;
        cold_preparation_ms.push_back(cold.preparation_ms);
        cold_presentation_ms.push_back(cold.presentation_ms);
    }
    expect(
        cold_frames_coherent &&
            bridge.cached_bitmap_count() == cold_samples + 1U &&
            peak_gpu_bitmap_bytes ==
                cover_bytes * (cold_samples + 1U),
        "three unseen maximum-size covers upload inside the bounded resident domain");

    bridge.fail_next_bitmap_creation_for_test();
    const auto failed_creation = present(
        covers.back().get(),
        static_cast<std::uint64_t>(cover_count),
        width_4k,
        height_4k,
        true);
    domain_retry_samples_ms.push_back(
        failed_creation.preparation_ms +
        failed_creation.presentation_ms);
    expect(
        failed_creation.visible &&
            failed_creation.used_gpu &&
            failed_creation.gpu_attempts == 2U &&
            domain_retry_attempts == 1U &&
            domain_retry_successes == 1U &&
            bridge.has_device_resources_for_test() &&
            bridge.cached_bitmap_count() == 1U,
        "an unseen-cover CreateBitmap failure retries once and presents the full-quality GPU frame immediately");

    const auto before_creation_followup =
        bridge.upload_statistics();
    const auto creation_recovery = present(
        covers.back().get(),
        static_cast<std::uint64_t>(cover_count),
        width_4k,
        height_4k,
        true);
    recovery_samples_ms.push_back(
        creation_recovery.preparation_ms +
        creation_recovery.presentation_ms);
    const auto after_creation_followup =
        bridge.upload_statistics();
    expect(
        creation_recovery.visible &&
            creation_recovery.used_gpu &&
            creation_recovery.gpu_attempts == 1U &&
            after_creation_followup.bitmap_creates ==
                before_creation_followup.bitmap_creates &&
            after_creation_followup.uploaded_bytes ==
                before_creation_followup.uploaded_bytes &&
            bridge.cached_bitmap_count() == 1U,
        "the exact recovered cover remains resident on the next 4K frame without another upload");

    const auto before_resize = bridge.upload_statistics();
    (void)SetWindowPos(
        window,
        nullptr,
        0,
        0,
        static_cast<int>(width_small),
        static_cast<int>(height_small),
        SWP_NOMOVE | SWP_NOACTIVATE | SWP_NOZORDER);
    const auto resize_down = present(
        covers.back().get(),
        static_cast<std::uint64_t>(cover_count),
        width_small,
        height_small,
        false);
    recovery_samples_ms.push_back(
        resize_down.preparation_ms +
        resize_down.presentation_ms);
    (void)SetWindowPos(
        window,
        nullptr,
        0,
        0,
        static_cast<int>(width_4k),
        static_cast<int>(height_4k),
        SWP_NOMOVE | SWP_NOACTIVATE | SWP_NOZORDER);
    const auto resize_up = present(
        covers.back().get(),
        static_cast<std::uint64_t>(cover_count),
        width_4k,
        height_4k,
        true);
    recovery_samples_ms.push_back(
        resize_up.preparation_ms +
        resize_up.presentation_ms);
    const auto after_resize = bridge.upload_statistics();
    expect(
        resize_down.visible &&
            resize_down.used_gpu &&
            resize_up.visible &&
            resize_up.used_gpu &&
            after_resize.bitmap_creates ==
                before_resize.bitmap_creates &&
            after_resize.uploaded_bytes ==
                before_resize.uploaded_bytes &&
            bridge.cached_bitmap_count() == 1U,
        "downsize and 4K restore retain the accepted cover without reupload");

    const auto loss_recovery = present(
        covers.back().get(),
        static_cast<std::uint64_t>(cover_count),
        width_4k,
        height_4k,
        true,
        true);
    domain_retry_samples_ms.push_back(
        loss_recovery.preparation_ms +
        loss_recovery.presentation_ms);
    expect(
        loss_recovery.visible &&
            loss_recovery.used_gpu &&
            loss_recovery.gpu_attempts == 2U &&
            domain_retry_attempts == 2U &&
            domain_retry_successes == 2U &&
            bridge.backend() !=
                samuel::fb2kui::GpuRenderBackend::unavailable &&
            bridge.cached_bitmap_count() == 1U,
        "a rejected EndDraw recreates the complete target and presents on the one bounded same-paint retry");

    bridge.fail_next_bitmap_creation_for_test();
    const auto exhausted_retry = present(
        covers[0U].get(),
        static_cast<std::uint64_t>(cover_count + 1U),
        width_4k,
        height_4k,
        true,
        false,
        true);
    domain_retry_samples_ms.push_back(
        exhausted_retry.preparation_ms +
        exhausted_retry.presentation_ms);
    recovery_samples_ms.push_back(
        exhausted_retry.preparation_ms +
        exhausted_retry.presentation_ms +
        exhausted_retry.fallback_ms);
    expect(
        exhausted_retry.visible &&
            !exhausted_retry.used_gpu &&
            exhausted_retry.gpu_attempts == 2U &&
            fallback_presentations == 1U &&
            full_quality_fallback_presentations == 1U &&
            blank_frames == 0U &&
            domain_retry_attempts == 3U &&
            domain_retry_successes == 2U &&
            bridge.backend() ==
                samuel::fb2kui::GpuRenderBackend::unavailable &&
            bridge.cached_bitmap_count() == 0U,
        "an exhausted same-paint retry presents the complete full-quality CPU frame without a blank");

    const auto before_device_followup =
        bridge.upload_statistics();
    const auto device_recovery = present(
        covers.back().get(),
        static_cast<std::uint64_t>(cover_count),
        width_4k,
        height_4k,
        true);
    recovery_samples_ms.push_back(
        device_recovery.preparation_ms +
        device_recovery.presentation_ms);
    const auto final_uploads = bridge.upload_statistics();
    const std::size_t post_initial_missed_4k_frames =
        missed_4k_frames >= initialization_missed_4k_frames
            ? missed_4k_frames - initialization_missed_4k_frames
            : missed_4k_frames;
    const std::size_t quality_downgrades =
        fallback_presentations -
        std::min(
            fallback_presentations,
            full_quality_fallback_presentations);
    expect(
        device_recovery.visible &&
            device_recovery.used_gpu &&
            device_recovery.gpu_attempts == 1U &&
            logical_presentations == 12U &&
            gpu_attempts == 15U &&
            maximum_gpu_attempts == 2U &&
            gpu_attempts ==
                logical_presentations + domain_retry_attempts &&
            gpu_presentations == 11U &&
            fallback_presentations == 1U &&
            full_quality_fallback_presentations ==
                fallback_presentations &&
            quality_downgrades == 0U &&
            blank_frames == 0U &&
            domain_retry_attempts == 3U &&
            domain_retry_successes == 2U &&
            timed_4k_frames == 11U &&
            final_uploads.bitmap_creates == 7U &&
            final_uploads.bitmap_updates == 0U &&
            final_uploads.uploaded_bytes ==
                cover_bytes * 7U &&
            final_uploads.bitmap_creates ==
                before_device_followup.bitmap_creates + 1U &&
            final_uploads.uploaded_bytes ==
                before_device_followup.uploaded_bytes +
                    cover_bytes &&
            bridge.cached_bitmap_count() == 1U,
        "cold upload, resize, upload failure, and device loss preserve every full-quality logical presentation");
    const auto profile_failures = failures - failures_before;
    std::cout
        << "gpu_recovery_profile=cold-artwork-4k"
        << " assertions=" << assertions - assertions_before
        << " cover_edge=" << cover_edge
        << " cold_samples=" << cold_samples
        << " logical_presentations="
        << logical_presentations
        << " gpu_attempts=" << gpu_attempts
        << " maximum_gpu_attempts="
        << maximum_gpu_attempts
        << " retained_presentations="
        << retained_presentations
        << " gpu_presentations=" << gpu_presentations
        << " fallback_presentations="
        << fallback_presentations
        << " full_quality_fallback_presentations="
        << full_quality_fallback_presentations
        << " blank_frames=" << blank_frames
        << " domain_retry_attempts="
        << domain_retry_attempts
        << " domain_retry_successes="
        << domain_retry_successes
        << " quality_downgrades=" << quality_downgrades
        << " peak_gpu_bitmap_bytes="
        << peak_gpu_bitmap_bytes
        << " frame_budget_hz=120"
        << " timed_4k_frames=" << timed_4k_frames
        << " missed_4k_frames=" << missed_4k_frames
        << " initialization_missed_4k_frames="
        << initialization_missed_4k_frames
        << " post_initial_missed_4k_frames="
        << post_initial_missed_4k_frames
        << " cold_prepare_p50_ms="
        << percentile(cold_preparation_ms, 0.50)
        << " cold_prepare_p95_ms="
        << percentile(cold_preparation_ms, 0.95)
        << " cold_prepare_p99_ms="
        << percentile(cold_preparation_ms, 0.99)
        << " cold_present_p50_ms="
        << percentile(cold_presentation_ms, 0.50)
        << " cold_present_p95_ms="
        << percentile(cold_presentation_ms, 0.95)
        << " cold_present_p99_ms="
        << percentile(cold_presentation_ms, 0.99)
        << " domain_retry_p99_ms="
        << percentile(domain_retry_samples_ms, 0.99)
        << " recovery_p99_ms="
        << percentile(recovery_samples_ms, 0.99)
        << " fallback_presentation_ms="
        << exhausted_retry.fallback_ms
        << " backend=" << backend_name(bridge.backend())
        << " status="
        << (profile_failures == 0U ? "pass" : "fail")
        << '\n';
    bridge.discard();
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    std::wstring_view requested_profile;
    if (argc != 1) {
        if (argc != 3 ||
            std::wstring_view(argv[1]) !=
                L"--performance-profile") {
            std::cerr
                << "usage: gpu_render_bridge_tests "
                   "[--performance-profile "
                   "maximum-realistic|lightweight-static|human-burst]\n";
            return 2;
        }
        requested_profile = argv[2];
        if (requested_profile != L"maximum-realistic" &&
            requested_profile != L"lightweight-static" &&
            requested_profile != L"human-burst") {
            std::cerr << "unknown performance profile\n";
            return 2;
        }
    }
    const auto should_run_profile =
        [requested_profile](std::wstring_view name) noexcept {
            return requested_profile.empty() ||
                   requested_profile == name;
        };

    {
        samuel::fb2kui::GpuFrameWorkingSet working_set;
        bool first_seven_4k_surfaces_fit = true;
        for (std::size_t index = 0U; index < 7U; ++index) {
            first_seven_4k_surfaces_fit =
                first_seven_4k_surfaces_fit &&
                working_set.try_include(4096U, 2160U);
        }
        expect(
            first_seven_4k_surfaces_fit,
            "seven unique 4K sources fit the aggregate frame budget");
        const auto admitted_bytes = working_set.bitmap_bytes();
        expect(
            !working_set.try_include(4096U, 2160U),
            "an aggregate 4K working set over 256 MiB is rejected");
        expect(
            working_set.bitmap_count() == 7U &&
                working_set.bitmap_bytes() == admitted_bytes,
            "failed aggregate admission leaves the guard unchanged");
        working_set.reset();
        expect(
            working_set.bitmap_count() == 0U &&
                working_set.bitmap_bytes() == 0U,
            "frame working-set accounting resets deterministically");
    }

    Gdiplus::GdiplusStartupInput startup_input;
    ULONG_PTR token = 0U;
    const bool gdiplus_ready =
        Gdiplus::GdiplusStartup(
            &token, &startup_input, nullptr) == Gdiplus::Ok;
    expect(gdiplus_ready, "GDI+ starts for the Direct2D upload smoke");
    if (!gdiplus_ready) {
        return 1;
    }

    HWND window = CreateWindowExW(
        0,
        L"STATIC",
        L"Library Visualizer GPU bridge smoke",
        WS_POPUP,
        0,
        0,
        320,
        180,
        nullptr,
        nullptr,
        GetModuleHandleW(nullptr),
        nullptr);
    expect(window != nullptr, "bounded hidden HWND is created");

    if (window) {
        {
            samuel::fb2kui::GpuRenderBridge recovery_bridge;
            expect(
                recovery_bridge.initialize(window),
                "recovery bridge initializes for fallback probing");
            Gdiplus::Bitmap recovery_bitmap(
                16, 16, PixelFormat32bppPARGB);
            {
                Gdiplus::Graphics graphics(&recovery_bitmap);
                graphics.Clear(Gdiplus::Color(255, 8, 24, 48));
            }
            recovery_bridge.
                fail_next_hardware_target_creation_for_test();
            expect(
                recovery_bridge.prepare_frame_resources(320U, 180U) &&
                    recovery_bridge.backend() ==
                        samuel::fb2kui::GpuRenderBackend::
                            software_fallback &&
                    recovery_bridge.prepare_bitmap(
                        &recovery_bitmap, 1U),
                "transient hardware failure establishes a coherent software target");
            auto* const software_target = recovery_bridge.target();
            const auto attempts_before_failed_probe =
                recovery_bridge.
                    hardware_target_attempt_count_for_test();
            recovery_bridge.force_hardware_retry_due_for_test();
            recovery_bridge.
                fail_next_hardware_target_creation_for_test();
            expect(
                recovery_bridge.prepare_frame_resources(320U, 180U) &&
                    recovery_bridge.target() == software_target &&
                    recovery_bridge.cached_bitmap_count() == 1U,
                "failed hardware re-probe retains the complete software target domain");
            expect(
                recovery_bridge.
                    hardware_target_attempt_count_for_test() ==
                    attempts_before_failed_probe + 1U,
                "due fallback target performs exactly one hardware re-probe");
            const auto attempts_before_recovery_probe =
                recovery_bridge.
                    hardware_target_attempt_count_for_test();
            recovery_bridge.force_hardware_retry_due_for_test();
            expect(
                recovery_bridge.prepare_frame_resources(320U, 180U) &&
                    recovery_bridge.
                        hardware_target_attempt_count_for_test() ==
                        attempts_before_recovery_probe + 1U &&
                    recovery_bridge.has_device_resources_for_test(),
                "later due retry probes hardware while retaining a usable target");
            if (recovery_bridge.backend() ==
                samuel::fb2kui::GpuRenderBackend::hardware) {
                expect(
                    recovery_bridge.cached_bitmap_count() == 0U &&
                        recovery_bridge.target() != software_target,
                    "successful hardware promotion starts a fresh target resource domain");
            } else {
                expect(
                    recovery_bridge.cached_bitmap_count() == 1U &&
                        recovery_bridge.target() == software_target,
                    "unsupported hardware leaves the software target coherent");
            }
            recovery_bridge.discard();
        }

        samuel::fb2kui::GpuRenderBridge bridge;
        expect(
            bridge.initialize(window),
            "Direct2D factory initializes for the HWND");

        const D2D1_RECT_F partial_dirty =
            D2D1::RectF(12.0F, 10.0F, 88.0F, 72.0F);
        const auto lifecycle_clear =
            D2D1::ColorF(D2D1::ColorF::Black);
        const auto present_lifecycle_frame =
            [&bridge, &partial_dirty, lifecycle_clear](
                UINT width,
                UINT height) noexcept {
                return bridge.begin_frame(
                           width,
                           height,
                           lifecycle_clear,
                           &partial_dirty) &&
                       bridge.end_frame();
            };
        expect(
            bridge.prepare_frame_resources(320U, 180U) &&
                bridge.prepared_frame_requires_full_redraw(
                    &partial_dirty),
            "initial target requests a complete scene for a partial invalidation");
        expect(
            present_lifecycle_frame(320U, 180U),
            "initial target presents its complete coherent frame");
        expect(
            bridge.prepare_frame_resources(320U, 180U) &&
                !bridge.prepared_frame_requires_full_redraw(
                    &partial_dirty),
            "stable same-size target preserves a partial invalidation");
        expect(
            present_lifecycle_frame(320U, 180U),
            "stable target presents its partial frame");
        expect(
            bridge.prepare_frame_resources(360U, 200U) &&
                bridge.prepared_frame_requires_full_redraw(
                    &partial_dirty),
            "resized target requests a complete scene for a partial invalidation");
        expect(
            present_lifecycle_frame(360U, 200U),
            "resized target presents its complete coherent frame");
        bridge.discard_device_resources();
        expect(
            bridge.prepare_frame_resources(360U, 200U) &&
                bridge.prepared_frame_requires_full_redraw(
                    &partial_dirty),
            "device-recreated target requests a complete scene for a partial invalidation");
        expect(
            present_lifecycle_frame(360U, 200U),
            "device-recreated target presents its complete coherent frame");

        samuel::fb2kui::GpuSceneResources scene_resources;
        expect(
            bridge.prepare_frame_resources(320U, 180U) &&
                scene_resources.prepare_target(
                    bridge.target(),
                    bridge.target_generation()),
            "native scene target resources preflight before BeginDraw");
        {
            constexpr float text_size = 16.0F;
            constexpr int measurement_extent = 1048576;
            const auto formats_before =
                scene_resources.cached_text_format_count();
            const auto creates_before =
                scene_resources.statistics().text_format_creates;
            expect(
                scene_resources.measure_text_width(
                    L"", text_size) == 0 &&
                    scene_resources.cached_text_format_count() ==
                        formats_before &&
                    scene_resources.statistics().text_format_creates ==
                        creates_before,
                "empty DirectWrite measurement is zero without cache admission");
            expect(
                scene_resources.measure_text_width(
                    L"Library",
                    std::numeric_limits<float>::quiet_NaN()) == 0 &&
                    scene_resources.measure_text_width(
                        L"Library",
                        std::numeric_limits<float>::infinity()) == 0 &&
                    scene_resources.measure_text_width(
                        L"Library",
                        -std::numeric_limits<float>::infinity()) == 0 &&
                    scene_resources.cached_text_format_count() ==
                        formats_before &&
                    scene_resources.statistics().text_format_creates ==
                        creates_before,
                "non-finite DirectWrite sizes fail closed without cache admission");

            const auto latin_width =
                scene_resources.measure_text_width(
                    L"Library", text_size);
            const auto longer_latin_width =
                scene_resources.measure_text_width(
                    L"Library Visualizer", text_size);
            const auto complex_width =
                scene_resources.measure_text_width(
                    L"\x65E5\x672C\x8A9E "
                    L"\xD83C\xDFB5 "
                    L"e\x0301 "
                    L"\xD83D\xDC69\x200D\xD83D\xDCBB",
                    text_size);
            expect(
                latin_width > 0 &&
                    longer_latin_width > latin_width &&
                    longer_latin_width <= measurement_extent,
                "Latin DirectWrite measurement is positive and longer text is wider");
            expect(
                complex_width > 0 &&
                    complex_width <= measurement_extent,
                "Unicode emoji and combining sequences produce a bounded positive width");
            expect(
                scene_resources.cached_text_format_count() ==
                        formats_before + 1U &&
                    scene_resources.statistics().text_format_creates ==
                        creates_before + 1U,
                "same-size DirectWrite measurements share one production text format");

            const auto cached_after_warm =
                scene_resources.cached_text_format_count();
            const auto creates_after_warm =
                scene_resources.statistics().text_format_creates;
            bool repeated_width_stable = true;
            for (std::size_t index = 0U; index < 256U; ++index) {
                repeated_width_stable =
                    scene_resources.measure_text_width(
                        L"Library Visualizer", text_size) ==
                        longer_latin_width &&
                    repeated_width_stable;
            }
            expect(
                repeated_width_stable &&
                    scene_resources.cached_text_format_count() ==
                        cached_after_warm &&
                    scene_resources.statistics().text_format_creates ==
                        creates_after_warm &&
                    cached_after_warm <=
                        samuel::fb2kui::GpuSceneResources::
                            max_text_formats,
                "repeated DirectWrite measurement is stable and allocation-bounded by the format cache");

            const auto high_dpi_width =
                scene_resources.measure_text_width(L"M", 4096.0F);
            const auto hostile_large_width =
                scene_resources.measure_text_width(
                    L"M", std::numeric_limits<float>::max());
            const auto hostile_small_width =
                scene_resources.measure_text_width(
                    L"M", std::numeric_limits<float>::lowest());
            expect(
                high_dpi_width > 0 &&
                    high_dpi_width <= measurement_extent &&
                    hostile_large_width == high_dpi_width &&
                    hostile_small_width >= 0 &&
                    hostile_small_width <= measurement_extent &&
                    scene_resources.cached_text_format_count() <=
                        samuel::fb2kui::GpuSceneResources::
                            max_text_formats,
                "finite hostile and extreme-DPI sizes clamp to bounded measurements");
        }
        bool format_lru_ready = true;
        for (std::size_t index = 0U; index < 40U; ++index) {
            format_lru_ready =
                scene_resources.prepare_text(
                    8.0F + static_cast<float>(index),
                    samuel::fb2kui::GpuTextAlignment::leading) &&
                format_lru_ready;
        }
        expect(
            format_lru_ready &&
                scene_resources.cached_text_format_count() ==
                    samuel::fb2kui::GpuSceneResources::
                        max_text_formats,
            "DirectWrite format LRU remains bounded across hostile DPI/size churn");
        expect(
            scene_resources.prepare_text(
                13.0F,
                samuel::fb2kui::GpuTextAlignment::leading) &&
                scene_resources.prepare_text(
                    12.0F,
                    samuel::fb2kui::GpuTextAlignment::trailing) &&
                bridge.begin_frame(
                    320U,
                    180U,
                    D2D1::ColorF(D2D1::ColorF::Black)) &&
                scene_resources.draw_text(
                    L"Library",
                    D2D1::RectF(
                        8.0F, 8.0F, 180.0F, 32.0F),
                    13.0F,
                    samuel::fb2kui::GpuTextAlignment::leading,
                    D2D1::ColorF(D2D1::ColorF::White)) &&
                scene_resources.draw_text(
                    L"250000",
                    D2D1::RectF(
                        180.0F, 8.0F, 312.0F, 32.0F),
                    12.0F,
                    samuel::fb2kui::GpuTextAlignment::trailing,
                    D2D1::ColorF(D2D1::ColorF::White)) &&
                bridge.end_frame(),
            "preflighted DirectWrite formats draw without open-frame resource creation");
        const auto scene_before_recreate =
            scene_resources.statistics();
        const auto generation_before_recreate =
            bridge.target_generation();
        bridge.discard_device_resources();
        expect(
            bridge.prepare_frame_resources(320U, 180U) &&
                bridge.target_generation() !=
                    generation_before_recreate &&
                scene_resources.prepare_target(
                    bridge.target(),
                    bridge.target_generation()) &&
                scene_resources.statistics().
                        target_resource_creates ==
                    scene_before_recreate.
                            target_resource_creates +
                        1U,
            "target generation recreates the native brush after complete device loss");
        scene_resources.discard();

        Gdiplus::Bitmap mutable_layer(
            64, 64, PixelFormat32bppPARGB);
        {
            Gdiplus::Graphics graphics(&mutable_layer);
            graphics.Clear(Gdiplus::Color(255, 18, 36, 72));
        }
        const D2D1_RECT_F panel =
            D2D1::RectF(0.0F, 0.0F, 320.0F, 180.0F);
        expect(
            bridge.prepare_frame_resources(320U, 180U),
            "first frame target resources are prepared before BeginDraw");
        expect(
            bridge.prepare_bitmap(&mutable_layer, 1U),
            "first stable upload completes before BeginDraw");
        const auto prepared_first = bridge.upload_statistics();
        expect(
            bridge.begin_frame(
                320,
                180,
                D2D1::ColorF(D2D1::ColorF::Black)),
            "hardware-first Direct2D frame begins");
        expect(
            bridge.draw_bitmap(
                &mutable_layer, 1U, panel),
            "prepared stable layer draws");
        expect(
            bridge.upload_statistics().uploaded_bytes ==
                    prepared_first.uploaded_bytes &&
                bridge.upload_statistics().bitmap_creates ==
                    prepared_first.bitmap_creates,
            "draw performs no upload after BeginDraw");
        expect(bridge.end_frame(), "first frame presents");
        auto* const retained_target = bridge.target();
        expect(
            bridge.backend() !=
                samuel::fb2kui::GpuRenderBackend::unavailable,
            "hardware target or explicit software fallback is active");
        const auto first = bridge.upload_statistics();
        expect(
            first.bitmap_creates == 1U &&
                first.bitmap_updates == 0U,
            "first stable layer creates one GPU bitmap");
        expect(
            bridge.cached_bitmap_count() == 1U,
            "one stable identity occupies the bounded cache");

        {
            Gdiplus::Graphics graphics(&mutable_layer);
            graphics.SetCompositingMode(
                Gdiplus::CompositingModeSourceCopy);
            Gdiplus::SolidBrush changed(
                Gdiplus::Color(255, 220, 64, 96));
            graphics.FillRectangle(
                &changed, Gdiplus::Rect(4, 5, 8, 7));
        }
        const D2D1_RECT_U changed_pixels =
            D2D1::RectU(4U, 5U, 12U, 12U);
        const D2D1_RECT_F dirty_pixels =
            D2D1::RectF(20.0F, 20.0F, 80.0F, 80.0F);
        expect(
            bridge.prepare_frame_resources(320U, 180U),
            "updated frame resources are prepared");
        expect(
            bridge.prepare_bitmap(
                &mutable_layer, 2U, &changed_pixels),
            "dirty mutable pixels upload before BeginDraw");
        expect(
            bridge.begin_frame(
                320,
                180,
                D2D1::ColorF(D2D1::ColorF::Black),
                &dirty_pixels),
            "dirty-clipped frame begins");
        expect(
            bridge.draw_bitmap_region(
                &mutable_layer,
                2U,
                D2D1::RectF(0.0F, 0.0F, 64.0F, 64.0F),
                panel,
                &changed_pixels),
            "changed revision updates and draws the retained layer");
        expect(bridge.end_frame(), "updated frame presents");
        expect(
            bridge.target() == retained_target,
            "successive dirty draw retains the same HWND target contents");
        const auto updated = bridge.upload_statistics();
        expect(
            bridge.cached_bitmap_count() == 1U &&
                updated.bitmap_creates == 1U &&
                updated.bitmap_updates == 1U,
            "same-size mutable revision uses CopyFromMemory in place");
        expect(
            updated.uploaded_bytes - first.uploaded_bytes ==
                8U * 7U * 4U,
            "partial mutable update uploads only its dirty pixels");

        expect(
            bridge.prepare_frame_resources(320U, 180U),
            "reuse frame resources are prepared");
        expect(
            bridge.prepare_bitmap(&mutable_layer, 2U),
            "unchanged revision is admitted from cache");
        expect(
            bridge.prepare_bitmap(&mutable_layer, 2U),
            "duplicate frame identity is admitted only once");
        expect(
            bridge.prepared_bitmap_count() == 1U &&
                bridge.prepared_bitmap_bytes() ==
                    64U * 64U * 4U,
            "duplicate identity does not inflate unique working-set bytes");
        expect(
            bridge.begin_frame(
                320,
                180,
                D2D1::ColorF(D2D1::ColorF::Black)),
            "cache-reuse frame begins");
        expect(
            bridge.draw_bitmap(
                &mutable_layer, 2U, panel),
            "unchanged revision reuses the resident bitmap");
        expect(bridge.end_frame(), "cache-reuse frame presents");
        expect(
            bridge.upload_statistics().cache_hits >
                updated.cache_hits,
            "unchanged revision records a cache hit");

        Gdiplus::Bitmap immutable_frame(
            32, 48, PixelFormat32bppPARGB);
        {
            Gdiplus::Graphics graphics(&immutable_frame);
            graphics.Clear(Gdiplus::Color(255, 32, 160, 196));
        }
        expect(
            bridge.prepare_frame_resources(320U, 180U),
            "media frame resources are prepared");
        expect(
            bridge.prepare_bitmap(&immutable_frame, 1U),
            "immutable media uploads before BeginDraw");
        expect(
            bridge.begin_frame(
                320,
                180,
                D2D1::ColorF(D2D1::ColorF::Black)),
            "immutable-media frame begins");
        expect(
            bridge.draw_bitmap_aspect_fill(
                &immutable_frame, 1U, panel),
            "prepared media scales on Direct2D");
        expect(bridge.end_frame(), "immutable-media frame presents");
        expect(
            bridge.cached_bitmap_count() == 2U,
            "stable layer and current media identity are bounded residents");
        bridge.discard_bitmap(&immutable_frame);
        expect(
            bridge.cached_bitmap_count() == 1U,
            "retiring media evicts only that frame identity");
        bridge.discard_bitmap(&mutable_layer);
        expect(
            bridge.cached_bitmap_count() == 0U &&
                bridge.cached_bitmap_bytes() == 0U,
            "retiring the stable layer drains the GPU bitmap cache");

        expect(
            bridge.prepare_frame_resources(320U, 180U),
            "empty-resource frame preparation succeeds");
        expect(
            bridge.begin_frame(
                320U,
                180U,
                D2D1::ColorF(D2D1::ColorF::Black)),
            "empty-resource frame begins");
        expect(
            !bridge.draw_bitmap(&mutable_layer, 2U, panel),
            "an unprepared bitmap cannot upload inside BeginDraw");
        expect(
            !bridge.end_frame(false),
            "a logically incomplete frame is rejected instead of becoming the retained GPU incumbent");
        expect(
            bridge.backend() ==
                    samuel::fb2kui::GpuRenderBackend::unavailable &&
                !bridge.has_device_resources_for_test(),
            "logical frame rejection discards the complete target domain");

        const D2D1_RECT_F logical_failure_partial =
            D2D1::RectF(12.0F, 10.0F, 88.0F, 72.0F);
        expect(
            bridge.prepare_frame_resources(320U, 180U) &&
                bridge.prepared_frame_requires_full_redraw(
                    &logical_failure_partial),
            "logical failure recreates a complete target before any later partial paint");
        expect(
            bridge.prepare_bitmap(&mutable_layer, 3U),
            "failure-test bitmap is prepared");
        expect(
            bridge.begin_frame(
                320U,
                180U,
                D2D1::ColorF(D2D1::ColorF::Black)),
            "failure-test frame begins");
        expect(
            bridge.draw_bitmap(&mutable_layer, 3U, panel),
            "failure-test prepared bitmap draws");
        (void)bridge.target()->EndDraw();
        expect(
            !bridge.end_frame(),
            "every failed EndDraw rejects the frame");
        expect(
            bridge.backend() ==
                    samuel::fb2kui::GpuRenderBackend::unavailable &&
                bridge.cached_bitmap_count() == 0U,
            "every failed EndDraw discards the complete target domain");

        expect(
            bridge.prepare_frame_resources(320U, 180U) &&
                bridge.prepare_bitmap(&mutable_layer, 4U) &&
                bridge.begin_frame(
                    320U,
                    180U,
                    D2D1::ColorF(D2D1::ColorF::Black)) &&
                bridge.draw_bitmap(&mutable_layer, 4U, panel) &&
                bridge.end_frame(),
            "bridge recreates coherently after arbitrary EndDraw failure");

        Gdiplus::Bitmap creation_failure_bitmap(
            24, 24, PixelFormat32bppPARGB);
        bridge.fail_next_bitmap_creation_for_test();
        expect(
            bridge.prepare_frame_resources(320U, 180U) &&
                !bridge.prepare_bitmap(
                    &creation_failure_bitmap, 1U),
            "injected CreateBitmap failure rejects pre-frame preparation");
        expect(
            !bridge.has_device_resources_for_test() &&
                bridge.cached_bitmap_count() == 0U,
            "CreateBitmap failure discards the complete target resource domain");

        expect(
            bridge.prepare_frame_resources(320U, 180U) &&
                bridge.prepare_bitmap(&mutable_layer, 5U),
            "target and bitmap recreate after CreateBitmap failure");
        bridge.fail_next_bitmap_upload_for_test();
        expect(
            bridge.prepare_frame_resources(320U, 180U) &&
                !bridge.prepare_bitmap(&mutable_layer, 6U),
            "injected CopyFromMemory failure rejects the update");
        expect(
            !bridge.has_device_resources_for_test() &&
                bridge.cached_bitmap_count() == 0U,
            "CopyFromMemory failure discards every target-owned resource");
        expect(
            bridge.prepare_frame_resources(320U, 180U) &&
                bridge.prepare_bitmap(&mutable_layer, 6U),
            "bridge recovers coherently after upload-domain failure");
        std::cout
            << "gpu_render_backend="
            << backend_name(bridge.backend()) << '\n';
        bridge.discard();
        run_full_capacity_lookup_and_churn_checks(window);
        run_cold_artwork_recovery_profile(window);
        if (should_run_profile(L"maximum-realistic")) {
            run_maximum_realistic_profile(window);
        }
        if (should_run_profile(L"lightweight-static")) {
            run_lightweight_static_profile(window);
        }
        if (should_run_profile(L"human-burst")) {
            run_human_burst_profile(window);
        }
        DestroyWindow(window);
    }

    Gdiplus::GdiplusShutdown(token);
    if (failures != 0U) {
        std::cerr << failures << " of " << assertions
                  << " GPU bridge checks failed\n";
        return 1;
    }
    std::cout << "passed " << assertions
              << " GPU bridge smoke/reuse checks\n";
    return 0;
}
