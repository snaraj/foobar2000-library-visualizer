// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace samuel::library_visualizer::gpu_artwork_frame_index {

// A panel owns one instance and resets it at frame boundaries. All storage is
// fixed in the object: admission, row/class lookup, bitmap revision
// canonicalization, and unique-bitmap preflight remain bounded and cannot
// allocate in WM_PAINT.
template <std::size_t MaxEntries>
class GpuArtworkFrameIndex final {
    static_assert(MaxEntries > 0U);
    static_assert(MaxEntries <= 65536U);

    static constexpr std::size_t next_power_of_two(
        std::size_t value) noexcept {
        std::size_t result = 1U;
        while (result < value) {
            result <<= 1U;
        }
        return result;
    }

public:
    static constexpr std::size_t max_entries = MaxEntries;
    static constexpr std::size_t table_capacity =
        next_power_of_two(MaxEntries * 2U);
    static constexpr std::size_t max_probe_count =
        table_capacity;

    GpuArtworkFrameIndex() noexcept = default;

    GpuArtworkFrameIndex(
        const GpuArtworkFrameIndex&) = delete;
    GpuArtworkFrameIndex& operator=(
        const GpuArtworkFrameIndex&) = delete;

    void reset() noexcept {
        entry_count_ = 0U;
        unique_bitmap_revision_count_ = 0U;
        if (epoch_ ==
            (std::numeric_limits<std::uint32_t>::max)()) {
            for (auto& slot : row_slots_) {
                slot.epoch = 0U;
            }
            for (auto& slot : bitmap_slots_) {
                slot.epoch = 0U;
            }
            for (auto& slot : revision_slots_) {
                slot.epoch = 0U;
            }
            epoch_ = 1U;
        } else {
            ++epoch_;
        }
    }

    bool find_row_class(
        std::size_t row,
        std::uint8_t render_class,
        std::size_t& entry_index) const noexcept {
        bool found = false;
        const auto slot_index =
            row_slot(row, render_class, found);
        if (!found || slot_index == no_slot) {
            return false;
        }
        entry_index = row_slots_[slot_index].entry_index;
        return true;
    }

    std::uint64_t canonical_revision(
        const void* bitmap,
        std::uint64_t proposed_revision) const noexcept {
        if (!bitmap) {
            return proposed_revision;
        }
        bool found = false;
        const auto slot_index = bitmap_slot(bitmap, found);
        return found && slot_index != no_slot
                   ? bitmap_slots_[slot_index].revision
                   : proposed_revision;
    }

    // Commits indexes only after the caller has successfully appended the
    // corresponding vector entry. All three insertion locations are resolved
    // before any slot is changed, so rejection cannot leave partial state.
    bool insert(
        std::size_t row,
        std::uint8_t render_class,
        const void* bitmap,
        std::uint64_t revision,
        std::size_t entry_index,
        bool& first_bitmap_revision) noexcept {
        first_bitmap_revision = false;
        if (!bitmap || entry_count_ >= MaxEntries ||
            entry_index != entry_count_) {
            return false;
        }

        bool row_found = false;
        const auto row_index =
            row_slot(row, render_class, row_found);
        if (row_found || row_index == no_slot) {
            return false;
        }

        bool bitmap_found = false;
        const auto bitmap_index =
            bitmap_slot(bitmap, bitmap_found);
        if (bitmap_index == no_slot ||
            (bitmap_found &&
             bitmap_slots_[bitmap_index].revision != revision)) {
            return false;
        }

        bool revision_found = false;
        const auto revision_index =
            revision_slot(bitmap, revision, revision_found);
        if (revision_index == no_slot) {
            return false;
        }

        auto& row_value = row_slots_[row_index];
        row_value.epoch = epoch_;
        row_value.row = row;
        row_value.render_class = render_class;
        row_value.entry_index = entry_index;

        if (!bitmap_found) {
            auto& bitmap_value = bitmap_slots_[bitmap_index];
            bitmap_value.epoch = epoch_;
            bitmap_value.bitmap = bitmap;
            bitmap_value.revision = revision;
        }

        if (!revision_found) {
            auto& revision_value =
                revision_slots_[revision_index];
            revision_value.epoch = epoch_;
            revision_value.bitmap = bitmap;
            revision_value.revision = revision;
            revision_value.entry_index = entry_index;
            ++unique_bitmap_revision_count_;
            first_bitmap_revision = true;
        }
        ++entry_count_;
        return true;
    }

