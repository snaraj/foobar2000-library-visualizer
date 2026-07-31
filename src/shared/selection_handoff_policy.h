// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include <array>
#include <cstddef>

namespace samuel::library_visualizer::selection_handoff_policy {

// RuntimeAlbum materialization already caps and sorts each release at this
// boundary. Keep the shared-selection handoff independently bounded so a
// future producer regression cannot turn a settled UI commit into unbounded
// main-thread work.
inline constexpr std::size_t max_published_album_tracks = 256U;

struct AlbumSelectionPlan {
    std::array<std::size_t, max_published_album_tracks> source_indices{};
    std::size_t count = 0U;
    std::size_t examined_count = 0U;
    bool input_truncated = false;

    constexpr bool empty() const noexcept {
        return count == 0U;
    }
};

// Preserve the producer's stable disc/track order while filtering invalid or
// duplicate identities. The fixed-size plan performs no allocation and
// examines at most max_published_album_tracks inputs. RuntimeAlbum currently
// guarantees a valid, unique list no larger than that bound; the extra checks
// keep publication safe if malformed state reaches this boundary.
template <typename IsValid, typename SameIdentity>
constexpr AlbumSelectionPlan make_album_selection_plan(
    std::size_t input_count,
    IsValid&& is_valid,
    SameIdentity&& same_identity) noexcept {
    AlbumSelectionPlan plan;
    plan.examined_count =
        input_count < max_published_album_tracks
            ? input_count
            : max_published_album_tracks;
    plan.input_truncated =
        input_count > max_published_album_tracks;

    for (std::size_t source = 0U;
         source < plan.examined_count;
         ++source) {
        if (!is_valid(source)) {
            continue;
        }
        bool duplicate = false;
        for (std::size_t prior = 0U;
             prior < plan.count;
             ++prior) {
            if (same_identity(
                    source, plan.source_indices[prior])) {
                duplicate = true;
                break;
            }
        }
        if (!duplicate) {
            plan.source_indices[plan.count++] = source;
        }
    }
    return plan;
}

// The foobar2000 SDK only permits a media-library viewer to publish the
// shared selection while it owns a ui_selection_holder. A valid local row is
// not enough: publishing while unfocused would violate the holder lifetime
// contract and can steal another viewer's selection.
constexpr bool can_publish(
    bool owns_selection_holder,
    bool has_selected_album,
    bool has_publishable_tracks) noexcept {
    return owns_selection_holder && has_selected_album &&
           has_publishable_tracks;
}

// Acquiring focus transfers shared-selection ownership to this viewer. The
// currently highlighted album must be re-published at that boundary even
// when the row itself did not change. Otherwise consumers can retain the
// selection from the previously focused playlist/library viewer.
constexpr bool should_republish_on_focus(
    bool acquired_selection_holder,
    bool has_selected_album) noexcept {
    return acquired_selection_holder && has_selected_album;
}

} // namespace samuel::library_visualizer::selection_handoff_policy
