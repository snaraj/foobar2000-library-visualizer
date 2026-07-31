// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#include "../src/shared/gpu_render_bridge.h"
#include "../src/shared/gpu_scene_resources.h"
#include "../src/shared/artwork_cache_policy.h"
#include "../src/shared/library_artwork_size_policy.h"
#include "../src/shared/library_interaction_performance_policy.h"
#include "../src/shared/library_layout_policy.h"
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
    constexpr UINT media_width = 1920U;
    constexpr UINT media_height = 1080U;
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
    const auto visible_rows =
        layout_policy::visible_row_capacity(layout);
    const auto virtual_window = virtualization_policy::calculate(
        max_library_albums,
        max_library_albums / 2U,
        visible_rows,
        64U);
    const auto mosaic_metrics = artwork_size_policy::stage_metrics(
        RenderMode::mosaic_wall,
        static_cast<double>(layout.artwork.width),
        static_cast<double>(layout.artwork.height),
        static_cast<double>(dpi_percent) / 100.0);
    const auto mosaic_policy =
        render_mode_state::policy(RenderMode::mosaic_wall);
    const auto visible_covers = std::min(
        mosaic_policy.maximum_visible_covers,
        mosaic_metrics.columns * mosaic_metrics.rows);
    const auto cover_edge = static_cast<UINT>(std::max(
        1.0,
        std::ceil(mosaic_metrics.cover_extent_px)));

    expect(
        layout_policy::validate(layout) && visible_rows > 0U,
        "maximum-realistic profile uses a valid production 4K layout");
    expect(
        virtual_window.visible_count() == visible_rows &&
            virtual_window.render_count() <= visible_rows + 128U &&
            virtual_window.render_end <= max_library_albums,
        "250k-album profile keeps virtual-row work independent of library size");
    expect(
        visible_covers > 0U &&
            visible_covers <=
                mosaic_policy.maximum_visible_covers &&
            cover_edge <=
                samuel::fb2kui::artwork_cache_policy::
                    maximum_pixel_extent,
        "4K Mosaic work remains inside production cover and decode bounds");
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
    expect(
        cpu_surfaces_ready &&
            covers.size() == visible_covers,
        "maximum-realistic resident media/cover fixtures allocate coherently");

    const auto cover_bytes =
        static_cast<std::uint64_t>(cover_edge) *
        cover_edge * 4U * visible_covers;
    const auto expected_upload_bytes =
        static_cast<std::uint64_t>(media_width) *
            media_height * 4U +
        cover_bytes;
    const auto stage = D2D1::RectF(
        static_cast<float>(layout.artwork.x),
        static_cast<float>(layout.artwork.y),
        static_cast<float>(
            layout.artwork.x + layout.artwork.width),
        static_cast<float>(
            layout.artwork.y + layout.artwork.height));
    const float scale =
        static_cast<float>(dpi_percent) / 100.0F;
    const auto columns =
        std::max<std::size_t>(1U, mosaic_metrics.columns);
    const float gap = 6.0F * scale;
    const float mosaic_left =
        stage.left + 10.0F * scale;
    const float mosaic_top =
        stage.top + 8.0F * scale;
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
    const auto row_count = std::min<std::size_t>(
        visible_rows,
        static_cast<std::size_t>(
            std::max(
                0.0F,
                std::floor(
                    (rows_rect.bottom - rows_rect.top) /
                    std::max(1.0F, row_height)))));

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
        const auto preparation_begin =
            std::chrono::steady_clock::now();
        bool frame_ready =
            all_frames_present &&
            bridge.prepare_frame_resources(
                client_width, client_height) &&
            bridge.prepare_bitmap(&media_frame, 1U);
        for (std::size_t index = 0U;
             index < covers.size() && frame_ready;
             ++index) {
            frame_ready = bridge.prepare_bitmap(
                covers[index].get(),
                static_cast<std::uint64_t>(index + 1U));
        }
        frame_ready =
            frame_ready &&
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
                    &media_frame, 1U, stage);
            frame_presented &=
                scene.fill_rectangle(
                    stage,
                    D2D1::ColorF(
                        0.04F, 0.06F, 0.10F, 0.38F));
            frame_presented &=
                scene.fill_ellipse(
                    D2D1::Ellipse(
                        D2D1::Point2F(
                            stage.left +
                                (stage.right - stage.left) *
                                    0.30F,
                            stage.top +
                                (stage.bottom - stage.top) *
                                    0.18F),
                        (stage.right - stage.left) * 0.34F,
                        (stage.bottom - stage.top) * 0.30F),
                    D2D1::ColorF(
                        0.34F, 0.46F, 0.72F, 0.16F));
            for (int line = 1; line <= 9; ++line) {
                const float fraction =
                    static_cast<float>(line) / 10.0F;
                const float y =
                    stage.top +
                    (stage.bottom - stage.top) * fraction;
                frame_presented &=
                    scene.draw_line(
                        D2D1::Point2F(stage.left, y),
                        D2D1::Point2F(
                            stage.right,
                            y -
                                (stage.bottom - stage.top) *
                                    0.055F),
                        D2D1::ColorF(
                            0.48F, 0.58F, 0.78F, 0.04F));
            }
            const auto selected =
                (frame * 7U) % max_library_albums;
            for (std::size_t index = 0U;
                 index < covers.size();
                 ++index) {
                const auto column = index % columns;
                const auto row = index / columns;
                const float left =
                    mosaic_left +
                    static_cast<float>(column) *
                        (static_cast<float>(cover_edge) + gap);
                const float top =
                    mosaic_top +
                    static_cast<float>(row) *
                        (static_cast<float>(cover_edge) + gap);
                frame_presented &=
                    bridge.draw_bitmap(
                        covers[index].get(),
                        static_cast<std::uint64_t>(index + 1U),
                        D2D1::RectF(
                            left,
                            top,
                            left + cover_edge,
                            top + cover_edge),
                        index ==
                                selected % covers.size()
                            ? 1.0F
                            : 0.72F);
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
                    L"rapid navigation search",
                    D2D1::RectF(
                        toolbar.left + 32.0F * scale,
                        toolbar.top,
                        toolbar.right - 16.0F * scale,
                        toolbar.bottom),
                    13.0F * scale,
                    samuel::fb2kui::GpuTextAlignment::leading,
                    D2D1::ColorF(
                        0.88F, 0.90F, 0.94F, 1.0F));

            const auto first_visible =
                (frame * 19U) %
                std::max<std::size_t>(
                    1U, max_library_albums - row_count);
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
                    top + row_height);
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
                visible_covers + 1U,
        "resident media and covers remain bounded after presentation");
    expect(
        final_uploads.bitmap_creates ==
                visible_covers + 1U &&
            final_uploads.bitmap_updates == 0U &&
            final_uploads.uploaded_bytes ==
                expected_upload_bytes,
        "4K maximum profile uploads only media and individual covers once");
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
        "after warmup navigation and scrolling create no target/text resources and upload zero bytes");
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
        << " visible_rows=" << visible_rows
        << " rendered_rows=" << virtual_window.render_count()
        << " visible_covers=" << visible_covers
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

        samuel::fb2kui::GpuSceneResources scene_resources;
        expect(
            bridge.prepare_frame_resources(320U, 180U) &&
                scene_resources.prepare_target(
                    bridge.target(),
                    bridge.target_generation()),
            "native scene target resources preflight before BeginDraw");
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
            bridge.end_frame(),
            "frame with rejected unprepared draw still presents");

        expect(
            bridge.prepare_frame_resources(320U, 180U),
            "failure-test frame resources are prepared");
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
