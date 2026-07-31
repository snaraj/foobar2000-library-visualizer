// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include "library_configuration.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace samuel::library_visualizer::configuration_codec {

namespace detail {

inline void append_i32(
    std::vector<std::uint8_t>& output,
    std::int32_t value) {
    std::uint32_t bits = 0;
    static_assert(sizeof(bits) == sizeof(value));
    std::memcpy(&bits, &value, sizeof(bits));
    output.push_back(static_cast<std::uint8_t>(bits & 0xFFU));
    output.push_back(static_cast<std::uint8_t>((bits >> 8U) & 0xFFU));
    output.push_back(static_cast<std::uint8_t>((bits >> 16U) & 0xFFU));
    output.push_back(static_cast<std::uint8_t>((bits >> 24U) & 0xFFU));
}

inline void append_u32(
    std::vector<std::uint8_t>& output,
    std::uint32_t value) {
    output.push_back(static_cast<std::uint8_t>(value & 0xFFU));
    output.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xFFU));
    output.push_back(static_cast<std::uint8_t>((value >> 16U) & 0xFFU));
    output.push_back(static_cast<std::uint8_t>((value >> 24U) & 0xFFU));
}

class Cursor {
public:
    Cursor(const std::uint8_t* data, std::size_t size) noexcept
        : data_(data), remaining_(size) {}

    bool read_i32(std::int32_t& value) noexcept {
        if (!data_ || remaining_ < 4U) {
            return false;
        }
        const std::uint32_t bits =
            static_cast<std::uint32_t>(data_[0]) |
            (static_cast<std::uint32_t>(data_[1]) << 8U) |
            (static_cast<std::uint32_t>(data_[2]) << 16U) |
            (static_cast<std::uint32_t>(data_[3]) << 24U);
        std::memcpy(&value, &bits, sizeof(value));
        data_ += 4U;
        remaining_ -= 4U;
        return true;
    }

    bool read_u32(std::uint32_t& value) noexcept {
        if (!data_ || remaining_ < 4U) {
            return false;
        }
        value = static_cast<std::uint32_t>(data_[0]) |
                (static_cast<std::uint32_t>(data_[1]) << 8U) |
                (static_cast<std::uint32_t>(data_[2]) << 16U) |
                (static_cast<std::uint32_t>(data_[3]) << 24U);
        data_ += 4U;
        remaining_ -= 4U;
        return true;
    }

    bool read_string(
        std::string& value,
        std::size_t maximum) noexcept {
        std::uint32_t length = 0U;
        if (!read_u32(length) ||
            static_cast<std::size_t>(length) > maximum ||
            remaining_ < static_cast<std::size_t>(length)) {
            return false;
        }
        value.assign(
            reinterpret_cast<const char*>(data_),
            static_cast<std::size_t>(length));
        data_ += length;
        remaining_ -= length;
        return true;
    }

    bool read_flag(bool& value) noexcept {
        if (!data_ || remaining_ < 1U) {
            return false;
        }
        value = *data_ != 0U;
        ++data_;
        --remaining_;
        return true;
    }

private:
    const std::uint8_t* data_ = nullptr;
    std::size_t remaining_ = 0;

public:
    std::size_t remaining() const noexcept { return remaining_; }
};

} // namespace detail

