// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#include "library_runtime_model.h"

#include "../shared/library_runtime_policy.h"

#include <Windows.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdint>
#include <cwctype>
#include <limits>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace samuel::library_visualizer {

namespace {

inline constexpr std::size_t max_runtime_input_handles = 1000000U;
inline constexpr std::size_t max_release_tracks = 256U;
inline constexpr std::size_t max_identity_characters = 1024U;
inline constexpr std::size_t max_track_key_characters = 4096U;
inline constexpr std::size_t max_encoded_metadata_bytes = 131072U;
inline constexpr std::int32_t max_disc_number = 999;
inline constexpr std::int32_t max_track_number = 99999;
static_assert(
    max_runtime_input_handles ==
    runtime_policy::max_runtime_source_handles);
static_assert(
    max_release_tracks == runtime_policy::max_runtime_album_tracks);

struct TrackMetadata {
    metadb_handle_ptr handle;
    std::wstring release_id;
    std::wstring album;
    std::wstring album_key;
    std::wstring artist;
    std::wstring artist_key;
    std::wstring year;
    std::wstring genre;
    std::wstring parent;
    std::wstring parent_key;
    std::wstring track_key;
    std::wstring title;
    std::wstring title_key;
    std::int32_t disc = 1;
    std::int32_t track = 0;
    double length = 0.0;
};

struct TrackCandidate {
    metadb_handle_ptr handle;
    std::wstring title;
    std::wstring title_key;
    std::wstring track_key;
    std::int32_t disc = 1;
    std::int32_t track = 0;
    double length = 0.0;
};

struct ReleaseAccumulator {
    runtime_policy::GroupKey grouping;
    std::wstring album;
    std::wstring artist;
    std::wstring year;
    std::wstring genre;
    std::wstring parent;
    std::size_t album_source =
        std::numeric_limits<std::size_t>::max();
    std::size_t artist_source =
        std::numeric_limits<std::size_t>::max();
    std::size_t year_source =
        std::numeric_limits<std::size_t>::max();
    std::size_t genre_source =
        std::numeric_limits<std::size_t>::max();
    std::size_t parent_source =
        std::numeric_limits<std::size_t>::max();
    std::vector<TrackCandidate> tracks;
    std::unordered_set<std::wstring> track_keys;
};

struct SortCancelled final {};

std::wstring utf8_to_wide(
    const char* value,
    std::size_t maximum_characters) {
    if (!value || !*value || maximum_characters == 0U) {
        return {};
    }
    const auto maximum_bytes = std::min(
        max_encoded_metadata_bytes,
        maximum_characters >
                std::numeric_limits<std::size_t>::max() / 4U
            ? max_encoded_metadata_bytes
            : maximum_characters * 4U);
    const auto bytes = strnlen_s(value, maximum_bytes + 1U);
    if (bytes == 0U || bytes > maximum_bytes ||
        bytes > static_cast<std::size_t>(
                    std::numeric_limits<int>::max())) {
        return {};
    }
    const auto input_size = static_cast<int>(bytes);
    const auto count = MultiByteToWideChar(
        CP_UTF8,
        MB_ERR_INVALID_CHARS,
        value,
        input_size,
        nullptr,
        0);
    if (count <= 0) {
        return {};
    }
    std::wstring result(
        static_cast<std::size_t>(count), L'\0');
    if (MultiByteToWideChar(
            CP_UTF8,
            MB_ERR_INVALID_CHARS,
            value,
            input_size,
            result.data(),
            count) != count) {
        return {};
    }
    if (result.size() > maximum_characters) {
        result.resize(maximum_characters);
    }
    return result;
}

std::wstring sanitize(
    const std::wstring& source,
    std::size_t maximum_characters) {
    std::wstring result;
    result.reserve(std::min(source.size(), maximum_characters));
    bool pending_space = false;
    for (std::size_t index = 0U;
         index < source.size();
         ++index) {
        if (result.size() >= maximum_characters) {
            break;
        }
        auto character = source[index];
        const bool high_surrogate =
            character >= 0xD800 && character <= 0xDBFF;
        const bool low_surrogate =
            character >= 0xDC00 && character <= 0xDFFF;
        if (high_surrogate) {
            const bool paired =
                index + 1U < source.size() &&
                source[index + 1U] >= 0xDC00 &&
                source[index + 1U] <= 0xDFFF;
            if (!paired ||
                maximum_characters - result.size() < 2U) {
                character = 0xFFFD;
            } else {
                if (pending_space && !result.empty() &&
                    result.size() < maximum_characters) {
                    result.push_back(L' ');
                }
                pending_space = false;
                if (maximum_characters - result.size() < 2U) {
                    break;
                }
                result.push_back(character);
                result.push_back(source[++index]);
                continue;
            }
        } else if (low_surrogate) {
            character = 0xFFFD;
        }
        if (std::iswspace(character) != 0 || character < L' ') {
            pending_space = !result.empty();
            continue;
        }
        if (pending_space && result.size() < maximum_characters) {
            result.push_back(L' ');
        }
        pending_space = false;
        if (result.size() < maximum_characters) {
            result.push_back(character);
        }
    }
    return result;
}

std::wstring fold(
    const std::wstring& source,
    std::size_t maximum_characters) {
    auto result = sanitize(source, maximum_characters);
    std::transform(
        result.begin(),
        result.end(),
        result.begin(),
        [](wchar_t character) noexcept {
            return static_cast<wchar_t>(std::towlower(character));
        });
    return result;
}

bool is_placeholder(const std::wstring& value) {
    const auto key = fold(value, 32U);
    return key == L"?" || key == L"(null)" ||
           key == L"null" || key == L"n/a" ||
           key == L"unknown";
}

std::wstring metadata(
    const file_info& info,
    const char* field,
    std::size_t maximum_characters) {
    if (!field || !*field) {
        return {};
    }
    const auto* raw = info.meta_get(field, 0U);
    auto value = sanitize(
        utf8_to_wide(raw, maximum_characters),
        maximum_characters);
    return is_placeholder(value) ? std::wstring{} : value;
}

std::wstring metadata(
    const metadb_v2::rec_t& record,
    const char* field,
    std::size_t maximum_characters) {
    std::wstring value;
    if (record.info.is_valid()) {
        value = metadata(
            record.info->info(), field, maximum_characters);
    }
    if (value.empty() && record.infoBrowse.is_valid()) {
        value = metadata(
            record.infoBrowse->info(),
            field,
            maximum_characters);
    }
    return value;
}

std::wstring four_digit_year(const std::wstring& value) {
    for (std::size_t index = 0U;
         index + 4U <= value.size();
         ++index) {
        bool digits = true;
        for (std::size_t offset = 0U; offset < 4U; ++offset) {
            const auto character = value[index + offset];
            digits = digits &&
                     character >= L'0' && character <= L'9';
        }
        if (digits) {
            return value.substr(index, 4U);
        }
    }
    return {};
}

std::int32_t parse_number(
    const std::wstring& value,
    std::int32_t fallback,
    std::int32_t minimum,
    std::int32_t maximum) noexcept {
    if (value.empty() || minimum > maximum) {
        return fallback;
    }
    std::size_t index = 0U;
    if (value[index] == L'+' || value[index] == L'-') {
        if (value[index] == L'-') {
            return minimum;
        }
        ++index;
    }
    if (index >= value.size() ||
        value[index] < L'0' || value[index] > L'9') {
        return fallback;
    }
    std::uint64_t number = 0U;
    const auto limit =
        static_cast<std::uint64_t>(std::max(0, maximum));
    while (index < value.size() &&
           value[index] >= L'0' && value[index] <= L'9') {
        const auto digit = static_cast<std::uint64_t>(
            value[index] - L'0');
        if (number > (limit - std::min(limit, digit)) / 10U) {
            number = limit;
            break;
        }
        number = number * 10U + digit;
        if (number >= limit) {
            number = limit;
            break;
        }
        ++index;
    }
    return std::clamp(
        static_cast<std::int32_t>(number),
        minimum,
        maximum);
}

double finite_length(double value) noexcept {
    if (!std::isfinite(value) || value <= 0.0) {
        return 0.0;
    }
    return std::min(value, max_album_seconds);
}

double saturating_add(double total, double value) noexcept {
    total = finite_length(total);
    value = finite_length(value);
    return value >= max_album_seconds - total
               ? max_album_seconds
               : total + value;
}

std::wstring path_value(
    metadb_handle_ptr handle,
    std::size_t maximum_characters) {
    if (handle.is_empty()) {
        return {};
    }
    return sanitize(
        utf8_to_wide(handle->get_path(), maximum_characters),
        maximum_characters);
}

std::wstring parent_path(const std::wstring& path) {
    const auto separator = path.find_last_of(L"\\/");
    return separator == std::wstring::npos
               ? std::wstring{}
               : path.substr(0U, separator);
}

std::wstring leaf_name(const std::wstring& path) {
    if (path.empty()) {
        return {};
    }
    const auto separator = path.find_last_of(L"\\/");
    return separator == std::wstring::npos
               ? path
               : path.substr(separator + 1U);
}

std::wstring bounded_identity_tail(
    const std::wstring& value,
    std::size_t maximum_characters) {
    auto result = fold(value, value.size());
    if (result.size() > maximum_characters) {
        result.erase(0U, result.size() - maximum_characters);
    }
    return result;
}

std::wstring make_track_key(
    const std::wstring& path,
    std::uint32_t subsong,
    const std::wstring& title_key,
    std::size_t source_ordinal) {
    auto key = bounded_identity_tail(
        path, max_track_key_characters);
    if (key.empty()) {
        key = L"unresolved:" + title_key + L":" +
              std::to_wstring(source_ordinal);
    }
    key += L"#";
    key += std::to_wstring(subsong);
    return key;
}

bool read_track_metadata(
    metadb_handle_ptr handle,
    std::size_t source_ordinal,
    const metadb_v2::rec_t& record,
    TrackMetadata& output) noexcept {
    output = {};
    if (handle.is_empty()) {
        return false;
    }
    try {
        TrackMetadata next;
        next.handle = handle;
        next.release_id = fold(
            metadata(
                record,
                "MUSICBRAINZ_ALBUMID",
                max_identity_characters),
            max_identity_characters);
        if (!runtime_policy::is_valid_musicbrainz_release_id(
                next.release_id)) {
            next.release_id.clear();
        }
        next.album = metadata(
            record, "ALBUM", max_display_characters);
        next.album_key = fold(
            next.album, max_identity_characters);
        next.artist = metadata(
            record,
            "ALBUM ARTIST",
            max_display_characters);
        if (next.artist.empty()) {
            next.artist = metadata(
                record, "ARTIST", max_display_characters);
        }
        next.artist_key = fold(
            next.artist, max_identity_characters);
        next.year = four_digit_year(metadata(
            record, "DATE", max_display_characters));
        next.genre = metadata(
            record, "GENRE", max_display_characters);

        const auto path =
            path_value(handle, max_folder_characters);
        next.parent = parent_path(path);
        next.parent_key = bounded_identity_tail(
            next.parent, max_identity_characters);
        auto title = metadata(
            record, "TITLE", max_display_characters);
        if (title.empty()) {
            title = L"Unknown title";
        }
        next.title = title;
        next.title_key = fold(
            title, max_display_characters);
        next.track_key = make_track_key(
            path,
            handle->get_subsong_index(),
            next.title_key,
            source_ordinal);
        next.disc = parse_number(
            metadata(record, "DISCNUMBER", 32U),
            1,
            1,
            max_disc_number);
        next.track = parse_number(
            metadata(record, "TRACKNUMBER", 32U),
            0,
            0,
            max_track_number);
        double length = 0.0;
        if (record.info.is_valid()) {
            length = finite_length(
                record.info->info().get_length());
        }
        if (length <= 0.0 && record.infoBrowse.is_valid()) {
            length = finite_length(
                record.infoBrowse->info().get_length());
        }
        next.length = length;
        output = std::move(next);
        return true;
    } catch (...) {
        output = {};
        return false;
    }
}

runtime_policy::Identity identity_for(
    const TrackMetadata& value) {
    return {
        value.release_id,
        value.album_key,
        value.artist_key,
        value.year,
        value.parent_key,
        value.track_key};
}

void absorb_display_field(
    std::wstring& destination,
    std::size_t& destination_source,
    const std::wstring& source,
    std::size_t source_ordinal) {
    if (!source.empty() &&
        source_ordinal < destination_source) {
        destination = source;
        destination_source = source_ordinal;
    }
}

void absorb_display_metadata(
    ReleaseAccumulator& album,
    const TrackMetadata& track,
    std::size_t source_ordinal) {
    absorb_display_field(
        album.album,
        album.album_source,
        track.album,
        source_ordinal);
    absorb_display_field(
        album.artist,
        album.artist_source,
        track.artist,
        source_ordinal);
    absorb_display_field(
        album.year,
        album.year_source,
        track.year,
        source_ordinal);
    absorb_display_field(
        album.genre,
        album.genre_source,
        track.genre,
        source_ordinal);
    absorb_display_field(
        album.parent,
        album.parent_source,
        track.parent,
        source_ordinal);
}

bool track_less(
    const TrackCandidate& left,
    const TrackCandidate& right) noexcept {
    if (left.disc != right.disc) {
        return left.disc < right.disc;
    }
    const auto left_track =
        left.track == 0 ? max_track_number + 1 : left.track;
    const auto right_track =
        right.track == 0 ? max_track_number + 1 : right.track;
    if (left_track != right_track) {
        return left_track < right_track;
    }
    if (left.title_key != right.title_key) {
        return left.title_key < right.title_key;
    }
    return left.track_key < right.track_key;
}

std::uint64_t unique_token(
    const std::wstring& key,
    const std::unordered_set<std::uint64_t>& used) noexcept {
    const auto base = runtime_policy::fnv1a64(key);
    // Zero is reserved as the public "no selection" sentinel.
    if (base != 0U && used.find(base) == used.end()) {
        return base;
    }
    for (std::uint64_t attempt = 1U;
         attempt <= static_cast<std::uint64_t>(max_library_albums);
         ++attempt) {
        const auto candidate =
            runtime_policy::collision_candidate(base, attempt);
        if (candidate != 0U &&
            used.find(candidate) == used.end()) {
            return candidate;
        }
    }
    return 0U;
}

void fail_runtime_capacity_overflow(
    RuntimeLibrary& output,
    std::size_t input_count) noexcept {
    output.snapshot.reset();
    output.albums.clear();
    output.token_to_runtime.clear();
    output.track_to_runtime.discard();
    output.report = {};
    output.report.input_count = input_count;
    output.report.truncated = true;
    output.report.failed = true;
}

} // namespace

