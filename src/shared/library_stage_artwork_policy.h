// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include <cstdint>

namespace samuel::library_visualizer::stage_artwork_policy {

// Identity of one decoded foreground stage owner. The library generation is
// deliberately part of the authority even though the artwork-cache key is
// reusable across compatible view generations.
struct OwnerKey final {
    std::uint64_t library_generation = 0U;
    std::uint64_t album_token = 0U;
    std::uint32_t pixel_width = 0U;
    std::uint32_t pixel_height = 0U;
    std::uint16_t dpi_percent = 0U;
    std::uint8_t render_class = 0U;

    constexpr bool valid() const noexcept {
        return library_generation != 0U &&
               album_token != 0U &&
               pixel_width != 0U &&
               pixel_height != 0U &&
               dpi_percent != 0U &&
               render_class == 0U;
    }

    friend constexpr bool operator==(
        const OwnerKey& left,
        const OwnerKey& right) noexcept {
        return left.library_generation == right.library_generation &&
               left.album_token == right.album_token &&
               left.pixel_width == right.pixel_width &&
               left.pixel_height == right.pixel_height &&
               left.dpi_percent == right.dpi_percent &&
               left.render_class == right.render_class;
    }

    friend constexpr bool operator!=(
        const OwnerKey& left,
        const OwnerKey& right) noexcept {
        return !(left == right);
    }
};

constexpr bool same_library_authority(
    const OwnerKey& left,
    const OwnerKey& right) noexcept {
    return left.valid() && right.valid() &&
           left.library_generation == right.library_generation;
}

enum class DisplaySource : std::uint8_t {
    none = 0U,
    exact = 1U,
    retained = 2U,
};

struct DisplayPlan final {
    DisplaySource source = DisplaySource::none;
    OwnerKey presented_owner{};
    bool adopt_exact_owner = false;
    bool clear_retained_owner = false;

    constexpr bool has_owner() const noexcept {
        return source != DisplaySource::none &&
               presented_owner.valid();
    }
};

// An exact current owner always wins. While that owner is asynchronous, Single
// Cover may retain exactly one coherent owner from the same authoritative
// library, including across selection or size-bucket changes. Library changes,
// invalid targets, and leaving Single Cover reject it immediately.
constexpr DisplayPlan plan(
    const OwnerKey& target,
    const OwnerKey& exact_candidate,
    bool exact_owner_available,
    const OwnerKey& retained,
    bool retained_owner_available,
    bool single_cover_active) noexcept {
    if (!single_cover_active || !target.valid()) {
        return {
            DisplaySource::none,
            {},
            false,
            retained_owner_available};
    }

    if (exact_owner_available && exact_candidate == target) {
        return {
            DisplaySource::exact,
            exact_candidate,
            !retained_owner_available ||
                retained != exact_candidate,
            false};
    }

    if (retained_owner_available &&
        same_library_authority(retained, target)) {
        return {
            DisplaySource::retained,
            retained,
            false,
            false};
    }

    return {
        DisplaySource::none,
        {},
        false,
        retained_owner_available};
}

} // namespace samuel::library_visualizer::stage_artwork_policy
