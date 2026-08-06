// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#include "../src/shared/album_art_backdrop_policy.h"
#include "../src/shared/artwork_cache_policy.h"
#include "../src/shared/gpu_render_bridge.h"
#include "../src/shared/library_configuration.h"
#include "../src/shared/library_interaction_performance_policy.h"
#include "../src/shared/library_layout_policy.h"
#include "../src/shared/library_mosaic_policy.h"
#include "../src/shared/library_types.h"
#include "../src/shared/virtualization_policy.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <memory>
#include <numeric>
#include <string_view>
#include <vector>

namespace {

namespace lv = samuel::library_visualizer;
namespace cache = samuel::fb2kui::artwork_cache_policy;
namespace interaction = lv::interaction_performance_policy;

constexpr UINT kWidth = 3840U;
constexpr UINT kHeight = 2160U;
constexpr int kDpiPercent = 200;
constexpr std::size_t kOwnerCeiling = 8U;
constexpr std::size_t kMeasuredFrames = 12U;
constexpr std::size_t kBurstInputs = 100U;
constexpr double kFrameBudgetMs = 1000.0 / 120.0;
constexpr std::array<std::size_t, 3U> kSweepOwners{2U, 4U, 8U};

std::size_t assertions = 0U;
std::size_t failures = 0U;

void expect(bool condition, std::string_view message) {
    ++assertions;
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}

double p95(std::vector<double> values) {
    if (values.empty()) {
        return 0.0;
    }
    std::sort(values.begin(), values.end());
    const double position = 0.95 *
                            static_cast<double>(values.size() - 1U);
    const auto lower = static_cast<std::size_t>(std::floor(position));
    const auto upper = static_cast<std::size_t>(std::ceil(position));
    return values[lower] +
           (values[upper] - values[lower]) *
               (position - static_cast<double>(lower));
}

std::uint64_t bitmap_bytes(UINT width, UINT height) noexcept {
    return static_cast<std::uint64_t>(width) * height * 4U;
}

std::unique_ptr<Gdiplus::Bitmap> make_bitmap(
    UINT width,
    UINT height,
    std::size_t seed) {
    try {
        auto value = std::make_unique<Gdiplus::Bitmap>(
            static_cast<INT>(width),
            static_cast<INT>(height),
            PixelFormat32bppPARGB);
        Gdiplus::Graphics graphics(value.get());
        const auto color = Gdiplus::Color(
            255,
            static_cast<BYTE>(36U + seed % 180U),
            static_cast<BYTE>(48U + seed * 3U % 168U),
            static_cast<BYTE>(64U + seed * 5U % 152U));
        if (value->GetLastStatus() != Gdiplus::Ok ||
            graphics.GetLastStatus() != Gdiplus::Ok ||
            graphics.Clear(color) != Gdiplus::Ok) {
            return {};
        }
        return value;
    } catch (...) {
        return {};
    }
}

std::uint64_t revision(
    std::size_t owner,
    std::uint8_t render_class) noexcept {
    return (static_cast<std::uint64_t>(owner) + 1U) *
                0x9E3779B97F4A7C15ULL ^
            (static_cast<std::uint64_t>(render_class) + 1U) *
                0xBF58476D1CE4E5B9ULL;
}

struct Navigation final {
    std::size_t inputs = 0U;
    std::size_t frame_arms = 0U;
    std::size_t handoff_arms = 0U;
    std::size_t settled_rearms = 0U;
    std::size_t batches = 0U;
    bool valid = false;
};

Navigation navigation_burst() noexcept {
    interaction::EffectAccumulator frame;
    interaction::HandoffEffectAccumulator handoff;
    interaction::SettledEffectAccumulator settled;
    Navigation result;
    for (std::size_t input = 0U; input < kBurstInputs; ++input) {
        result.frame_arms +=
            frame.note(
                interaction::DeferredEffect::repaint_rows |
                    interaction::DeferredEffect::repaint_stage,
                input,
                input + 1U)
                ? 1U
                : 0U;
        result.handoff_arms +=
            handoff.note(
                interaction::DeferredEffect::publish_selection |
                interaction::DeferredEffect::request_selected_artwork)
                ? 1U
                : 0U;
        result.settled_rearms +=
            settled.note(
                interaction::DeferredEffect::refresh_palette |
                interaction::DeferredEffect::refresh_artwork_requests)
                ? 1U
                : 0U;
        ++result.inputs;
    }
    const auto frame_batch = frame.consume();
    const auto handoff_batch = handoff.consume();
    const auto settled_batch = settled.consume();
    result.batches =
        (frame_batch.empty() ? 0U : 1U) +
        (handoff_batch.empty() ? 0U : 1U) +
        (settled_batch.empty() ? 0U : 1U);
    result.valid =
        frame_batch.revision == kBurstInputs &&
        frame_batch.dirty_rows.begin == 0U &&
        frame_batch.dirty_rows.end == kBurstInputs &&
        handoff_batch.revision == kBurstInputs &&
        settled_batch.revision == kBurstInputs &&
        interaction::has_effect(
            handoff_batch.effects,
            interaction::DeferredEffect::publish_selection) &&
        !interaction::has_effect(
            settled_batch.effects,
            interaction::DeferredEffect::publish_selection);
    return result;
}

// The existing maximum-realistic and full-capacity GPU profiles prove the
// complete per-owner scene. This aggregate profile keeps one authoritative
// backdrop, cover, and row thumbnail resident per concurrent owner, then
// reports the unchanged hard cache/frame ceilings without duplicating that
// scene fixture.
struct Owner final {
    HWND window = nullptr;
    samuel::fb2kui::GpuRenderBridge bridge;
    lv::layout_policy::Layout layout{};
    lv::mosaic_policy::Plan mosaic{};
    std::unique_ptr<Gdiplus::Bitmap> backdrop;
    std::unique_ptr<Gdiplus::Bitmap> cover;
    std::unique_ptr<Gdiplus::Bitmap> thumbnail;
    std::uint64_t cpu_bitmap_bytes = 0U;
    samuel::fb2kui::GpuUploadStatistics warm_uploads{};
    std::vector<double> prepare_ms;
    std::vector<double> present_ms;
    std::size_t presentations = 0U;
    std::size_t missed_frames = 0U;
    Navigation navigation{};