std::shared_ptr<const RuntimeLibrary> build_runtime_library(
    const metadb_handle_list& handles,
    std::uint64_t generation,
    const std::atomic_bool* cancelled) noexcept {
    try {
        const auto is_cancelled = [cancelled]() noexcept {
            return cancelled &&
                   cancelled->load(std::memory_order_relaxed);
        };
        if (is_cancelled()) {
            return {};
        }
        auto output = std::make_shared<RuntimeLibrary>();
        output->generation = generation;
        try {
            const auto scan_count = handles.get_count();
            if (!runtime_policy::source_handle_count_within_limit(
                    scan_count)) {
                fail_runtime_capacity_overflow(*output, scan_count);
                return output;
            }
            bool capacity_overflow = false;
            std::vector<ReleaseAccumulator> groups;
            groups.reserve(std::min(
                scan_count, max_library_albums));
            std::unordered_map<std::wstring, std::size_t> group_lookup;
            group_lookup.reserve(std::min(
                scan_count, max_library_albums));

            const auto database = metadb_v2::get();
            if (!database.is_valid()) {
                output->report.failed = true;
                return output;
            }
            std::vector<metadb_v2::rec_t> batch_records;
            batch_records.reserve(
                runtime_policy::metadata_query_batch_size);
            for (std::size_t batch_begin = 0U;
                 batch_begin < scan_count;) {
                if (is_cancelled()) {
                    return {};
                }
                const auto batch =
                    runtime_policy::metadata_query_batch(
                        scan_count, batch_begin);
                if (batch.count == 0U) {
                    output->report.failed = true;
                    return output;
                }
                batch_records.clear();
                batch_records.resize(batch.count);
                runtime_policy::MetadataBatchCoverage
                    metadata_coverage(batch.count);
                metadb_handle_list batch_handles;
                for (std::size_t local_index = 0U;
                     local_index < batch.count;
                     ++local_index) {
                    if ((local_index & 0x3FU) == 0U &&
                        is_cancelled()) {
                        return {};
                    }
                    const auto source_index =
                        batch.begin + local_index;
                    if (!handles[source_index].is_valid()) {
                        output->report.failed = true;
                        return output;
                    }
                    batch_handles.add_item(handles[source_index]);
                }

                database->queryMulti_(
                    batch_handles,
                    [&](std::size_t local_index,
                        const metadb_v2::rec_t& record) noexcept {
                        try {
                            if (is_cancelled()) {
                                metadata_coverage.invalidate();
                                return;
                            }
                            const bool record_available =
                                record.info.is_valid() ||
                                record.infoBrowse.is_valid();
                            if (!metadata_coverage.accept(
                                    local_index,
                                    record_available)) {
                                return;
                            }
                            batch_records[local_index] = record;
                        } catch (...) {
                            // Never throw through an SDK database callback.
                            // One failed record invalidates the generation.
                            metadata_coverage.invalidate();
                        }
                    });

                if (is_cancelled()) {
                    return {};
                }
                if (!metadata_coverage.complete()) {
                    output->report.input_count = scan_count;
                    output->report.failed = true;
                    return output;
                }

                // Consume indexed records in source order. Callback order is
                // unspecified, while group caps and display-field precedence
                // must select the same deterministic subset on every build.
                bool batch_cancelled = false;
                const bool consumed =
                    runtime_policy::
                        visit_complete_batch_in_source_order(
                            metadata_coverage,
                            batch.begin,
                            [&](std::size_t local_index,
                                std::size_t source_index) {
                                if ((local_index & 0x3FU) == 0U &&
                                    is_cancelled()) {
                                    batch_cancelled = true;
                                    return false;
                                }
                                TrackMetadata track;
                                if (!read_track_metadata(
                                        handles[source_index],
                                        source_index,
                                        batch_records[local_index],
                                        track)) {
                                    return false;
                                }
                                auto grouping =
                                    runtime_policy::make_group_key(
                                        identity_for(track));
                                auto found =
                                    group_lookup.find(grouping.value);
                                if (found == group_lookup.end()) {
                                    if (!runtime_policy::can_add_unique_album(
                                            groups.size())) {
                                        capacity_overflow = true;
                                        return false;
                                    }
                                    const auto group_index =
                                        groups.size();
                                    ReleaseAccumulator next;
                                    next.grouping =
                                        std::move(grouping);
                                    next.tracks.reserve(16U);
                                    next.track_keys.reserve(16U);
                                    groups.push_back(
                                        std::move(next));
                                    found = group_lookup.emplace(
                                        groups.back().grouping.value,
                                        group_index).first;
                                }

                                auto& album =
                                    groups[found->second];
                                absorb_display_metadata(
                                    album,
                                    track,
                                    source_index);
                                if (!album.track_keys
                                         .insert(track.track_key)
                                         .second) {
                                    return true;
                                }
                                if (!runtime_policy::can_add_album_track(
                                        album.tracks.size())) {
                                    capacity_overflow = true;
                                    return false;
                                }
                                album.tracks.push_back({
                                    track.handle,
                                    std::move(track.title),
                                    std::move(track.title_key),
                                    std::move(track.track_key),
                                    track.disc,
                                    track.track,
                                    track.length});
                                return true;
                            });
                if (!consumed) {
                    if (batch_cancelled || is_cancelled()) {
                        return {};
                    }
                    if (capacity_overflow) {
                        fail_runtime_capacity_overflow(
                            *output, scan_count);
                        return output;
                    }
                    output->report.failed = true;
                    return output;
                }
                batch_begin += batch.count;
            }
            std::size_t group_sort_comparisons = 0U;
            try {
                std::sort(
                    groups.begin(),
                    groups.end(),
                    [&](const ReleaseAccumulator& left,
                        const ReleaseAccumulator& right) {
                        if ((++group_sort_comparisons & 0xFFU) ==
                                0U &&
                            is_cancelled()) {
                            throw SortCancelled{};
                        }
                        return left.grouping.value <
                               right.grouping.value;
                    });
            } catch (const SortCancelled&) {
                return {};
            }

            std::size_t retained_tracks = 0U;
            std::size_t retained_group_index = 0U;
            for (const auto& group : groups) {
                if ((retained_group_index++ & 0x3FU) == 0U &&
                    is_cancelled()) {
                    return {};
                }
                if (group.tracks.size() >
                    max_runtime_input_handles - retained_tracks) {
                    output->report.failed = true;
                    return output;
                }
                retained_tracks += group.tracks.size();
            }
            if (!output->track_to_runtime.reset(
                    generation, retained_tracks)) {
                output->report.failed = true;
                return output;
            }

            output->albums.reserve(groups.size());
            output->token_to_runtime.reserve(groups.size());
            std::vector<AlbumInput> snapshot_input;
            snapshot_input.reserve(groups.size());
            std::unordered_set<std::uint64_t> used_tokens;
            used_tokens.reserve(groups.size());

            std::size_t group_index = 0U;
            for (auto& group : groups) {
                if ((group_index++ & 0x0FU) == 0U &&
                    is_cancelled()) {
                    return {};
                }
                if (group.tracks.empty()) {
                    continue;
                }
                std::size_t track_sort_comparisons = 0U;
                try {
                    std::stable_sort(
                        group.tracks.begin(),
                        group.tracks.end(),
                        [&](const TrackCandidate& left,
                            const TrackCandidate& right) {
                            if ((++track_sort_comparisons &
                                 0x3FU) == 0U &&
                                is_cancelled()) {
                                throw SortCancelled{};
                            }
                            return track_less(left, right);
                        });
                } catch (const SortCancelled&) {
                    return {};
                }
                const auto token = unique_token(
                    group.grouping.value, used_tokens);
                if (token == 0U ||
                    !used_tokens.insert(token).second) {
                    output->report.failed = true;
                    output->albums.clear();
                    output->token_to_runtime.clear();
                    return output;
                }

                RuntimeAlbum runtime_album;
                runtime_album.stable_token = token;
                runtime_album.tracks.reserve(group.tracks.size());
                runtime_album.track_rows.reserve(group.tracks.size());
                const auto runtime_index = output->albums.size();
                double total_seconds = 0.0;
                std::size_t track_index = 0U;
                for (const auto& track : group.tracks) {
                    if ((track_index++ & 0x3FU) == 0U &&
                        is_cancelled()) {
                        return {};
                    }
                    runtime_album.tracks.push_back(track.handle);
                    runtime_album.track_rows.push_back({
                        track.handle,
                        track.title,
                        track.length});
                    if (!track.handle.is_valid() ||
                        !output->track_to_runtime.insert(
                            reinterpret_cast<std::uintptr_t>(
                                track.handle.get_ptr()),
                            runtime_index)) {
                        output->track_to_runtime.discard();
                        output->report.failed = true;
                        output->albums.clear();
                        output->token_to_runtime.clear();
                        return output;
                    }
                    total_seconds =
                        saturating_add(total_seconds, track.length);
                }
                runtime_album.representative =
                    runtime_album.tracks.front();

                if (group.album.empty()) {
                    group.album = leaf_name(group.parent);
                }
                if (group.album.empty()) {
                    group.album = L"Unknown album";
                }
                if (group.artist.empty()) {
                    group.artist = L"Unknown artist";
                }

                AlbumInput album_input;
                album_input.stable_id = token;
                album_input.artist = std::move(group.artist);
                album_input.album = std::move(group.album);
                album_input.year = std::move(group.year);
                album_input.genre = std::move(group.genre);
                album_input.folder = std::move(group.parent);
                album_input.track_count =
                    static_cast<std::uint32_t>(
                        runtime_album.tracks.size());
                album_input.total_seconds = total_seconds;

                output->token_to_runtime.emplace(
                    token, runtime_index);
                output->albums.push_back(std::move(runtime_album));
                snapshot_input.push_back(std::move(album_input));
            }

            if (is_cancelled()) {
                return {};
            }
            output->track_to_runtime.mark_complete();
            const auto built =
                LibrarySnapshot::build(snapshot_input, cancelled);
            if (is_cancelled()) {
                return {};
            }
            output->snapshot = built.snapshot;
            output->report = built.report;
            if (!output->snapshot ||
                output->snapshot->size() != output->albums.size() ||
                output->token_to_runtime.size() !=
                    output->albums.size() ||
                !output->track_to_runtime.current_for(generation)) {
                output->snapshot.reset();
                output->albums.clear();
                output->token_to_runtime.clear();
                output->track_to_runtime.discard();
                output->report.failed = true;
            }
        } catch (...) {
            output->snapshot.reset();
            output->albums.clear();
            output->token_to_runtime.clear();
            output->track_to_runtime.discard();
            output->report = {};
            output->report.failed = true;
        }
        return output;
    } catch (...) {
        return {};
    }
}

} // namespace samuel::library_visualizer
