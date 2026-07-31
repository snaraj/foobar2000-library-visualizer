// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace samuel::fb2kui::artwork_cache_policy {

inline constexpr std::uint64_t bytes_per_mebibyte = 1024ULL * 1024ULL;
inline constexpr std::uint64_t minimum_budget_bytes =
    16ULL * bytes_per_mebibyte;
inline constexpr std::uint64_t default_budget_bytes =
    192ULL * bytes_per_mebibyte;
inline constexpr std::uint64_t maximum_budget_bytes =
    1024ULL * bytes_per_mebibyte;

inline constexpr std::size_t minimum_entry_cap = 8;
inline constexpr std::size_t default_entry_cap = 2048;
inline constexpr std::size_t maximum_entry_cap = 8192;

inline constexpr std::size_t default_queue_cap = 96;

inline constexpr std::uint16_t minimum_dpi_percent = 50;
inline constexpr std::uint16_t default_dpi_percent = 100;
inline constexpr std::uint16_t maximum_dpi_percent = 400;
inline constexpr std::uint16_t dpi_bucket_step_percent = 25;

inline constexpr std::uint32_t maximum_pixel_extent = 2048;

constexpr std::uint64_t saturating_add(
    std::uint64_t left,
    std::uint64_t right) noexcept {
    return right > std::numeric_limits<std::uint64_t>::max() - left
               ? std::numeric_limits<std::uint64_t>::max()
               : left + right;
}

constexpr std::uint64_t saturating_multiply(
    std::uint64_t left,
    std::uint64_t right) noexcept {
    return left != 0 &&
                   right > std::numeric_limits<std::uint64_t>::max() / left
               ? std::numeric_limits<std::uint64_t>::max()
               : left * right;
}

constexpr std::size_t clamp_count(
    std::size_t value,
    std::size_t minimum,
    std::size_t maximum) noexcept {
    return value < minimum
               ? minimum
               : (value > maximum ? maximum : value);
}

constexpr std::uint64_t normalize_budget_bytes(
    std::uint64_t requested) noexcept {
    return requested < minimum_budget_bytes
               ? minimum_budget_bytes
               : (requested > maximum_budget_bytes
                      ? maximum_budget_bytes
                      : requested);
}

constexpr std::size_t normalize_entry_cap(std::size_t requested) noexcept {
    return clamp_count(
        requested, minimum_entry_cap, maximum_entry_cap);
}

inline std::uint16_t dpi_percent_bucket(double dpi_scale) noexcept {
    if (!std::isfinite(dpi_scale) || dpi_scale <= 0.0) {
        return default_dpi_percent;
    }

    const double raw_percent = dpi_scale * 100.0;
    if (raw_percent <= static_cast<double>(minimum_dpi_percent)) {
        return minimum_dpi_percent;
    }
    if (raw_percent >= static_cast<double>(maximum_dpi_percent)) {
        return maximum_dpi_percent;
    }

    const double bucket = std::ceil(
        raw_percent / static_cast<double>(dpi_bucket_step_percent));
    const auto percent = static_cast<std::uint32_t>(
        bucket * static_cast<double>(dpi_bucket_step_percent));
    return static_cast<std::uint16_t>(std::min<std::uint32_t>(
        maximum_dpi_percent,
        std::max<std::uint32_t>(minimum_dpi_percent, percent)));
}

constexpr std::uint32_t pixel_extent_bucket(
    std::uint64_t requested_pixels) noexcept {
    constexpr std::uint32_t buckets[]{
        32, 48, 64, 96, 128, 192, 256,
        384, 512, 768, 1024, 1536, maximum_pixel_extent};

    if (requested_pixels == 0) {
        return 0;
    }
    for (const auto bucket : buckets) {
        if (requested_pixels <= bucket) {
            return bucket;
        }
    }
    return maximum_pixel_extent;
}

struct SizeBucket {
    std::uint32_t pixel_width = 0;
    std::uint32_t pixel_height = 0;
    std::uint16_t dpi_percent = default_dpi_percent;

    constexpr bool valid() const noexcept {
        return pixel_width > 0 && pixel_height > 0;
    }

    friend constexpr bool operator==(
        const SizeBucket& left,
        const SizeBucket& right) noexcept {
        return left.pixel_width == right.pixel_width &&
               left.pixel_height == right.pixel_height &&
               left.dpi_percent == right.dpi_percent;
    }