    Owner() = default;
    Owner(const Owner&) = delete;
    Owner& operator=(const Owner&) = delete;

    ~Owner() {
        bridge.discard();
        if (window) {
            DestroyWindow(window);
        }
    }

    bool initialize(std::size_t owner_index) {
        window = CreateWindowExW(
            0,
            L"STATIC",
            L"Library Visualizer aggregate owner",
            WS_POPUP,
            0,
            0,
            static_cast<int>(kWidth),
            static_cast<int>(kHeight),
            nullptr,
            nullptr,
            GetModuleHandleW(nullptr),
            nullptr);
        if (!window || !bridge.initialize(window)) {
            return false;
        }
        lv::layout_policy::Options options;
        options.artwork_percent = 55;
        options.row_height_dip = 30;
        layout = lv::layout_policy::calculate(
            static_cast<int>(kWidth),
            static_cast<int>(kHeight),
            kDpiPercent,
            options);
        const auto painted_rows =
            lv::layout_policy::painted_row_capacity(layout);
        const auto virtual_rows = lv::virtualization_policy::calculate(
            lv::max_library_albums,
            lv::max_library_albums / 2U,
            painted_rows,
            64U);
        mosaic = lv::mosaic_policy::calculate(
            static_cast<float>(layout.artwork.x),
            static_cast<float>(layout.artwork.y),
            static_cast<float>(layout.artwork.width),
            static_cast<float>(layout.artwork.height),
            kDpiPercent,
            lv::max_library_albums,
            lv::max_library_albums / 2U);
        const auto backdrop_size =
            lv::album_art_backdrop_policy::working_size(1920U, 1080U);
        const auto cover_edge = static_cast<UINT>(
            std::max(1.0F, std::ceil(mosaic.cell)));
        const auto thumbnail_edge = static_cast<UINT>(std::max(
            1.0F,
            std::ceil(std::min(
                84.0F,
                static_cast<float>(layout.row_height_px - 8)))));
        if (!lv::layout_policy::validate(layout) ||
            painted_rows == 0U ||
            virtual_rows.visible_count() != painted_rows ||
            virtual_rows.render_count() > painted_rows + 128U ||
            virtual_rows.render_end > lv::max_library_albums ||
            !mosaic.valid() || mosaic.visible_count() == 0U ||
            !backdrop_size.valid() || thumbnail_edge == 0U) {
            return false;
        }
        backdrop = make_bitmap(
            backdrop_size.width,
            backdrop_size.height,
            31U + owner_index * 13U);
        cover = make_bitmap(
            cover_edge,
            cover_edge,
            101U + owner_index * 17U);
        thumbnail = make_bitmap(
            thumbnail_edge,
            thumbnail_edge,
            401U + owner_index * 19U);
        if (!backdrop || !cover || !thumbnail) {
            return false;
        }
        cpu_bitmap_bytes =
            bitmap_bytes(backdrop_size.width, backdrop_size.height) +
            bitmap_bytes(cover_edge, cover_edge) +
            bitmap_bytes(thumbnail_edge, thumbnail_edge);
        prepare_ms.reserve(kMeasuredFrames);
        present_ms.reserve(kMeasuredFrames);
        return cpu_bitmap_bytes <=
                samuel::fb2kui::GpuFrameWorkingSet::max_bitmap_bytes;
    }