    bool contains_bitmap_revision(
        const void* bitmap,
        std::uint64_t revision,
        std::size_t& first_entry_index) const noexcept {
        if (!bitmap) {
            return false;
        }
        bool found = false;
        const auto slot_index =
            revision_slot(bitmap, revision, found);
        if (!found || slot_index == no_slot) {
            return false;
        }
        first_entry_index =
            revision_slots_[slot_index].entry_index;
        return true;
    }

    std::size_t entry_count() const noexcept {
        return entry_count_;
    }

    std::size_t unique_bitmap_revision_count() const noexcept {
        return unique_bitmap_revision_count_;
    }

private:
    struct RowSlot final {
        std::uint32_t epoch = 0U;
        std::size_t row = 0U;
        std::uint8_t render_class = 0U;
        std::size_t entry_index = 0U;
    };

    struct BitmapSlot final {
        std::uint32_t epoch = 0U;
        const void* bitmap = nullptr;
        std::uint64_t revision = 0U;
    };

    struct RevisionSlot final {
        std::uint32_t epoch = 0U;
        const void* bitmap = nullptr;
        std::uint64_t revision = 0U;
        std::size_t entry_index = 0U;
    };

    static constexpr std::size_t no_slot =
        (std::numeric_limits<std::size_t>::max)();
    static constexpr std::size_t table_mask =
        table_capacity - 1U;

    static std::uint64_t mix64(
        std::uint64_t value) noexcept {
        value ^= value >> 30U;
        value *= 0xBF58476D1CE4E5B9ULL;
        value ^= value >> 27U;
        value *= 0x94D049BB133111EBULL;
        value ^= value >> 31U;
        return value;
    }

    static std::uint64_t pointer_bits(
        const void* value) noexcept {
        return static_cast<std::uint64_t>(
            reinterpret_cast<std::uintptr_t>(value));
    }

    std::size_t row_slot(
        std::size_t row,
        std::uint8_t render_class,
        bool& found) const noexcept {
        auto slot_index = static_cast<std::size_t>(
            mix64(
                static_cast<std::uint64_t>(row) ^
                (static_cast<std::uint64_t>(render_class) << 56U)) &
            table_mask);
        for (std::size_t probe = 0U;
             probe < table_capacity;
             ++probe) {
            const auto& slot = row_slots_[slot_index];
            if (slot.epoch != epoch_) {
                found = false;
                return slot_index;
            }
            if (slot.row == row &&
                slot.render_class == render_class) {
                found = true;
                return slot_index;
            }
            slot_index = (slot_index + 1U) & table_mask;
        }
        found = false;
        return no_slot;
    }

    std::size_t bitmap_slot(
        const void* bitmap,
        bool& found) const noexcept {
        auto slot_index = static_cast<std::size_t>(
            mix64(pointer_bits(bitmap)) & table_mask);
        for (std::size_t probe = 0U;
             probe < table_capacity;
             ++probe) {
            const auto& slot = bitmap_slots_[slot_index];
            if (slot.epoch != epoch_) {
                found = false;
                return slot_index;
            }
            if (slot.bitmap == bitmap) {
                found = true;
                return slot_index;
            }
            slot_index = (slot_index + 1U) & table_mask;
        }
        found = false;
        return no_slot;
    }

    std::size_t revision_slot(
        const void* bitmap,
        std::uint64_t revision,
        bool& found) const noexcept {
        auto slot_index = static_cast<std::size_t>(
            mix64(
                pointer_bits(bitmap) ^
                mix64(revision + 0x9E3779B97F4A7C15ULL)) &
            table_mask);
        for (std::size_t probe = 0U;
             probe < table_capacity;
             ++probe) {
            const auto& slot = revision_slots_[slot_index];
            if (slot.epoch != epoch_) {
                found = false;
                return slot_index;
            }
            if (slot.bitmap == bitmap &&
                slot.revision == revision) {
                found = true;
                return slot_index;
            }
            slot_index = (slot_index + 1U) & table_mask;
        }
        found = false;
        return no_slot;
    }

    std::array<RowSlot, table_capacity> row_slots_{};
    std::array<BitmapSlot, table_capacity> bitmap_slots_{};
    std::array<RevisionSlot, table_capacity> revision_slots_{};
    std::size_t entry_count_ = 0U;
    std::size_t unique_bitmap_revision_count_ = 0U;
    std::uint32_t epoch_ = 1U;
};

} // namespace samuel::library_visualizer::gpu_artwork_frame_index