    friend constexpr bool operator!=(
        const SizeBucket& left,
        const SizeBucket& right) noexcept {
        return !(left == right);
    }
};

inline SizeBucket make_size_bucket(
    double requested_width_dip,
    double requested_height_dip,
    double dpi_scale) noexcept {
    const auto dpi = dpi_percent_bucket(dpi_scale);
    if (!std::isfinite(requested_width_dip) ||
        !std::isfinite(requested_height_dip) ||
        requested_width_dip <= 0.0 ||
        requested_height_dip <= 0.0) {
        return {0, 0, dpi};
    }

    const double scale = static_cast<double>(dpi) / 100.0;
    const auto bounded_pixels = [scale](double dip) noexcept {
        const double maximum_dip_before_clamp =
            static_cast<double>(maximum_pixel_extent) / scale;
        if (dip >= maximum_dip_before_clamp) {
            return static_cast<std::uint64_t>(maximum_pixel_extent);
        }

        const double pixels = std::ceil(dip * scale);
        if (!std::isfinite(pixels) || pixels <= 0.0) {
            return std::uint64_t{0};
        }
        if (pixels >= static_cast<double>(maximum_pixel_extent)) {
            return static_cast<std::uint64_t>(maximum_pixel_extent);
        }
        return static_cast<std::uint64_t>(pixels);
    };

    return {
        pixel_extent_bucket(bounded_pixels(requested_width_dip)),
        pixel_extent_bucket(bounded_pixels(requested_height_dip)),
        dpi};
}

constexpr std::uint64_t estimated_argb_bytes(
    const SizeBucket& bucket) noexcept {
    if (!bucket.valid()) {
        return 0;
    }
    return saturating_multiply(
        saturating_multiply(bucket.pixel_width, bucket.pixel_height),
        4);
}

struct ArtworkKey {
    std::uint64_t album_token = 0;
    SizeBucket size{};
    std::uint8_t render_class = 0;

    friend constexpr bool operator==(
        const ArtworkKey& left,
        const ArtworkKey& right) noexcept {
        return left.album_token == right.album_token &&
               left.size == right.size &&
               left.render_class == right.render_class;
    }

    friend constexpr bool operator!=(
        const ArtworkKey& left,
        const ArtworkKey& right) noexcept {
        return !(left == right);
    }
};

struct ResidentEntryView {
    std::uint64_t stable_token = 0;
    std::uint64_t decoded_bytes = 0;
    std::uint64_t last_touch_sequence = 0;
    bool pinned = false;
};

struct EvictionPlan {
    bool admit = false;
    std::uint64_t resident_bytes_before = 0;
    std::uint64_t resident_bytes_after = 0;
    std::size_t resident_count_after = 0;
    std::vector<std::size_t> eviction_indices;
};

constexpr bool can_admit_without_eviction(
    std::uint64_t resident_bytes,
    std::size_t resident_count,
    std::uint64_t incoming_bytes,
    std::uint64_t requested_budget_bytes = default_budget_bytes,
    std::size_t requested_entry_cap = default_entry_cap) noexcept {
    const auto budget = normalize_budget_bytes(requested_budget_bytes);
    const auto entry_cap = normalize_entry_cap(requested_entry_cap);
    return incoming_bytes != 0U && incoming_bytes <= budget &&
           resident_count < entry_cap &&
           resident_bytes <= budget - incoming_bytes;
}