    bool render(std::size_t owner_index, bool measured) {
        const auto stage = D2D1::RectF(
            static_cast<float>(layout.artwork.x),
            static_cast<float>(layout.artwork.y),
            static_cast<float>(layout.artwork.x + layout.artwork.width),
            static_cast<float>(layout.artwork.y + layout.artwork.height));
        const auto cell = mosaic.cell_bounds_at(0U);
        const float thumbnail_edge =
            static_cast<float>(thumbnail->GetWidth());
        const float thumbnail_left =
            static_cast<float>(layout.columns.thumbnail.x) +
            std::max(
                0.0F,
                (static_cast<float>(layout.columns.thumbnail.width) -
                 thumbnail_edge) *
                    0.5F);
        const float thumbnail_top =
            static_cast<float>(layout.rows_viewport.y) + 4.0F;

        const auto begin = std::chrono::steady_clock::now();
        bool ready =
            bridge.prepare_frame_resources(kWidth, kHeight) &&
            bridge.prepare_bitmap(backdrop.get(), revision(owner_index, 2U)) &&
            bridge.prepare_bitmap(cover.get(), revision(owner_index, 0U)) &&
            bridge.prepare_bitmap(thumbnail.get(), revision(owner_index, 1U));
        const auto prepared = std::chrono::steady_clock::now();
        bool presented =
            ready && bridge.begin_frame(
                         kWidth,
                         kHeight,
                         D2D1::ColorF(D2D1::ColorF::Black));
        if (presented) {
            presented =
                bridge.draw_bitmap_aspect_fill(
                    backdrop.get(), revision(owner_index, 2U), stage, 0.72F) &&
                bridge.draw_bitmap(
                    cover.get(),
                    revision(owner_index, 0U),
                    D2D1::RectF(
                        cell.x,
                        cell.y,
                        cell.x + cell.width,
                        cell.y + cell.height)) &&
                bridge.draw_bitmap(
                    thumbnail.get(),
                    revision(owner_index, 1U),
                    D2D1::RectF(
                        thumbnail_left,
                        thumbnail_top,
                        thumbnail_left + thumbnail_edge,
                        thumbnail_top + thumbnail_edge));
            presented = bridge.end_frame() && presented;
        }
        const auto ended = std::chrono::steady_clock::now();
        if (measured) {
            const double preparation =
                std::chrono::duration<double, std::milli>(prepared - begin)
                    .count();
            const double presentation =
                std::chrono::duration<double, std::milli>(ended - prepared)
                    .count();
            prepare_ms.push_back(preparation);
            present_ms.push_back(presentation);
            ++presentations;
            missed_frames +=
                preparation + presentation > kFrameBudgetMs ? 1U : 0U;
        }
        return ready && presented;
    }
};

struct Totals final {
    std::uint64_t creates = 0U;
    std::uint64_t updates = 0U;
    std::uint64_t uploads = 0U;
    std::uint64_t warmed_creates = 0U;
    std::uint64_t warmed_updates = 0U;
    std::uint64_t warmed_uploads = 0U;
    std::size_t cache_entries = 0U;
    std::uint64_t cache_bytes = 0U;
    std::size_t cache_metadata = 0U;
    std::size_t frame_metadata = 0U;
    std::uint64_t cpu_bytes = 0U;
    std::size_t presentations = 0U;
    std::size_t missed_frames = 0U;
    std::size_t unavailable = 0U;
    Navigation navigation{};
    std::vector<double> prepare_ms;
    std::vector<double> present_ms;
};

Totals total(
    const std::vector<std::unique_ptr<Owner>>& owners,
    std::size_t count) {
    Totals result;
    result.navigation.valid = true;
    result.prepare_ms.reserve(count * kMeasuredFrames);
    result.present_ms.reserve(count * kMeasuredFrames);
    for (std::size_t index = 0U; index < count; ++index) {
        const auto& owner = *owners[index];
        const auto upload = owner.bridge.upload_statistics();
        result.creates += upload.bitmap_creates;
        result.updates += upload.bitmap_updates;
        result.uploads += upload.uploaded_bytes;
        result.warmed_creates +=
            upload.bitmap_creates - owner.warm_uploads.bitmap_creates;
        result.warmed_updates +=
            upload.bitmap_updates - owner.warm_uploads.bitmap_updates;
        result.warmed_uploads +=
            upload.uploaded_bytes - owner.warm_uploads.uploaded_bytes;
        result.cache_entries += owner.bridge.cached_bitmap_count();
        result.cache_bytes += owner.bridge.cached_bitmap_bytes();
        result.cache_metadata +=
            owner.bridge.cached_bitmap_capacity_for_test();
        result.frame_metadata +=
            owner.bridge.prepared_bitmap_capacity_for_test();
        result.cpu_bytes += owner.cpu_bitmap_bytes;
        result.presentations += owner.presentations;
        result.missed_frames += owner.missed_frames;
        result.unavailable +=
            owner.bridge.backend() ==
                    samuel::fb2kui::GpuRenderBackend::unavailable
                ? 1U
                : 0U;
        result.navigation.inputs += owner.navigation.inputs;
        result.navigation.frame_arms += owner.navigation.frame_arms;
        result.navigation.handoff_arms += owner.navigation.handoff_arms;
        result.navigation.settled_rearms +=
            owner.navigation.settled_rearms;
        result.navigation.batches += owner.navigation.batches;
        result.navigation.valid &= owner.navigation.valid;
        result.prepare_ms.insert(
            result.prepare_ms.end(),
            owner.prepare_ms.begin(),
            owner.prepare_ms.end());
        result.present_ms.insert(
            result.present_ms.end(),
            owner.present_ms.begin(),
            owner.present_ms.end());
    }
    return result;
}

void validate_and_report(
    const std::vector<std::unique_ptr<Owner>>& owners,
    std::size_t count,
    const std::vector<double>& sweep_ms) {
    const auto aggregate = total(owners, count);
    constexpr std::size_t bitmaps_per_owner = 3U;
    const auto expected_entries = count * bitmaps_per_owner;
    const auto expected_bytes =
        static_cast<std::uint64_t>(count) * owners[0]->cpu_bitmap_bytes;
    const auto gpu_entry_budget =
        count * samuel::fb2kui::GpuFrameWorkingSet::max_bitmap_count;
    const auto gpu_byte_budget =
        static_cast<std::uint64_t>(count) *
        samuel::fb2kui::GpuFrameWorkingSet::max_bitmap_bytes;
    const auto timer_work =
        aggregate.navigation.frame_arms +
        aggregate.navigation.handoff_arms +
        aggregate.navigation.settled_rearms;
    const auto timer_ceiling = count * (kBurstInputs + 2U);

    std::array<interaction::EffectAccumulator, kOwnerCeiling> isolated{};
    (void)isolated[0].note(
        interaction::DeferredEffect::repaint_rows, 0U, 1U);
    std::uint64_t other_revisions = 0U;
    for (std::size_t index = 1U; index < count; ++index) {
        other_revisions += isolated[index].revision();
    }

    const auto albums =
        static_cast<std::uint64_t>(count) * lv::max_library_albums;
    // Fixed AlbumRecord payload, six snapshot orders, active projection, and
    // token pair only; allocator/hash/string storage intentionally excluded.
    const auto metadata_floor = albums *
        (sizeof(lv::AlbumRecord) +
         (lv::library_view_mode_count + 1U) * sizeof(std::size_t) +
         sizeof(std::uint64_t) + sizeof(std::size_t));
    const auto cpu_default_budget =
        static_cast<std::uint64_t>(count) *
        lv::configuration_policy::artwork_cache_megabytes.fallback *
        cache::bytes_per_mebibyte;
    const auto cpu_max_budget =
        static_cast<std::uint64_t>(count) *
        lv::configuration_policy::artwork_cache_megabytes.maximum *
        cache::bytes_per_mebibyte;

    expect(
        aggregate.cache_entries == expected_entries &&
            aggregate.creates == expected_entries &&
            aggregate.updates == 0U &&
            aggregate.cpu_bytes == expected_bytes &&
            aggregate.cache_bytes == expected_bytes &&
            aggregate.uploads == expected_bytes,
        "CPU/GPU resident accounting scales exactly once per owner");
    expect(
        aggregate.cache_metadata == gpu_entry_budget &&
            aggregate.frame_metadata == gpu_entry_budget &&
            aggregate.cache_entries <= gpu_entry_budget &&
            aggregate.cache_bytes <= gpu_byte_budget,
        "each owner preserves the fixed GPU metadata/bitmap ceilings");
    expect(
        aggregate.warmed_creates == 0U &&
            aggregate.warmed_updates == 0U &&
            aggregate.warmed_uploads == 0U &&
            aggregate.presentations == count * kMeasuredFrames &&
            aggregate.unavailable == 0U,
        "all owners present warmed frames without upload work");
    expect(
        aggregate.navigation.valid &&
            aggregate.navigation.inputs == count * kBurstInputs &&
            aggregate.navigation.frame_arms == count &&
            aggregate.navigation.handoff_arms == count &&
            aggregate.navigation.settled_rearms == count * kBurstInputs &&
            aggregate.navigation.batches == count * 3U &&
            timer_work == timer_ceiling && other_revisions == 0U,
        "timer/deferred work stays at the independent-owner ceiling");
    expect(
        sweep_ms.size() == kMeasuredFrames,
        "every measured frame records one complete owner-prefix sweep");


    const double prepare_total = std::accumulate(
        aggregate.prepare_ms.begin(), aggregate.prepare_ms.end(), 0.0);
    const double present_total = std::accumulate(
        aggregate.present_ms.begin(), aggregate.present_ms.end(), 0.0);
    const double sweep_max = sweep_ms.empty()
                                 ? 0.0
                                 : *std::max_element(
                                       sweep_ms.begin(), sweep_ms.end());
    const auto missed_sweeps = static_cast<std::size_t>(std::count_if(
        sweep_ms.begin(), sweep_ms.end(),
        [](double value) { return value > kFrameBudgetMs; }));
    std::cout
        << "multi_panel_profile=large-library-4k"
        << " owners=" << count
        << " library_albums_per_owner=" << lv::max_library_albums
        << " client_pixels="
        << static_cast<std::uint64_t>(kWidth) * kHeight
        << " metadata_album_entries=" << albums
        << " cpu_metadata_payload_floor_bytes=" << metadata_floor
        << " cpu_artwork_default_budget_bytes=" << cpu_default_budget
        << " cpu_artwork_max_budget_bytes=" << cpu_max_budget
        << " cpu_bitmap_entries=" << expected_entries
        << " cpu_bitmap_bytes=" << aggregate.cpu_bytes
        << " gpu_bitmap_entry_budget=" << gpu_entry_budget
        << " gpu_bitmap_byte_budget=" << gpu_byte_budget
        << " gpu_cache_metadata_capacity=" << aggregate.cache_metadata
        << " gpu_frame_metadata_capacity=" << aggregate.frame_metadata
        << " gpu_cache_entries=" << aggregate.cache_entries
        << " gpu_cache_bytes=" << aggregate.cache_bytes
        << " post_warmup_bitmap_creates=" << aggregate.warmed_creates
        << " post_warmup_bitmap_updates=" << aggregate.warmed_updates
        << " post_warmup_upload_bytes=" << aggregate.warmed_uploads
        << " navigation_inputs=" << aggregate.navigation.inputs
        << " frame_timer_arms=" << aggregate.navigation.frame_arms
        << " handoff_timer_arms=" << aggregate.navigation.handoff_arms
        << " settled_timer_rearms=" << aggregate.navigation.settled_rearms
        << " deferred_batches=" << aggregate.navigation.batches
        << " isolated_other_owner_revisions=" << other_revisions
        << " timer_work_linear_ceiling=" << timer_ceiling
        << " timer_work_amplification_x1000="
        << (timer_ceiling == 0U
                ? 0U
                : timer_work * 1000U / timer_ceiling)
        << " measured_presentations=" << aggregate.presentations
        << " missed_owner_frames=" << aggregate.missed_frames
        << " prepare_total_ms=" << prepare_total
        << " prepare_p95_ms=" << p95(aggregate.prepare_ms)
        << " present_total_ms=" << present_total
        << " present_p95_ms=" << p95(aggregate.present_ms)
        << " sweep_budget_hz=120"
        << " sweep_samples=" << sweep_ms.size()
        << " missed_120hz_sweeps=" << missed_sweeps
        << " sweep_p95_ms=" << p95(sweep_ms)
        << " sweep_max_ms=" << sweep_max
        << " unavailable_owners=" << aggregate.unavailable
        << " status=" << (failures == 0U ? "pass" : "fail")
        << '\n';
}

} // namespace

