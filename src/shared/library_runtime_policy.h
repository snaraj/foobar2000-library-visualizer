// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include "library_types.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace samuel::library_visualizer::runtime_policy {

// Keep each synchronous SDK database call short enough that a superseding
// library generation can observe cancellation between calls. The worker still
// covers the full bounded input and publishes only after every window is
// complete.
inline constexpr std::size_t metadata_query_batch_size = 4096U;
inline constexpr std::size_t max_runtime_source_handles = 1'000'000U;
inline constexpr std::size_t max_runtime_unique_albums =
    max_library_albums;
inline constexpr std::size_t max_runtime_album_tracks = 256U;

constexpr bool source_handle_count_within_limit(
    std::size_t count) noexcept {
    return count <= max_runtime_source_handles;
}

// Counts are supplied before inserting the next unique item. Exact-cap
// generations remain valid; the first item beyond a cap rejects the entire
// replacement generation rather than publishing a coherent-looking prefix.
constexpr bool can_add_unique_album(
    std::size_t current_count) noexcept {
    return current_count < max_runtime_unique_albums;
}

constexpr bool can_add_album_track(
    std::size_t current_count) noexcept {
    return current_count < max_runtime_album_tracks;
}

// A rejected replacement is visible state, even though the previous coherent
// library remains usable. Only publication of the latest requested generation
// clears that state; view/search projections over the retained generation do
// not hide it.
constexpr bool refresh_unavailable_after_build(
    bool currently_unavailable,
    bool replacement_failed) noexcept {
    return currently_unavailable || replacement_failed;
}

constexpr bool refresh_unavailable_after_publish(
    bool currently_unavailable,
    std::uint64_t published_generation,
    std::uint64_t requested_generation) noexcept {
    return currently_unavailable &&
           (published_generation == 0U ||
            published_generation != requested_generation);
}

struct MetadataQueryBatch final {
    std::size_t begin = 0U;
    std::size_t count = 0U;
};

constexpr MetadataQueryBatch metadata_query_batch(
    std::size_t total,
    std::size_t begin) noexcept {
    if (begin >= total) {
        return {total, 0U};
    }
    const auto remaining = total - begin;
    return {
        begin,
        remaining < metadata_query_batch_size
            ? remaining
            : metadata_query_batch_size};
}

enum class GroupKind {
    musicbrainz_release,
    tagged_release,
    folder_fallback,
    single_track,
};

struct Identity {
    std::wstring release_id;
    std::wstring album;
    std::wstring artist;
    std::wstring year;
    std::wstring parent;
    std::wstring track_key;
};

struct GroupKey {
    GroupKind kind = GroupKind::single_track;
    std::wstring value;
};

// metadb_v2::queryMulti() may return records in a different order than the
// requested handles. A generation is authoritative only after exactly one
// usable database record has arrived for every bounded input index. This also
// distinguishes a valid-but-empty record (an intentionally untagged item)
// from an unavailable record; the latter must never be folded into a partial
// folder group beside warmed, correctly tagged siblings.
class MetadataBatchCoverage final {
public:
    explicit MetadataBatchCoverage(std::size_t expected)
        : seen_(expected, 0U) {}

    bool accept(
        std::size_t index,
        bool record_available) noexcept {
        if (invalid_ || !record_available ||
            index >= seen_.size() || seen_[index] != 0U) {
            invalid_ = true;
            return false;
        }
        seen_[index] = 1U;
        ++received_;
        return true;
    }

    void invalidate() noexcept {
        invalid_ = true;
    }

    bool complete() const noexcept {
        return !invalid_ && received_ == seen_.size();
    }

    std::size_t expected() const noexcept {
        return seen_.size();
    }

    std::size_t received() const noexcept {
        return received_;
    }

private:
    std::vector<std::uint8_t> seen_;
    std::size_t received_ = 0U;
    bool invalid_ = false;
};

// Coverage records callback arrival; this seam defines the only permitted
// consumption order. queryMulti() may invoke callbacks out of request order,
// but caps and display-field precedence must remain deterministic.
template <typename Visitor>
bool visit_complete_batch_in_source_order(
    const MetadataBatchCoverage& coverage,
    std::size_t source_begin,
    Visitor&& visitor) {
    if (!coverage.complete()) {
        return false;
    }
    for (std::size_t local_index = 0U;
         local_index < coverage.expected();
         ++local_index) {
        if (!visitor(
                local_index,
                source_begin + local_index)) {
            return false;
        }
    }
    return true;
}

constexpr bool is_hex(wchar_t value) noexcept {
    return (value >= L'0' && value <= L'9') ||
           (value >= L'a' && value <= L'f') ||
           (value >= L'A' && value <= L'F');
}

constexpr bool is_valid_musicbrainz_release_id(
    std::wstring_view value) noexcept {
    if (value.size() != 36U) {
        return false;
    }
    for (std::size_t index = 0U; index < value.size(); ++index) {
        const bool separator =
            index == 8U || index == 13U ||
            index == 18U || index == 23U;
        if (separator ? value[index] != L'-'
                      : !is_hex(value[index])) {
            return false;
        }
    }
    return true;
}

inline GroupKey make_group_key(const Identity& value) {
    if (is_valid_musicbrainz_release_id(value.release_id)) {
        return {
            GroupKind::musicbrainz_release,
            L"mbid:" + value.release_id};
    }
    if (!value.album.empty() && !value.artist.empty()) {
        return {
            GroupKind::tagged_release,
            L"tags:" + value.artist + L"\x1F" +
                value.album + L"\x1F" + value.year};
    }
    if (!value.parent.empty()) {
        return {
            GroupKind::folder_fallback,
            L"folder:" + value.parent};
    }
    return {
        GroupKind::single_track,
        L"track:" + value.track_key};
}

constexpr std::uint64_t fnv1a64(
    std::wstring_view value) noexcept {
    std::uint64_t hash = 14695981039346656037ULL;
    for (const auto character : value) {
        const auto bits = static_cast<std::uint32_t>(character);
        hash ^= bits & 0xFFU;
        hash *= 1099511628211ULL;
        hash ^= (bits >> 8U) & 0xFFU;
        hash *= 1099511628211ULL;
        hash ^= (bits >> 16U) & 0xFFU;
        hash *= 1099511628211ULL;
        hash ^= (bits >> 24U) & 0xFFU;
        hash *= 1099511628211ULL;
    }
    return hash == 0U ? 1U : hash;
}

constexpr std::uint64_t collision_candidate(
    std::uint64_t base,
    std::uint64_t attempt) noexcept {
    std::uint64_t value =
        base + 0x9E3779B97F4A7C15ULL * attempt;
    value = (value ^ (value >> 30U)) *
            0xBF58476D1CE4E5B9ULL;
    value = (value ^ (value >> 27U)) *
            0x94D049BB133111EBULL;
    value ^= value >> 31U;
    return value == 0U ? 1U : value;
}

} // namespace samuel::library_visualizer::runtime_policy