inline EvictionPlan plan_lru_admission(
    const std::vector<ResidentEntryView>& residents,
    std::uint64_t incoming_bytes,
    std::uint64_t requested_budget_bytes = default_budget_bytes,
    std::size_t requested_entry_cap = default_entry_cap) {
    EvictionPlan plan;
    const auto budget = normalize_budget_bytes(requested_budget_bytes);
    const auto entry_cap = normalize_entry_cap(requested_entry_cap);

    for (const auto& entry : residents) {
        plan.resident_bytes_before = saturating_add(
            plan.resident_bytes_before, entry.decoded_bytes);
    }
    plan.resident_bytes_after =
        saturating_add(plan.resident_bytes_before, incoming_bytes);
    plan.resident_count_after =
        residents.size() == std::numeric_limits<std::size_t>::max()
            ? residents.size()
            : residents.size() + 1;

    if (incoming_bytes == 0 || incoming_bytes > budget) {
        return plan;
    }

    std::vector<std::size_t> candidates;
    candidates.reserve(residents.size());
    for (std::size_t index = 0; index < residents.size(); ++index) {
        if (!residents[index].pinned) {
            candidates.push_back(index);
        }
    }
    std::stable_sort(
        candidates.begin(),
        candidates.end(),
        [&residents](std::size_t left, std::size_t right) noexcept {
            const auto& lhs = residents[left];
            const auto& rhs = residents[right];
            if (lhs.last_touch_sequence != rhs.last_touch_sequence) {
                return lhs.last_touch_sequence < rhs.last_touch_sequence;
            }
            if (lhs.stable_token != rhs.stable_token) {
                return lhs.stable_token < rhs.stable_token;
            }
            return left < right;
        });

    for (const auto index : candidates) {
        if (plan.resident_bytes_after <= budget &&
            plan.resident_count_after <= entry_cap) {
            break;
        }
        plan.eviction_indices.push_back(index);
        const auto bytes = residents[index].decoded_bytes;
        plan.resident_bytes_after =
            bytes > plan.resident_bytes_after
                ? 0
                : plan.resident_bytes_after - bytes;
        if (plan.resident_count_after > 0) {
            --plan.resident_count_after;
        }
    }

    plan.admit =
        plan.resident_bytes_after <= budget &&
        plan.resident_count_after <= entry_cap;
    if (!plan.admit) {
        // An impossible admission must be a no-op. The caller must not evict
        // useful entries for an image it cannot commit.
        plan.eviction_indices.clear();
        plan.resident_bytes_after = plan.resident_bytes_before;
        plan.resident_count_after = residents.size();
    }
    return plan;
}

struct TrimPlan {
    bool satisfied = false;
    std::uint64_t resident_bytes_before = 0U;
    std::uint64_t resident_bytes_after = 0U;
    std::size_t resident_count_after = 0U;
    std::vector<std::size_t> eviction_indices;
};

// Produces the complete deterministic trim in one LRU sort. Runtime applies
// these indices once, avoiding one full resident-map scan per victim.
inline TrimPlan plan_lru_trim(
    const std::vector<ResidentEntryView>& residents,
    std::uint64_t requested_budget_bytes = default_budget_bytes,
    std::size_t requested_entry_cap = default_entry_cap) {
    TrimPlan plan;
    const auto budget = normalize_budget_bytes(requested_budget_bytes);
    const auto entry_cap = normalize_entry_cap(requested_entry_cap);
    for (const auto& entry : residents) {
        plan.resident_bytes_before = saturating_add(
            plan.resident_bytes_before, entry.decoded_bytes);
    }
    plan.resident_bytes_after = plan.resident_bytes_before;
    plan.resident_count_after = residents.size();

    std::vector<std::size_t> candidates;
    candidates.reserve(residents.size());
    for (std::size_t index = 0U;
         index < residents.size();
         ++index) {
        if (!residents[index].pinned) {
            candidates.push_back(index);
        }
    }
    std::stable_sort(
        candidates.begin(),
        candidates.end(),
        [&residents](std::size_t left, std::size_t right) noexcept {
            const auto& lhs = residents[left];
            const auto& rhs = residents[right];
            if (lhs.last_touch_sequence != rhs.last_touch_sequence) {
                return lhs.last_touch_sequence <
                       rhs.last_touch_sequence;
            }
            if (lhs.stable_token != rhs.stable_token) {
                return lhs.stable_token < rhs.stable_token;
            }
            return left < right;
        });

    for (const auto index : candidates) {
        if (plan.resident_bytes_after <= budget &&
            plan.resident_count_after <= entry_cap) {
            break;
        }
        plan.eviction_indices.push_back(index);
        const auto bytes = residents[index].decoded_bytes;
        plan.resident_bytes_after =
            bytes > plan.resident_bytes_after
                ? 0U
                : plan.resident_bytes_after - bytes;
        if (plan.resident_count_after > 0U) {
            --plan.resident_count_after;
        }
    }
    plan.satisfied =
        plan.resident_bytes_after <= budget &&
        plan.resident_count_after <= entry_cap;
    return plan;
}

using Generation = std::uint64_t;

constexpr Generation next_generation(Generation current) noexcept {
    return current == std::numeric_limits<Generation>::max()
               ? Generation{1}
               : current + 1;
}

struct PendingEntryView {
    Generation view_generation = 0U;
    std::uint64_t request_sequence = 0U;
    bool present_on_completion = false;
};

inline constexpr std::size_t no_pending_victim =
    std::numeric_limits<std::size_t>::max();