int wmain() {
    Gdiplus::GdiplusStartupInput startup_input;
    ULONG_PTR token = 0U;
    const bool gdiplus_ready =
        Gdiplus::GdiplusStartup(
            &token, &startup_input, nullptr) == Gdiplus::Ok;
    expect(gdiplus_ready, "GDI+ starts for aggregate owner fixtures");
    if (!gdiplus_ready) {
        return 1;
    }

    {
        std::vector<std::unique_ptr<Owner>> owners;
        std::array<std::vector<double>, kSweepOwners.size()> sweep_ms;
        owners.reserve(kOwnerCeiling);
        for (auto& samples : sweep_ms) {
            samples.reserve(kMeasuredFrames);
        }
        bool initialized = true;
        try {
            for (std::size_t index = 0U; index < kOwnerCeiling; ++index) {
                auto owner = std::make_unique<Owner>();
                initialized = owner->initialize(index) && initialized;
                owners.push_back(std::move(owner));
            }
        } catch (...) {
            initialized = false;
        }
        expect(
            initialized && owners.size() == kOwnerCeiling,
            "eight concurrent 250k-album 4K owners initialize");

        bool presented = initialized;
        if (initialized) {
            for (std::size_t index = 0U; index < owners.size(); ++index) {
                presented = owners[index]->render(index, false) && presented;
                owners[index]->warm_uploads =
                    owners[index]->bridge.upload_statistics();
            }
            for (std::size_t frame = 0U; frame < kMeasuredFrames; ++frame) {
                const auto sweep_begin = std::chrono::steady_clock::now();
                for (std::size_t index = 0U; index < owners.size(); ++index) {
                    presented =
                        owners[index]->render(index, true) && presented;
                    for (std::size_t sweep = 0U;
                         sweep < kSweepOwners.size(); ++sweep) {
                        if (index + 1U == kSweepOwners[sweep]) {
                            sweep_ms[sweep].push_back(
                                std::chrono::duration<double, std::milli>(
                                    std::chrono::steady_clock::now() -
                                    sweep_begin)
                                    .count());
                        }
                    }
                }
            }
            for (auto& owner : owners) {
                owner->navigation = navigation_burst();
            }
        }
        expect(presented, "every multi-owner production frame presents");
        if (presented) {
            for (std::size_t sweep = 0U;
                 sweep < kSweepOwners.size(); ++sweep) {
                validate_and_report(
                    owners, kSweepOwners[sweep], sweep_ms[sweep]);
            }
        }
    }

    Gdiplus::GdiplusShutdown(token);
    if (failures != 0U) {
        std::cerr << failures << " of " << assertions
                  << " multi-panel scalability checks failed\n";
        return 1;
    }
    std::cout << "passed " << assertions
              << " multi-panel scalability checks\n";
    return 0;
}