inline std::vector<std::uint8_t> encode(
    LibraryConfiguration value) {
    value.normalize();
    std::vector<std::uint8_t> output;
    output.reserve(96U + value.background_path_utf8.size());
    detail::append_i32(output, LibraryConfiguration::current_version);
    detail::append_i32(
        output, static_cast<std::int32_t>(value.render_mode));
    detail::append_i32(
        output, static_cast<std::int32_t>(value.follow_mode));
    detail::append_i32(
        output, static_cast<std::int32_t>(value.view_mode));
    detail::append_i32(
        output, static_cast<std::int32_t>(value.sort_direction));
    detail::append_i32(output, value.row_height_dip);
    detail::append_i32(output, value.thumbnail_size_dip);
    detail::append_i32(output, value.artwork_region_percent);
    detail::append_i32(output, value.overscan_rows);
    detail::append_i32(output, value.prefetch_albums);
    detail::append_i32(output, value.artwork_cache_entries);
    detail::append_i32(output, value.artwork_cache_megabytes);
    detail::append_i32(output, value.animation_duration_ms);
    detail::append_i32(output, value.search_debounce_ms);
    output.push_back(value.show_thumbnails ? 1U : 0U);
    output.push_back(value.show_year ? 1U : 0U);
    output.push_back(value.show_track_count ? 1U : 0U);
    output.push_back(value.animation_enabled ? 1U : 0U);
    output.push_back(value.wrap_cover_navigation ? 1U : 0U);
    // Version 2 append-only field. Keep every v1 byte above stable.
    detail::append_i32(output, value.artwork_table_gap_dip);
    // Version 3 append-only background contract.
    detail::append_i32(
        output,
        static_cast<std::int32_t>(value.background_source));
    detail::append_u32(
        output,
        static_cast<std::uint32_t>(value.background_path_utf8.size()));
    output.insert(
        output.end(),
        value.background_path_utf8.begin(),
        value.background_path_utf8.end());
    detail::append_i32(output, value.background_tint_percent);
    detail::append_i32(output, value.background_scrim_percent);
    output.push_back(value.background_reduced_motion ? 1U : 0U);
    // Version 4 append-only diagnostics contract.
    output.push_back(value.console_diagnostics ? 1U : 0U);
    // Version 5 append-only album-art backdrop controls.
    detail::append_i32(output, value.album_art_blur_percent);
    detail::append_i32(output, value.album_art_opacity_percent);
    return output;
}

inline bool decode(
    const std::uint8_t* data,
    std::size_t size,
    LibraryConfiguration& output) noexcept {
    output = {};
    if (!data || size == 0U ||
        size > configuration_policy::max_serialized_bytes) {
        return false;
    }

    try {
        detail::Cursor cursor(data, size);
        std::int32_t version = 0;
        std::int32_t render_mode = 0;
        std::int32_t follow_mode = 0;
        std::int32_t view_mode = 0;
        std::int32_t direction = 0;
        LibraryConfiguration next;
        if (!cursor.read_i32(version) || version < 1 ||
            version > LibraryConfiguration::current_version ||
            !cursor.read_i32(render_mode) ||
            !cursor.read_i32(follow_mode) ||
            !cursor.read_i32(view_mode) ||
            !cursor.read_i32(direction) ||
            !cursor.read_i32(next.row_height_dip) ||
            !cursor.read_i32(next.thumbnail_size_dip) ||
            !cursor.read_i32(next.artwork_region_percent) ||
            !cursor.read_i32(next.overscan_rows) ||
            !cursor.read_i32(next.prefetch_albums) ||
            !cursor.read_i32(next.artwork_cache_entries) ||
            !cursor.read_i32(next.artwork_cache_megabytes) ||
            !cursor.read_i32(next.animation_duration_ms) ||
            !cursor.read_i32(next.search_debounce_ms) ||
            !cursor.read_flag(next.show_thumbnails) ||
            !cursor.read_flag(next.show_year) ||
            !cursor.read_flag(next.show_track_count) ||
            !cursor.read_flag(next.animation_enabled) ||
            !cursor.read_flag(next.wrap_cover_navigation)) {
            return false;
        }
        if (version >= 2 &&
            !cursor.read_i32(next.artwork_table_gap_dip)) {
            return false;
        }
        if (version >= 3) {
            std::int32_t background_source = 0;
            if (!cursor.read_i32(background_source) ||
                !cursor.read_string(
                    next.background_path_utf8,
                    configuration_policy::max_background_path_bytes) ||
                !cursor.read_i32(next.background_tint_percent) ||
                !cursor.read_i32(next.background_scrim_percent) ||
                !cursor.read_flag(next.background_reduced_motion)) {
                return false;
            }
            next.background_source =
                background_policy::normalize_source_mode(
                    background_source);
        }
        if (version >= 4 &&
            !cursor.read_flag(next.console_diagnostics)) {
            return false;
        }
        if (version >= 5 &&
            (!cursor.read_i32(next.album_art_blur_percent) ||
             !cursor.read_i32(next.album_art_opacity_percent))) {
            return false;
        }
        next.render_mode =
            configuration_policy::normalize_render_mode(render_mode);
        next.follow_mode =
            configuration_policy::normalize_follow_mode(follow_mode);
        next.view_mode =
            configuration_policy::normalize_view_mode(view_mode);
        next.sort_direction =
            configuration_policy::normalize_sort_direction(direction);
        next.normalize();
        if (cursor.remaining() != 0U) {
            return false;
        }
        output = next;
        return true;
    } catch (...) {
        output = {};
        return false;
    }
}

} // namespace samuel::library_visualizer::configuration_codec
