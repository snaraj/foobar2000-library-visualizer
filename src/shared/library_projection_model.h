// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include "library_model.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <limits>
#include <string>
#include <unordered_map>

namespace samuel::library_visualizer {

constexpr std::uint64_t next_projection_generation(
    std::uint64_t current) noexcept {
    return current == std::numeric_limits<std::uint64_t>::max()
               ? 1U
               : current + 1U;
}

struct ProjectionRequestPlan {
    std::uint64_t generation = 0U;
    bool start_now = false;
    bool cancel_running = false;
    bool restart_after_completion = false;
};

constexpr ProjectionRequestPlan plan_projection_request(
    std::uint64_t current_generation,
    bool job_running) noexcept {
    return {
        next_projection_generation(current_generation),
        !job_running,
        job_running,
        job_running};
}

constexpr bool can_publish_projection(
    std::uint64_t completed_generation,
    std::uint64_t requested_generation,
    bool owner_alive,
    bool bundle_complete) noexcept {
    return owner_alive && bundle_complete &&
           completed_generation == requested_generation;
}

// The full-library order and token index change only when the immutable
// snapshot, view, or sort direction changes. Keep them in a separately shared
// state so search edits do not rebuild and re-index every album.
struct FullProjectionState final {
    std::shared_ptr<const LibrarySnapshot> snapshot;
    LibraryViewMode view_mode = LibraryViewMode::artist_album_year;
    SortDirection direction = SortDirection::ascending;
    QueryResult full_projection;
    std::unordered_map<std::uint64_t, std::size_t>
        full_token_to_row;
};

// A complete, immutable projection publication. Construction is worker-only
// for filtered searches; an empty-search bundle can be published immediately
// from an already complete FullProjectionState without any library scan.
struct ProjectionBundle final {
    std::uint64_t generation = 0U;
    std::shared_ptr<const FullProjectionState> full_state;
    std::wstring search_text;
    QueryResult filtered_projection;
    std::unordered_map<std::uint64_t, std::size_t>
        filtered_token_to_row;
    bool filtered = false;

    const std::shared_ptr<const LibrarySnapshot>& snapshot() const noexcept {
        return full_state->snapshot;
    }

    LibraryViewMode view_mode() const noexcept {
        return full_state->view_mode;
    }

    SortDirection direction() const noexcept {
        return full_state->direction;
    }

    const QueryResult& full_projection() const noexcept {
        return full_state->full_projection;
    }

    const std::unordered_map<std::uint64_t, std::size_t>&
    full_token_to_row() const noexcept {
        return full_state->full_token_to_row;
    }

    const QueryResult& active_projection() const noexcept {
        return filtered ? filtered_projection
                        : full_state->full_projection;
    }

    const std::unordered_map<std::uint64_t, std::size_t>&
    active_token_to_row() const noexcept {
        return filtered ? filtered_token_to_row
                        : full_state->full_token_to_row;
    }
};

// Returns null on cancellation, allocation failure, or a failed query/map.
std::shared_ptr<const FullProjectionState> build_full_projection_state(
    std::shared_ptr<const LibrarySnapshot> snapshot,
    LibraryViewMode view_mode,
    SortDirection direction,
    const std::atomic_bool* cancelled = nullptr) noexcept;

// Builds only the query-dependent part. In particular, an empty search is
// O(1) with respect to library size and reuses the full state by identity.
std::shared_ptr<const ProjectionBundle> build_projection_bundle(
    std::shared_ptr<const FullProjectionState> full_state,
    std::uint64_t generation,
    std::wstring search_text,
    const std::atomic_bool* cancelled = nullptr) noexcept;

} // namespace samuel::library_visualizer
