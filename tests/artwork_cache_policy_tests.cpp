// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#include "../src/shared/async_delivery_policy.h"
#include "../src/shared/artwork_cache_policy.h"
#include "../src/shared/library_configuration.h"
#include "../src/shared/library_artwork_size_policy.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <random>
#include <set>
#include <string>
#include <vector>

namespace {

namespace policy = samuel::fb2kui::artwork_cache_policy;
namespace delivery_policy =
    samuel::fb2kui::async_delivery_policy;
namespace size_policy =
    samuel::library_visualizer::artwork_size_policy;

int failures = 0;
std::size_t assertions = 0;

void expect(bool condition, const std::string& message) {
    ++assertions;
    if (!condition) {
        ++failures;
        if (failures <= 30) {
            std::cerr << "FAIL: " << message << '\n';
        }
    }
}

void test_budget_and_size_buckets() {
    using namespace policy;

    expect(
        minimum_budget_bytes == 16ULL * bytes_per_mebibyte &&
            minimum_entry_cap == 8U,
        "runtime cache minima exactly match the advertised 16 MiB and 8 entries");
    expect(
        normalize_budget_bytes(0) == minimum_budget_bytes,
        "zero cache budget clamps to the safe minimum");
    expect(
        normalize_budget_bytes(default_budget_bytes) ==
            default_budget_bytes,
        "default cache budget remains unchanged");
    expect(
        normalize_budget_bytes(
            std::numeric_limits<std::uint64_t>::max()) ==
            maximum_budget_bytes,
        "oversized cache budget clamps to the maximum");
    expect(
        normalize_entry_cap(0) == minimum_entry_cap,
        "entry cap has a nonzero minimum");
    expect(
        normalize_entry_cap(
            std::numeric_limits<std::size_t>::max()) ==
            maximum_entry_cap,
        "entry cap has a finite maximum");
    expect(
        dpi_percent_bucket(std::numeric_limits<double>::quiet_NaN()) ==
            default_dpi_percent,
        "NaN DPI uses the default bucket");
    expect(
        dpi_percent_bucket(
            std::numeric_limits<double>::infinity()) ==
            default_dpi_percent,
        "infinite DPI uses the default bucket");
    expect(
        dpi_percent_bucket(-10.0) == default_dpi_percent,
        "negative DPI uses the default bucket");
    expect(
        dpi_percent_bucket(0.5) == minimum_dpi_percent,
        "minimum supported DPI is retained");
    expect(
        dpi_percent_bucket(1.0) == 100,
        "100 percent DPI remains exact");
    expect(
        dpi_percent_bucket(1.01) == 125,
        "DPI buckets round upward to avoid undersampling");
    expect(
        dpi_percent_bucket(1.5) == 150,
        "150 percent DPI remains exact");
    expect(
        dpi_percent_bucket(100.0) == maximum_dpi_percent,
        "extreme DPI clamps to the maximum");

    expect(
        pixel_extent_bucket(0) == 0,
        "zero-sized artwork does not create a cache bucket");
    expect(
        pixel_extent_bucket(1) == 32,
        "tiny artwork uses the smallest cache bucket");
    expect(
        pixel_extent_bucket(48) == 48,
        "an exact extent bucket is stable");
    expect(
        pixel_extent_bucket(49) == 64,
        "extent rounds upward to the next bucket");
    expect(
        pixel_extent_bucket(
            std::numeric_limits<std::uint64_t>::max()) ==
            maximum_pixel_extent,
        "extreme extent clamps to the decode ceiling");

    const auto empty = make_size_bucket(0.0, 100.0, 1.0);
    expect(!empty.valid(), "zero width makes an invalid request bucket");
    expect(
        estimated_argb_bytes(empty) == 0,
        "invalid size has no decoded-byte cost");

    const auto normal = make_size_bucket(100.0, 100.0, 1.0);
    expect(
        normal == SizeBucket{128, 128, 100},
        "100-DIP square selects the 128-pixel bucket");
    expect(
        estimated_argb_bytes(normal) == 128ULL * 128ULL * 4ULL,
        "decoded-byte estimate uses bounded 32-bpp cost");

    const auto high_dpi = make_size_bucket(100.0, 50.0, 1.5);
    expect(
        high_dpi == SizeBucket{192, 96, 150},
        "DIP dimensions are scaled and bucketed at 150 percent DPI");

    const auto extreme = make_size_bucket(
        std::numeric_limits<double>::max(),
        std::numeric_limits<double>::max(),
        4.0);
    expect(
        extreme ==
            SizeBucket{
                maximum_pixel_extent,
                maximum_pixel_extent,
                maximum_dpi_percent},
        "extreme finite dimensions remain bounded");
}

void test_artwork_delivery_failure_recovery() {
    delivery_policy::FailureMailbox mailbox;
    mailbox.note(delivery_policy::Failure::artwork);
    expect(
        mailbox.pending(),
        "failed artwork main-thread delivery arms bounded recovery");
    const auto recovery =
        delivery_policy::plan(mailbox.consume());
    expect(
        recovery.artwork && !recovery.library &&
            !recovery.projection,
        "artwork delivery failure cannot disturb library/projection ownership");
    expect(
        !mailbox.pending(),
        "artwork delivery recovery is consumed exactly once");
}

void test_4k_stage_artwork_bounds() {
    using samuel::library_visualizer::RenderMode;
    constexpr double width = 3840.0;
    constexpr double height = 1080.0;
    constexpr double scale = 1.0;
    const auto single = size_policy::stage_metrics(
        RenderMode::single_cover, width, height, scale);


    expect(
        size_policy::normalize_single_cover_size_percent(
            std::numeric_limits<int>::min()) == 40 &&
            size_policy::normalize_single_cover_size_percent(44) == 40 &&
            size_policy::normalize_single_cover_size_percent(45) == 50 &&
            size_policy::normalize_single_cover_size_percent(95) == 100 &&
            size_policy::normalize_single_cover_size_percent(
                std::numeric_limits<int>::max()) == 100,
        "Single Cover size normalization clamps and snaps to seven presets");

    double previous_extent = 0.0;
    for (const int percent : size_policy::single_cover_size_percent) {
        const double extent = size_policy::single_cover_display_extent(
            single.cover_extent_px, percent);
        const double expected = percent == 100
                                    ? single.cover_extent_px
                                    : single.cover_extent_px * percent / 100.0;
        expect(
            std::isfinite(extent) && extent > previous_extent &&
                std::abs(extent - expected) <= 0.000001,
            "all seven Single Cover display sizes are exact and monotonic");
        previous_extent = extent;
    }
    expect(
        size_policy::single_cover_display_extent(
            single.cover_extent_px, 100) == single.cover_extent_px &&
            size_policy::single_cover_display_extent(
                std::numeric_limits<double>::quiet_NaN(), 100) == 0.0 &&
            size_policy::single_cover_display_extent(
                std::numeric_limits<double>::infinity(), 40) == 0.0,
        "maximum display size preserves decode geometry and hostile extents fail closed");
    const auto mosaic = size_policy::stage_metrics(
        RenderMode::mosaic_wall, width, height, scale);

    expect(
        single.cover_extent_px == 1056.0 &&
            single.columns == 1U && single.rows == 1U,
        "4K Single Cover requests match its maximum rendered card");
    expect(
        mosaic.columns == 8U && mosaic.rows == 2U &&
            mosaic.cover_extent_px > 472.0 &&
            mosaic.cover_extent_px < 473.0,
        "4K Mosaic requests match an 8x2 cell rather than the full stage");

    const auto mosaic_bucket = policy::make_size_bucket(
        mosaic.cover_extent_px, mosaic.cover_extent_px, scale);
    const auto full_stage_bucket = policy::make_size_bucket(
        height, height, scale);
    expect(
        mosaic_bucket.pixel_width == 512U &&
            full_stage_bucket.pixel_width == 1536U,
        "4K Mosaic decode bucket drops from full-stage 1536 to cell-sized 512");
}

void test_lru_admission() {
    using namespace policy;

    const std::uint64_t mib = bytes_per_mebibyte;
    const std::vector<ResidentEntryView> residents{
        {30, 16 * mib, 30, false},
        {10, 16 * mib, 10, false},
        {20, 16 * mib, 10, false},
        {40, 16 * mib, 40, true}};

    const auto no_eviction = plan_lru_admission(
        {}, 4 * mib, minimum_budget_bytes, minimum_entry_cap);
    expect(no_eviction.admit, "small image is admitted to an empty cache");
    expect(
        no_eviction.eviction_indices.empty(),
        "empty cache requires no eviction");
    expect(
        no_eviction.resident_bytes_after == 4 * mib,
        "admission plan reports committed bytes");
    expect(
        can_admit_without_eviction(
            20 * mib, 7U, 4 * mib, 64 * mib, minimum_entry_cap),
        "replacement-free cache fill uses the constant-time admission path");
    expect(
        !can_admit_without_eviction(
            62 * mib, 7U, 4 * mib, 64 * mib, minimum_entry_cap) &&
            !can_admit_without_eviction(
                20 * mib,
                minimum_entry_cap,
                4 * mib,
                64 * mib,
                minimum_entry_cap),
        "byte or entry pressure routes admission through the LRU planner");
    expect(
        !can_admit_without_eviction(
            std::numeric_limits<std::uint64_t>::max(),
            0U,
            1U,
            maximum_budget_bytes,
            maximum_entry_cap),
        "constant-time admission rejects hostile overflow state");

    const auto oldest_first = plan_lru_admission(
        residents, 16 * mib, 64 * mib, minimum_entry_cap);
    expect(oldest_first.admit, "evictable cache admits a bounded image");
    expect(
        oldest_first.eviction_indices.size() == 1,
        "one LRU entry satisfies the byte budget");
    expect(
        oldest_first.eviction_indices.front() == 1,
        "equal-age LRU tie is broken by stable token");
    expect(
        oldest_first.resident_bytes_after == 64 * mib,
        "post-eviction byte count equals the budget");

    const std::vector<ResidentEntryView> pinned{
        {1, 24 * mib, 1, true},
        {2, 8 * mib, 2, true}};
    const auto impossible = plan_lru_admission(
        pinned, 16 * mib, minimum_budget_bytes, minimum_entry_cap);
    expect(!impossible.admit, "pinned entries can prevent admission");
    expect(
        impossible.eviction_indices.empty(),
        "failed admission never returns a destructive partial plan");
    expect(
        impossible.resident_bytes_after ==
            impossible.resident_bytes_before,
        "failed admission preserves the resident-byte total");

    const auto too_large = plan_lru_admission(
        {}, maximum_budget_bytes + 1, maximum_budget_bytes,
        minimum_entry_cap);
    expect(!too_large.admit, "single image larger than budget is rejected");

    const std::vector<ResidentEntryView> too_many(
        minimum_entry_cap,
        ResidentEntryView{1, 1, 1, false});
    const auto count_plan = plan_lru_admission(
        too_many, 1, maximum_budget_bytes, minimum_entry_cap);
    expect(count_plan.admit, "entry-count pressure can evict an entry");
    expect(
        count_plan.eviction_indices.size() == 1,
        "entry-count cap evicts exactly one resident");
    expect(
        count_plan.resident_count_after == minimum_entry_cap,
        "entry count remains within its cap");

    std::mt19937_64 random(0xA47C4C8EULL);
    for (std::size_t iteration = 0; iteration < 20000; ++iteration) {
        const auto count = static_cast<std::size_t>(random() % 180);
        std::vector<ResidentEntryView> generated;
        generated.reserve(count);
        for (std::size_t index = 0; index < count; ++index) {
            generated.push_back({
                random(),
                (random() % (4 * mib)) + 1,
                random(),
                (random() % 13) == 0});
        }
        const auto budget =
            minimum_budget_bytes + random() % (96 * mib);
        const auto incoming = (random() % (8 * mib)) + 1;
        const auto cap = minimum_entry_cap + random() % 192;
        const auto plan =
            plan_lru_admission(generated, incoming, budget, cap);

        std::set<std::size_t> unique;
        std::uint64_t removed = 0;
        for (const auto index : plan.eviction_indices) {
            expect(
                index < generated.size(),
                "LRU plan index remains inside resident collection");
            if (index < generated.size()) {
                expect(
                    !generated[index].pinned,
                    "LRU plan never evicts a pinned entry");
                removed = saturating_add(
                    removed, generated[index].decoded_bytes);
            }
            expect(
                unique.insert(index).second,
                "LRU plan never repeats an eviction index");
        }
        if (plan.admit) {
            expect(
                plan.resident_bytes_after <=
                    normalize_budget_bytes(budget),
                "admitted result is within normalized byte budget");
            expect(
                plan.resident_count_after <= normalize_entry_cap(cap),
                "admitted result is within normalized entry cap");
            const auto expected_before = [&]() {
                std::uint64_t total = 0;
                for (const auto& entry : generated) {
                    total =
                        saturating_add(total, entry.decoded_bytes);
                }
                return total;
            }();
            const auto with_incoming =
                saturating_add(expected_before, incoming);
            const auto expected_after =
                removed > with_incoming
                    ? 0
                    : with_incoming - removed;
            expect(
                plan.resident_bytes_after == expected_after,
                "admission byte accounting matches selected evictions");
        } else {
            expect(
                plan.eviction_indices.empty(),
                "rejected random admission remains a no-op");
        }
    }
}

void test_lru_trim() {
    using namespace policy;

    const auto mib = bytes_per_mebibyte;
    const std::vector<ResidentEntryView> residents{
        {30U, 8U * mib, 30U, false},
        {10U, 8U * mib, 10U, false},
        {20U, 8U * mib, 10U, false},
        {40U, 8U * mib, 40U, false}};
    const auto bytes_plan =
        plan_lru_trim(residents, 16U * mib, 8U);
    expect(
        bytes_plan.satisfied &&
            bytes_plan.resident_bytes_after == 16U * mib &&
            bytes_plan.eviction_indices ==
                std::vector<std::size_t>{1U, 2U},
        "one trim plan selects all byte-pressure victims in stable LRU order");

    std::vector<ResidentEntryView> count_pressure;
    for (std::size_t index = 0U; index < 12U; ++index) {
        count_pressure.push_back({
            static_cast<std::uint64_t>(index + 1U),
            1U,
            static_cast<std::uint64_t>(index),
            false});
    }
    const auto count_plan = plan_lru_trim(
        count_pressure, maximum_budget_bytes, 8U);
    expect(
        count_plan.satisfied &&
            count_plan.resident_count_after == 8U &&
            count_plan.eviction_indices.size() == 4U,
        "one trim plan removes exactly enough oldest entries for count pressure");

    const std::vector<ResidentEntryView> pinned{
        {1U, 20U * mib, 1U, true},
        {2U, 4U * mib, 2U, false}};
    const auto blocked = plan_lru_trim(pinned, 16U * mib, 8U);
    expect(
        !blocked.satisfied &&
            blocked.eviction_indices ==
                std::vector<std::size_t>{1U} &&
            blocked.resident_bytes_after == 20U * mib,
        "trim reports unsatisfied pinned pressure after evicting all legal victims");
}

void test_pending_queue_admission() {
    using namespace policy;

    expect(
        default_queue_cap == 96U,
        "artwork loader queue retains the fixed 96-operation cap");

    const std::vector<PendingEntryView> below_capacity{
        {12U, 1U, true},
        {12U, 2U, false}};
    const auto open_slot = plan_pending_admission(
        below_capacity, 12U, true, 3U);
    expect(
        open_slot.admit &&
            open_slot.eviction_index == no_pending_victim,
        "an open pending slot admits work without cancellation");

    const std::vector<PendingEntryView> prioritized{
        {12U, 1U, true},
        {11U, 20U, true},
        {12U, 30U, false}};
    const auto current_present = plan_pending_admission(
        prioritized, 12U, true, prioritized.size());
    expect(
        current_present.admit &&
            current_present.eviction_index == 1U,
        "current presentation displaces stale/speculative work before older current work");

    const std::vector<PendingEntryView> oldest_low_priority{
        {12U, 50U, true},
        {11U, 40U, true},
        {12U, 5U, false}};
    const auto oldest_stale_or_speculative =
        plan_pending_admission(
            oldest_low_priority,
            12U,
            true,
            oldest_low_priority.size());
    expect(
        oldest_stale_or_speculative.admit &&
            oldest_stale_or_speculative.eviction_index == 2U,
        "current presentation selects the oldest stale/speculative victim");

    const std::vector<PendingEntryView> all_current_present{
        {12U, 30U, true},
        {12U, 10U, true},
        {12U, 20U, true}};
    const auto replace_oldest_current =
        plan_pending_admission(
            all_current_present,
            12U,
            true,
            all_current_present.size());
    expect(
        replace_oldest_current.admit &&
            replace_oldest_current.eviction_index == 1U,
        "new current presentation remains admissible when every slot is current");

    const std::vector<PendingEntryView> speculative_victims{
        {12U, 1U, true},
        {11U, 2U, true},
        {12U, 30U, false},
        {11U, 5U, false}};
    const auto speculative = plan_pending_admission(
        speculative_victims,
        12U,
        false,
        speculative_victims.size());
    expect(
        speculative.admit &&
            speculative.eviction_index == 3U,
        "speculative work replaces only the oldest speculative operation");

    const std::vector<PendingEntryView> present_only{
        {12U, 1U, true},
        {11U, 2U, true}};
    const auto rejected_speculative =
        plan_pending_admission(
            present_only,
            12U,
            false,
            present_only.size());
    expect(
        !rejected_speculative.admit &&
            rejected_speculative.eviction_index ==
                no_pending_victim,
        "speculative work never displaces a presentation request");

    std::vector<PendingEntryView> full(
        default_queue_cap,
        PendingEntryView{12U, 0U, true});
    for (std::size_t index = 0U; index < full.size(); ++index) {
        full[index].request_sequence =
            static_cast<std::uint64_t>(index + 1U);
    }
    full[70] = {11U, 500U, true};
    const auto fixed_cap = plan_pending_admission(
        full, 12U, true);
    expect(
        fixed_cap.admit &&
            fixed_cap.eviction_index == 70U,
        "at 96 entries stale work yields before any current presentation");

    expect(
        !plan_pending_admission({}, 12U, true, 0U).admit &&
            !plan_pending_admission(
                below_capacity, 12U, true, 1U).admit,
        "zero or already-corrupt over-capacity queues fail closed");

    std::mt19937_64 random(0xA47C0E0EULL);
    for (std::size_t iteration = 0U;
         iteration < 20000U;
         ++iteration) {
        const auto capacity =
            static_cast<std::size_t>(
                1U + random() % default_queue_cap);
        const Generation current_view =
            static_cast<Generation>(1U + random() % 1000U);
        std::vector<PendingEntryView> generated;
        generated.reserve(capacity);
        for (std::size_t index = 0U;
             index < capacity;
             ++index) {
            generated.push_back({
                (random() & 1U) != 0U
                    ? current_view
                    : policy::next_generation(current_view),
                static_cast<std::uint64_t>(index + 1U),
                (random() & 1U) != 0U});
        }
        std::shuffle(
            generated.begin(), generated.end(), random);

        for (const bool incoming_present : {false, true}) {
            const auto plan = plan_pending_admission(
                generated,
                current_view,
                incoming_present,
                capacity);
            std::size_t expected = no_pending_victim;
            for (std::size_t index = 0U;
                 index < generated.size();
                 ++index) {
                if (!pending_entry_can_be_displaced(
                        generated[index], incoming_present)) {
                    continue;
                }
                if (expected == no_pending_victim ||
                    pending_victim_precedes(
                        generated[index],
                        generated[expected],
                        current_view,
                        incoming_present)) {
                    expected = index;
                }
            }
            expect(
                plan.admit ==
                    (expected != no_pending_victim),
                "random pending admission matches eligible-victim availability");
            expect(
                plan.eviction_index == expected,
                "random pending admission selects the deterministic oldest priority victim");
            if (!incoming_present &&
                plan.eviction_index != no_pending_victim) {
                expect(
                    !generated[plan.eviction_index]
                         .present_on_completion,
                    "random speculative admission never evicts presentation work");
            }
            if (incoming_present &&
                plan.eviction_index != no_pending_victim) {
                bool lower_priority_exists = false;
                for (const auto& entry : generated) {
                    lower_priority_exists =
                        lower_priority_exists ||
                        !pending_entry_is_current_present(
                            entry, current_view);
                }
                if (lower_priority_exists) {
                    expect(
                        !pending_entry_is_current_present(
                            generated[plan.eviction_index],
                            current_view),
                        "random current presentation preserves current work while lower priority exists");
                }
            }
        }
    }
}

void test_generation_and_stale_results() {
    using namespace policy;

    expect(next_generation(0) == 1, "first valid generation is one");
    expect(next_generation(41) == 42, "generation increments normally");
    expect(
        next_generation(std::numeric_limits<Generation>::max()) == 1,
        "generation wrap skips reserved zero");

    const auto unchanged =
        plan_generation_advance(8U, 12U, 4U, 8U, 12U);
    expect(
        !unchanged.cancel_pending &&
            unchanged.cancellation_generation == 4U,
        "reusing one artwork generation preserves current pending work");
    const auto view_only =
        plan_generation_advance(8U, 12U, 4U, 8U, 13U);
    expect(
        !view_only.cancel_pending &&
            view_only.view_generation == 13U &&
            view_only.cancellation_generation == 4U,
        "a view-only generation keeps useful pending artwork alive");
    const auto new_library =
        plan_generation_advance(8U, 13U, 4U, 9U, 14U);
    expect(
        new_library.cancel_pending &&
            new_library.library_generation == 9U &&
            new_library.view_generation == 14U &&
            new_library.cancellation_generation == 5U,
        "a library generation change still cancels incompatible pending work");

    const ArtworkKey key{
        77, SizeBucket{256, 256, 150}, 3};
    const RequestStamp request{key, 8, 12, 91};

    expect(
        classify_result(request, 8, 12, true, true, true, true) ==
            ResultDisposition::cache_and_present,
        "current valid result may enter cache and presentation");
    expect(
        classify_result(request, 8, 13, true, true, true, true) ==
            ResultDisposition::cache_only,
        "stale view generation can warm cache but cannot present");
    expect(
        classify_result(request, 8, 12, true, true, true, false) ==
            ResultDisposition::cache_only,
        "non-target current result is cached without presentation");
    expect(
        classify_result(request, 9, 12, true, true, true, true) ==
            ResultDisposition::discard,
        "stale library generation is discarded");
    expect(
        classify_result(request, 8, 12, false, true, true, true) ==
            ResultDisposition::discard,
        "destroyed owner rejects asynchronous completion");
    expect(
        classify_result(request, 8, 12, true, false, true, true) ==
            ResultDisposition::discard,
        "decode failure cannot enter cache");
    expect(
        classify_result(request, 8, 12, true, true, false, true) ==
            ResultDisposition::discard,
        "result for removed album is discarded");

    const ArtworkKey same = key;
    const ArtworkKey other_size{
        key.album_token, SizeBucket{512, 512, 150}, key.render_class};
    expect(same == key, "identical cache keys compare equal");
    expect(other_size != key, "size bucket participates in cache key");
}

void run_lru_scalability_profile() {
    using namespace policy;

    constexpr auto configured_default_entries = static_cast<std::size_t>(
        samuel::library_visualizer::configuration_policy::
            artwork_cache_entries.fallback);
    constexpr auto configured_maximum_entries = static_cast<std::size_t>(
        samuel::library_visualizer::configuration_policy::
            artwork_cache_entries.maximum);

    struct Result final {
        bool valid = true;
        double microseconds_per_pair = 0.0;
    };
    const auto measure = [](std::size_t entry_count,
                            std::uint64_t budget,
                            std::size_t iterations) {
        std::vector<ResidentEntryView> residents(entry_count);
        for (std::size_t index = 0U; index < entry_count; ++index) {
            residents[index] = {
                static_cast<std::uint64_t>(index + 1U),
                bytes_per_mebibyte / 2U,
                static_cast<std::uint64_t>(
                    (index * 48'271U) % entry_count),
                false};
        }
        Result result;
        const auto begin = std::chrono::steady_clock::now();
        for (std::size_t iteration = 0U;
             iteration < iterations;
             ++iteration) {
            const auto admission = plan_lru_admission(
                residents,
                bytes_per_mebibyte / 2U,
                budget,
                entry_count);
            const auto trim = plan_lru_trim(
                residents,
                budget,
                entry_count - 1U);
            result.valid =
                result.valid && admission.admit && trim.satisfied &&
                admission.eviction_indices.size() == 1U &&
                trim.eviction_indices.size() == 1U &&
                admission.eviction_indices.front() ==
                    trim.eviction_indices.front();
        }
        const auto elapsed = std::chrono::duration<double, std::micro>(
            std::chrono::steady_clock::now() - begin)
                                 .count();
        result.microseconds_per_pair =
            iterations == 0U ? 0.0 : elapsed / iterations;
        return result;
    };

    constexpr std::size_t default_iterations = 128U;
    constexpr std::size_t maximum_iterations = 32U;
    const auto defaults = measure(
        configured_default_entries, default_budget_bytes, default_iterations);
    const auto maximum = measure(
        configured_maximum_entries, maximum_budget_bytes, maximum_iterations);
    expect(
        defaults.valid && maximum.valid,
        "default and maximum LRU plans preserve exact deterministic victims");
    std::cout
        << "cache_lru_profile=default-and-maximum"
        << " default_entries=" << configured_default_entries
        << " maximum_entries=" << configured_maximum_entries
        << " default_plan_pairs=" << default_iterations
        << " maximum_plan_pairs=" << maximum_iterations
        << " default_us_per_pair=" << defaults.microseconds_per_pair
        << " maximum_us_per_pair=" << maximum.microseconds_per_pair
        << " status="
        << (defaults.valid && maximum.valid ? "pass" : "fail")
        << '\n';
}

} // namespace

int main() {
    test_budget_and_size_buckets();
    test_artwork_delivery_failure_recovery();
    test_4k_stage_artwork_bounds();
    test_lru_admission();
    test_lru_trim();
    test_pending_queue_admission();
    test_generation_and_stale_results();
    run_lru_scalability_profile();

    if (failures != 0) {
        std::cerr << failures << " of " << assertions
                  << " artwork cache policy assertions failed\n";
        return 1;
    }

    std::cout << "Passed " << assertions
              << " artwork cache policy assertions\n";
    return 0;
}
