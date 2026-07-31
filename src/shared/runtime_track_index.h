// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <unordered_map>

namespace samuel::library_visualizer {

// Immutable-after-publication lookup built alongside RuntimeLibrary on the
// CPU worker. Keeping the index here prevents the UI commit callback from
// walking and hashing as many as one million retained track handles.
class RuntimeTrackIndex final {
public:
    static constexpr std::size_t no_album =
        std::numeric_limits<std::size_t>::max();
    static constexpr std::size_t max_entries = 1'000'000U;

    bool reset(
        std::uint64_t generation,
        std::size_t reserve_hint) noexcept {
        values_.clear();
        generation_ = generation;
        complete_ = false;
        if (generation == 0U) {
            return false;
        }
        try {
            values_.reserve(
                std::min(reserve_hint, max_entries));
            return true;
        } catch (...) {
            discard();
            return false;
        }
    }

    bool insert(
        std::uintptr_t track_identity,
        std::size_t album_index) noexcept {
        if (generation_ == 0U || complete_ ||
            track_identity == 0U || album_index == no_album) {
            return false;
        }
        const auto existing = values_.find(track_identity);
        if (existing != values_.end()) {
            // Preserve the first deterministic album mapping, matching the
            // previous UI-built index when a hostile source repeats a handle.
            return true;
        }
        if (values_.size() >= max_entries) {
            return false;
        }
        try {
            values_.emplace(track_identity, album_index);
            return true;
        } catch (...) {
            return false;
        }
    }

    void mark_complete() noexcept {
        complete_ = generation_ != 0U;
    }

    void discard() noexcept {
        values_.clear();
        generation_ = 0U;
        complete_ = false;
    }

    bool current_for(std::uint64_t generation) const noexcept {
        return complete_ && generation != 0U &&
               generation_ == generation;
    }

    std::size_t find(std::uintptr_t track_identity) const noexcept {
        if (!complete_ || track_identity == 0U) {
            return no_album;
        }
        const auto found = values_.find(track_identity);
        return found == values_.end()
                   ? no_album
                   : found->second;
    }

    std::size_t size() const noexcept {
        return values_.size();
    }

private:
    std::unordered_map<std::uintptr_t, std::size_t> values_;
    std::uint64_t generation_ = 0U;
    bool complete_ = false;
};

} // namespace samuel::library_visualizer
