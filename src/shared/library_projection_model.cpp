// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#include "library_projection_model.h"

#include "library_interaction_performance_policy.h"

#include <utility>

namespace samuel::library_visualizer {

namespace {

bool cancelled(const std::atomic_bool* value) noexcept {
    return value && value->load(std::memory_order_relaxed);
}

bool build_token_index(
    const LibrarySnapshot& snapshot,
    const QueryResult& projection,
    std::unordered_map<std::uint64_t, std::size_t>& output,
    const std::atomic_bool* cancel) {
    output.clear();
    output.reserve(projection.album_indices.size());
    for (std::size_t row = 0U;
         row < projection.album_indices.size();
         ++row) {
        if ((row & 0x3FU) == 0U && cancelled(cancel)) {
            return false;
        }
        const auto* album =
            snapshot.album(projection.album_indices[row]);
        if (!album ||
            !output.emplace(album->stable_id, row).second) {
            return false;
        }
    }
    return !cancelled(cancel);
}

} // namespace

std::shared_ptr<const FullProjectionState> build_full_projection_state(
    std::shared_ptr<const LibrarySnapshot> snapshot,
    LibraryViewMode view_mode,
    SortDirection direction,
    const std::atomic_bool* cancel) noexcept {
    try {
        if (!snapshot || cancelled(cancel)) {
            return {};
        }

        auto state = std::make_shared<FullProjectionState>();
        state->snapshot = std::move(snapshot);
        state->view_mode = view_mode;
        state->direction = direction;

        LibraryQuery full_query;
        full_query.view_mode = view_mode;
        full_query.direction = direction;
        state->full_projection =
            state->snapshot->query(full_query, cancel);
        if (state->full_projection.failed ||
            !build_token_index(
                *state->snapshot,
                state->full_projection,
                state->full_token_to_row,
                cancel)) {
            return {};
        }

        return cancelled(cancel)
                   ? std::shared_ptr<const FullProjectionState>{}
                   : std::move(state);
    } catch (...) {
        return {};
    }
}

std::shared_ptr<const ProjectionBundle> build_projection_bundle(
    std::shared_ptr<const FullProjectionState> full_state,
    std::uint64_t generation,
    std::wstring search_text,
    const std::atomic_bool* cancel) noexcept {
    try {
        if (!full_state || !full_state->snapshot ||
            full_state->full_projection.failed ||
            cancelled(cancel)) {
            return {};
        }

        auto bundle = std::make_shared<ProjectionBundle>();
        bundle->generation = generation;
        bundle->full_state = std::move(full_state);
        bundle->search_text = std::move(search_text);
        bundle->filtered =
            !interaction_performance_policy::
                normalized_query_empty(bundle->search_text);
        if (bundle->filtered) {
            LibraryQuery filtered_query;
            filtered_query.view_mode =
                bundle->full_state->view_mode;
            filtered_query.direction =
                bundle->full_state->direction;
            filtered_query.search_text = bundle->search_text;
            bundle->filtered_projection =
                bundle->full_state->snapshot->query(
                    filtered_query, cancel);
            if (bundle->filtered_projection.failed ||
                !build_token_index(
                    *bundle->full_state->snapshot,
                    bundle->filtered_projection,
                    bundle->filtered_token_to_row,
                    cancel)) {
                return {};
            }
        }

        return cancelled(cancel)
                   ? std::shared_ptr<const ProjectionBundle>{}
                   : std::move(bundle);
    } catch (...) {
        return {};
    }
}

} // namespace samuel::library_visualizer