constexpr bool pending_entry_is_current_present(
    const PendingEntryView& entry,
    Generation current_view_generation) noexcept {
    return entry.present_on_completion &&
           entry.view_generation == current_view_generation;
}

constexpr bool pending_entry_can_be_displaced(
    const PendingEntryView& entry,
    bool incoming_is_current_present) noexcept {
    // Speculative work may replace other speculative work, but it never
    // cancels a request that was submitted for presentation. A current
    // presentation request may replace any entry when the queue is full.
    return incoming_is_current_present ||
           !entry.present_on_completion;
}

constexpr bool pending_victim_precedes(
    const PendingEntryView& candidate,
    const PendingEntryView& incumbent,
    Generation current_view_generation,
    bool incoming_is_current_present) noexcept {
    const bool candidate_eligible =
        pending_entry_can_be_displaced(
            candidate, incoming_is_current_present);
    const bool incumbent_eligible =
        pending_entry_can_be_displaced(
            incumbent, incoming_is_current_present);
    if (candidate_eligible != incumbent_eligible) {
        return candidate_eligible;
    }
    if (!candidate_eligible) {
        return false;
    }

    if (incoming_is_current_present) {
        const bool candidate_current_present =
            pending_entry_is_current_present(
                candidate, current_view_generation);
        const bool incumbent_current_present =
            pending_entry_is_current_present(
                incumbent, current_view_generation);
        if (candidate_current_present != incumbent_current_present) {
            // Stale or speculative work yields before any current
            // presentation request.
            return !candidate_current_present;
        }
    }

    // Request sequences are monotonic for every live pending set. The lower
    // sequence is therefore the oldest eligible operation.
    return candidate.request_sequence <
           incumbent.request_sequence;
}

struct PendingAdmissionPlan {
    bool admit = false;
    std::size_t eviction_index = no_pending_victim;
};

inline PendingAdmissionPlan plan_pending_admission(
    const std::vector<PendingEntryView>& pending,
    Generation current_view_generation,
    bool incoming_is_current_present,
    std::size_t capacity = default_queue_cap) noexcept {
    if (capacity == 0U || pending.size() > capacity) {
        return {};
    }
    if (pending.size() < capacity) {
        return {true, no_pending_victim};
    }

    std::size_t victim = no_pending_victim;
    for (std::size_t index = 0U;
         index < pending.size();
         ++index) {
        if (!pending_entry_can_be_displaced(
                pending[index], incoming_is_current_present)) {
            continue;
        }
        if (victim == no_pending_victim ||
            pending_victim_precedes(
                pending[index],
                pending[victim],
                current_view_generation,
                incoming_is_current_present)) {
            victim = index;
        }
    }
    return victim == no_pending_victim
               ? PendingAdmissionPlan{}
               : PendingAdmissionPlan{true, victim};
}

struct GenerationAdvance {
    Generation library_generation = 0U;
    Generation view_generation = 0U;
    Generation cancellation_generation = 1U;
    bool cancel_pending = false;
};

constexpr GenerationAdvance plan_generation_advance(
    Generation current_library_generation,
    Generation current_view_generation,
    Generation current_cancellation_generation,
    Generation requested_library_generation,
    Generation requested_view_generation) noexcept {
    (void)current_view_generation;
    const bool library_changed =
        current_library_generation != requested_library_generation;
    return {
        requested_library_generation,
        requested_view_generation,
        library_changed
            ? next_generation(current_cancellation_generation)
            : current_cancellation_generation,
        library_changed};
}

struct RequestStamp {
    ArtworkKey key{};
    Generation library_generation = 0;
    Generation view_generation = 0;
    std::uint64_t request_sequence = 0;
};

enum class ResultDisposition : std::uint8_t {
    discard = 0,
    cache_only = 1,
    cache_and_present = 2,
};

constexpr ResultDisposition classify_result(
    const RequestStamp& request,
    Generation current_library_generation,
    Generation current_view_generation,
    bool owner_alive,
    bool decode_succeeded,
    bool key_still_exists,
    bool key_is_current_present_target) noexcept {
    if (!owner_alive || !decode_succeeded || !key_still_exists ||
        request.library_generation != current_library_generation) {
        return ResultDisposition::discard;
    }
    if (request.view_generation == current_view_generation &&
        key_is_current_present_target) {
        return ResultDisposition::cache_and_present;
    }
    return ResultDisposition::cache_only;
}

} // namespace samuel::fb2kui::artwork_cache_policy
