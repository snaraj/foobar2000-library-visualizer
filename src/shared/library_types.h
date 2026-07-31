// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace samuel::library_visualizer {

inline constexpr std::size_t no_album =
    std::numeric_limits<std::size_t>::max();
inline constexpr std::size_t max_library_albums = 250000U;
inline constexpr std::size_t max_query_results = max_library_albums;
inline constexpr std::size_t max_display_characters = 1024U;
inline constexpr std::size_t max_folder_characters = 32768U;
inline constexpr std::size_t max_search_characters = 256U;
inline constexpr std::size_t max_search_tokens = 16U;
inline constexpr std::uint32_t max_album_track_count = 10000U;
inline constexpr double max_album_seconds = 366.0 * 24.0 * 60.0 * 60.0;

enum class RenderMode : std::int32_t {
    single_cover = 0,
    binder_flip = 1,
    cover_flow = 2,
    shelf = 3,
    mosaic_wall = 4,
};

inline constexpr std::int32_t render_mode_count = 5;

enum class SelectionFollowMode : std::int32_t {
    library_selection = 0,
    now_playing = 1,
};

enum class LibraryViewMode : std::int32_t {
    artist_album_year = 0,
    folder_structure = 1,
    album = 2,
    artist = 3,
    genre = 4,
    year = 5,
};

inline constexpr std::size_t library_view_mode_count = 6U;

enum class SortDirection : std::int32_t {
    ascending = 0,
    descending = 1,
};

struct AlbumInput {
    std::uint64_t stable_id = 0;
    std::wstring artist;
    std::wstring album;
    std::wstring year;
    std::wstring genre;
    std::wstring folder;
    std::uint32_t track_count = 0;
    double total_seconds = 0.0;
};

struct AlbumRecord {
    std::uint64_t stable_id = 0;
    std::wstring artist;
    std::wstring album;
    std::wstring year;
    std::wstring genre;
    std::wstring folder;
    std::uint32_t track_count = 0;
    double total_seconds = 0.0;
    std::int32_t year_number = 0;

    // These keys are computed exactly once when an immutable snapshot is
    // built. Search, filter, and sort never re-read tags or allocate artwork.
    std::wstring artist_key;
    std::wstring album_key;
    std::wstring genre_key;
    std::wstring folder_key;
    std::wstring search_blob;
};

struct LibraryQuery {
    LibraryViewMode view_mode = LibraryViewMode::artist_album_year;
    SortDirection direction = SortDirection::ascending;
    std::wstring search_text;
    std::wstring artist_filter;
    std::wstring genre_filter;
    std::int32_t minimum_year = 0;
    std::int32_t maximum_year = 9999;
    bool include_unknown_year = true;
    std::size_t result_limit = max_query_results;
};

struct QueryResult {
    std::vector<std::size_t> album_indices;
    std::size_t match_count = 0;
    bool truncated = false;
    bool failed = false;
};

struct BuildReport {
    std::size_t input_count = 0;
    std::size_t accepted_count = 0;
    std::size_t duplicate_count = 0;
    std::size_t rejected_count = 0;
    bool truncated = false;
    bool failed = false;
};

} // namespace samuel::library_visualizer
