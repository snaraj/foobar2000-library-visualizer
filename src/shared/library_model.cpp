// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#include "library_model.h"

#include "library_configuration.h"

#include <algorithm>
#include <cmath>
#include <cwctype>
#include <limits>
#include <numeric>
#include <string_view>
#include <unordered_set>
#include <utility>

namespace samuel::library_visualizer {

namespace {

std::wstring sanitize_text(
    const std::wstring& source,
    std::size_t maximum) {
    std::wstring result;
    result.reserve(std::min(source.size(), maximum));
    bool pending_space = false;
    for (std::size_t index = 0U;
         index < source.size();
         ++index) {
        if (result.size() >= maximum) {
            break;
        }
        auto value = source[index];
        const bool high_surrogate =
            value >= 0xD800 && value <= 0xDBFF;
        const bool low_surrogate =
            value >= 0xDC00 && value <= 0xDFFF;
        if (high_surrogate) {
            const bool paired =
                index + 1U < source.size() &&
                source[index + 1U] >= 0xDC00 &&
                source[index + 1U] <= 0xDFFF;
            if (!paired || maximum - result.size() < 2U) {
                value = 0xFFFD;
            } else {
                if (pending_space && !result.empty() &&
                    result.size() < maximum) {
                    result.push_back(L' ');
                }
                pending_space = false;
                if (maximum - result.size() < 2U) {
                    break;
                }
                result.push_back(value);
                result.push_back(source[++index]);
                continue;
            }
        } else if (low_surrogate) {
            value = 0xFFFD;
        }
        if (std::iswspace(value) != 0 || value < L' ') {
            pending_space = !result.empty();
            continue;
        }
        if (pending_space && result.size() < maximum) {
            result.push_back(L' ');
        }
        pending_space = false;
        if (result.size() < maximum) {
            result.push_back(value);
        }
    }
    return result;
}

std::wstring fold_key(
    const std::wstring& source,
    std::size_t maximum) {
    auto result = sanitize_text(source, maximum);
    std::transform(
        result.begin(),
        result.end(),
        result.begin(),
        [](wchar_t value) noexcept {
            return static_cast<wchar_t>(std::towlower(value));
        });
    return result;
}

// Search folding is deliberately separate from the stable sort/identity fold.
// This lets users omit common Latin diacritics without changing album tokens
// or reordering an existing library after a component update.
std::wstring fold_search_key(
    const std::wstring& source,
    std::size_t maximum) {
    const auto sanitized = sanitize_text(source, maximum);
    std::wstring result;
    result.reserve(std::min(sanitized.size(), maximum));
    const auto append = [&](wchar_t value) {
        if (result.size() < maximum) {
            result.push_back(value);
        }
    };
    for (const auto original : sanitized) {
        const auto code = static_cast<std::uint32_t>(original);
        if (code >= 0x0300U && code <= 0x036FU) {
            // Ignore decomposed Unicode combining marks.
            continue;
        }
        switch (code) {
        case 0x00C0U: case 0x00C1U: case 0x00C2U:
        case 0x00C3U: case 0x00C4U: case 0x00C5U:
        case 0x00E0U: case 0x00E1U: case 0x00E2U:
        case 0x00E3U: case 0x00E4U: case 0x00E5U:
        case 0x0100U: case 0x0101U: case 0x0102U:
        case 0x0103U: case 0x0104U: case 0x0105U:
            append(L'a');
            break;
        case 0x00C6U: case 0x00E6U:
            append(L'a');
            append(L'e');
            break;
        case 0x00C7U: case 0x00E7U:
        case 0x0106U: case 0x0107U: case 0x0108U:
        case 0x0109U: case 0x010AU: case 0x010BU:
        case 0x010CU: case 0x010DU:
            append(L'c');
            break;
        case 0x010EU: case 0x010FU: case 0x0110U: case 0x0111U:
            append(L'd');
            break;
        case 0x00C8U: case 0x00C9U: case 0x00CAU:
        case 0x00CBU: case 0x00E8U: case 0x00E9U:
        case 0x00EAU: case 0x00EBU: case 0x0112U:
        case 0x0113U: case 0x0114U: case 0x0115U:
        case 0x0116U: case 0x0117U: case 0x0118U:
        case 0x0119U: case 0x011AU: case 0x011BU:
            append(L'e');
            break;
        case 0x011CU: case 0x011DU: case 0x011EU:
        case 0x011FU: case 0x0120U: case 0x0121U:
        case 0x0122U: case 0x0123U:
            append(L'g');
            break;
        case 0x0124U: case 0x0125U: case 0x0126U: case 0x0127U:
            append(L'h');
            break;
        case 0x00CCU: case 0x00CDU: case 0x00CEU:
        case 0x00CFU: case 0x00ECU: case 0x00EDU:
        case 0x00EEU: case 0x00EFU: case 0x0128U:
        case 0x0129U: case 0x012AU: case 0x012BU:
        case 0x012CU: case 0x012DU: case 0x012EU:
        case 0x012FU: case 0x0130U: case 0x0131U:
            append(L'i');
            break;
        case 0x0134U: case 0x0135U:
            append(L'j');
            break;
        case 0x0136U: case 0x0137U: case 0x0138U:
            append(L'k');
            break;
        case 0x0139U: case 0x013AU: case 0x013BU:
        case 0x013CU: case 0x013DU: case 0x013EU:
        case 0x013FU: case 0x0140U: case 0x0141U:
        case 0x0142U:
            append(L'l');
            break;
        case 0x00D1U: case 0x00F1U: case 0x0143U:
        case 0x0144U: case 0x0145U: case 0x0146U:
        case 0x0147U: case 0x0148U: case 0x0149U:
        case 0x014AU: case 0x014BU:
            append(L'n');
            break;
        case 0x00D2U: case 0x00D3U: case 0x00D4U:
        case 0x00D5U: case 0x00D6U: case 0x00D8U:
        case 0x00F2U: case 0x00F3U: case 0x00F4U:
        case 0x00F5U: case 0x00F6U: case 0x00F8U:
        case 0x014CU: case 0x014DU: case 0x014EU:
        case 0x014FU: case 0x0150U: case 0x0151U:
            append(L'o');
            break;
        case 0x0152U: case 0x0153U:
            append(L'o');
            append(L'e');
            break;
        case 0x0154U: case 0x0155U: case 0x0156U:
        case 0x0157U: case 0x0158U: case 0x0159U:
            append(L'r');
            break;
        case 0x015AU: case 0x015BU: case 0x015CU:
        case 0x015DU: case 0x015EU: case 0x015FU:
        case 0x0160U: case 0x0161U: case 0x017FU:
            append(L's');
            break;
        case 0x00DFU:
            append(L's');
            append(L's');
            break;
        case 0x0162U: case 0x0163U: case 0x0164U:
        case 0x0165U: case 0x0166U: case 0x0167U:
            append(L't');
            break;
        case 0x00DEU: case 0x00FEU:
            append(L't');
            append(L'h');
            break;
        case 0x00D9U: case 0x00DAU: case 0x00DBU:
        case 0x00DCU: case 0x00F9U: case 0x00FAU:
        case 0x00FBU: case 0x00FCU: case 0x0168U:
        case 0x0169U: case 0x016AU: case 0x016BU:
        case 0x016CU: case 0x016DU: case 0x016EU:
        case 0x016FU: case 0x0170U: case 0x0171U:
        case 0x0172U: case 0x0173U:
            append(L'u');
            break;
        case 0x0174U: case 0x0175U:
            append(L'w');
            break;
        case 0x00DDU: case 0x00FDU: case 0x00FFU:
        case 0x0176U: case 0x0177U:
            append(L'y');
            break;
        case 0x0178U:
            append(L'y');
            break;
        case 0x0179U: case 0x017AU: case 0x017BU:
        case 0x017CU: case 0x017DU: case 0x017EU:
            append(L'z');
            break;
        default:
            append(static_cast<wchar_t>(std::towlower(original)));
            break;
        }
        if (result.size() >= maximum) {
            break;
        }
    }
    return result;
}

std::int32_t parse_year(const std::wstring& value) noexcept {
    std::int32_t year = 0;
    std::size_t digits = 0;
    for (const auto character : value) {
        if (character >= L'0' && character <= L'9') {
            if (digits >= 4U) {
                break;
            }
            year = year * 10 + static_cast<std::int32_t>(
                                     character - L'0');
            ++digits;
        } else if (digits != 0U) {
            break;
        }
    }
    return digits == 4U && year <= 9999 ? year : 0;
}

std::uint64_t fnv1a_append(
    std::uint64_t hash,
    std::wstring_view value) noexcept {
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
    hash ^= 0xFFU;
    hash *= 1099511628211ULL;
    return hash;
}

std::uint64_t derived_id(const AlbumRecord& value) noexcept {
    auto hash = 14695981039346656037ULL;
    hash = fnv1a_append(hash, value.artist_key);
    hash = fnv1a_append(hash, value.album_key);
    hash = fnv1a_append(hash, value.year);
    hash = fnv1a_append(hash, value.folder_key);
    return hash == 0U ? 1U : hash;
}

double normalize_seconds(double value) noexcept {
    if (!std::isfinite(value) || value <= 0.0) {
        return 0.0;
    }
    return std::min(value, max_album_seconds);
}

std::size_t mode_index(LibraryViewMode mode) noexcept {
    return static_cast<std::size_t>(
        configuration_policy::normalize_view_mode(
            static_cast<std::int32_t>(mode)));
}

int compare_text(
    const std::wstring& left,
    const std::wstring& right) noexcept {
    if (left < right) {
        return -1;
    }
    return right < left ? 1 : 0;
}

int compare_number(
    std::int32_t left,
    std::int32_t right) noexcept {
    if (left < right) {
        return -1;
    }
    return right < left ? 1 : 0;
}

int compare_record(
    const AlbumRecord& left,
    const AlbumRecord& right,
    LibraryViewMode mode) noexcept {
    int value = 0;
    switch (configuration_policy::normalize_view_mode(
        static_cast<std::int32_t>(mode))) {
    case LibraryViewMode::artist_album_year:
        value = compare_text(left.artist_key, right.artist_key);
        if (value == 0) value = compare_text(left.album_key, right.album_key);
        if (value == 0) value = compare_number(
            left.year_number, right.year_number);
        break;
    case LibraryViewMode::folder_structure:
        value = compare_text(left.folder_key, right.folder_key);
        if (value == 0) value = compare_text(
            left.artist_key, right.artist_key);
        if (value == 0) value = compare_text(
            left.album_key, right.album_key);
        break;
    case LibraryViewMode::album:
        value = compare_text(left.album_key, right.album_key);
        if (value == 0) value = compare_text(
            left.artist_key, right.artist_key);
        if (value == 0) value = compare_number(
            left.year_number, right.year_number);
        break;
    case LibraryViewMode::artist:
        value = compare_text(left.artist_key, right.artist_key);
        if (value == 0) value = compare_number(
            left.year_number, right.year_number);
        if (value == 0) value = compare_text(
            left.album_key, right.album_key);
        break;
    case LibraryViewMode::genre:
        value = compare_text(left.genre_key, right.genre_key);
        if (value == 0) value = compare_text(
            left.artist_key, right.artist_key);
        if (value == 0) value = compare_text(
            left.album_key, right.album_key);
        break;
    case LibraryViewMode::year:
        value = compare_number(left.year_number, right.year_number);
        if (value == 0) value = compare_text(
            left.artist_key, right.artist_key);
        if (value == 0) value = compare_text(
            left.album_key, right.album_key);
        break;
    }
    if (value != 0) {
        return value;
    }
    if (left.stable_id < right.stable_id) {
        return -1;
    }
    return right.stable_id < left.stable_id ? 1 : 0;
}

std::vector<std::wstring> search_tokens(
    const std::wstring& value) {
    const auto folded =
        fold_search_key(value, max_search_characters);
    std::vector<std::wstring> result;
    std::size_t start = 0U;
    while (start < folded.size() &&
           result.size() < max_search_tokens) {
        while (start < folded.size() && folded[start] == L' ') {
            ++start;
        }
        if (start >= folded.size()) {
            break;
        }
        const auto end = folded.find(L' ', start);
        result.push_back(folded.substr(
            start,
            end == std::wstring::npos
                ? std::wstring::npos
                : end - start));
        if (end == std::wstring::npos) {
            break;
        }
        start = end + 1U;
    }
    return result;
}

bool contains_all(
    const std::wstring& value,
    const std::vector<std::wstring>& tokens) noexcept {
    for (const auto& token : tokens) {
        if (!token.empty() &&
            value.find(token) == std::wstring::npos) {
            return false;
        }
    }
    return true;
}

template <typename Compare, typename Cancelled>
bool cancellable_merge_sort(
    std::vector<std::size_t>& values,
    std::vector<std::size_t>& scratch,
    Compare compare,
    Cancelled cancelled) {
    const auto count = values.size();
    if (count < 2U) {
        return !cancelled();
    }

    scratch.resize(count);
    bool source_is_values = true;
    for (std::size_t width = 1U; width < count;) {
        const auto& source =
            source_is_values ? values : scratch;
        auto& destination =
            source_is_values ? scratch : values;
        const auto span =
            width > count - width ? count : width * 2U;
        std::size_t copied_since_checkpoint = 0U;

        for (std::size_t begin = 0U;
             begin < count;
             begin += span) {
            if (cancelled()) {
                return false;
            }
            const auto middle = std::min(count, begin + width);
            const auto end = std::min(count, begin + span);
            auto left = begin;
            auto right = middle;
            auto output = begin;
            while (left < middle && right < end) {
                destination[output++] =
                    compare(source[right], source[left])
                        ? source[right++]
                        : source[left++];
                if ((++copied_since_checkpoint & 0xFFU) == 0U &&
                    cancelled()) {
                    return false;
                }
            }
            while (left < middle) {
                destination[output++] = source[left++];
                if ((++copied_since_checkpoint & 0xFFU) == 0U &&
                    cancelled()) {
                    return false;
                }
            }
            while (right < end) {
                destination[output++] = source[right++];
                if ((++copied_since_checkpoint & 0xFFU) == 0U &&
                    cancelled()) {
                    return false;
                }
            }
        }

        source_is_values = !source_is_values;
        if (width > count / 2U) {
            break;
        }
        width *= 2U;
    }

    if (!source_is_values) {
        values.swap(scratch);
    }
    return !cancelled();
}

} // namespace

LibraryBuildResult LibrarySnapshot::build(
    const std::vector<AlbumInput>& input,
    const std::atomic_bool* cancelled) noexcept {
    LibraryBuildResult result;
    result.report.input_count = input.size();
    try {
        const auto is_cancelled = [cancelled]() noexcept {
            return cancelled &&
                   cancelled->load(std::memory_order_relaxed);
        };
        if (is_cancelled()) {
            return result;
        }
        if (input.size() > max_library_albums) {
            // Album input is already the worker's deduplicated grouping
            // boundary. A prefix would look authoritative while silently
            // omitting real albums, so capacity overflow fails the complete
            // replacement generation before allocating a candidate snapshot.
            result.report.truncated = true;
            result.report.failed = true;
            return result;
        }
        auto candidate = std::make_shared<LibrarySnapshot>();
        const auto accepted_input = input.size();
        candidate->albums_.reserve(accepted_input);
        std::unordered_set<std::uint64_t> identities;
        identities.reserve(accepted_input);

        for (std::size_t index = 0U;
             index < accepted_input;
             ++index) {
            if ((index & 0x3FU) == 0U && is_cancelled()) {
                return result;
            }
            const auto& source = input[index];
            AlbumRecord next;
            next.artist =
                sanitize_text(source.artist, max_display_characters);
            next.album =
                sanitize_text(source.album, max_display_characters);
            next.year =
                sanitize_text(source.year, max_display_characters);
            next.genre =
                sanitize_text(source.genre, max_display_characters);
            next.folder =
                sanitize_text(source.folder, max_folder_characters);
            if (next.album.empty()) {
                ++result.report.rejected_count;
                continue;
            }
            next.artist_key =
                fold_key(next.artist, max_display_characters);
            next.album_key =
                fold_key(next.album, max_display_characters);
            next.genre_key =
                fold_key(next.genre, max_display_characters);
            next.folder_key =
                fold_key(next.folder, max_folder_characters);
            next.year_number = parse_year(next.year);
            next.track_count =
                std::min(source.track_count, max_album_track_count);
            next.total_seconds =
                normalize_seconds(source.total_seconds);
            next.stable_id =
                source.stable_id == 0U ? derived_id(next)
                                      : source.stable_id;
            if (!identities.insert(next.stable_id).second) {
                ++result.report.duplicate_count;
                continue;
            }
            next.search_blob.reserve(
                next.artist.size() + next.album.size() +
                next.year.size() + next.genre.size() +
                next.folder.size() + 5U);
            next.search_blob = fold_search_key(
                next.artist, max_display_characters);
            next.search_blob.push_back(L'\x1F');
            next.search_blob += fold_search_key(
                next.album, max_display_characters);
            next.search_blob.push_back(L'\x1F');
            next.search_blob += fold_search_key(
                next.year, max_display_characters);
            next.search_blob.push_back(L'\x1F');
            next.search_blob += fold_search_key(
                next.genre, max_display_characters);
            next.search_blob.push_back(L'\x1F');
            next.search_blob += fold_search_key(
                next.folder, max_folder_characters);
            candidate->albums_.push_back(std::move(next));
        }

        std::vector<std::size_t> sort_scratch;
        sort_scratch.resize(candidate->albums_.size());
        for (std::size_t mode = 0U;
             mode < library_view_mode_count;
             ++mode) {
            if (is_cancelled()) {
                return result;
            }
            auto& order_value = candidate->orders_[mode];
            order_value.resize(candidate->albums_.size());
            std::iota(order_value.begin(), order_value.end(), 0U);
            const auto view = static_cast<LibraryViewMode>(mode);
            if (!cancellable_merge_sort(
                order_value,
                sort_scratch,
                [&](std::size_t left, std::size_t right) noexcept {
                    const auto comparison = compare_record(
                        candidate->albums_[left],
                        candidate->albums_[right],
                        view);
                    return comparison != 0
                               ? comparison < 0
                               : left < right;
                },
                is_cancelled)) {
                return result;
            }
        }
        if (is_cancelled()) {
            return result;
        }
        result.report.accepted_count = candidate->albums_.size();
        result.snapshot = std::move(candidate);
        return result;
    } catch (...) {
        result.snapshot.reset();
        result.report.failed = true;
        return result;
    }
}

const AlbumRecord* LibrarySnapshot::album(
    std::size_t index) const noexcept {
    return index < albums_.size() ? &albums_[index] : nullptr;
}

const std::vector<std::size_t>& LibrarySnapshot::order(
    LibraryViewMode mode) const noexcept {
    return orders_[mode_index(mode)];
}

QueryResult LibrarySnapshot::query(
    const LibraryQuery& value,
    const std::atomic_bool* cancelled) const noexcept {
    QueryResult result;
    try {
        const auto is_cancelled = [cancelled]() noexcept {
            return cancelled &&
                   cancelled->load(std::memory_order_relaxed);
        };
        if (is_cancelled()) {
            result.failed = true;
            return result;
        }
        const auto& ordered = order(value.view_mode);
        const auto tokens = search_tokens(value.search_text);
        const auto artist_filter =
            fold_key(value.artist_filter, max_search_characters);
        const auto genre_filter =
            fold_key(value.genre_filter, max_search_characters);
        auto minimum_year = std::clamp(value.minimum_year, 0, 9999);
        auto maximum_year = std::clamp(value.maximum_year, 0, 9999);
        if (minimum_year > maximum_year) {
            std::swap(minimum_year, maximum_year);
        }
        const auto limit =
            std::min(value.result_limit, max_query_results);
        result.album_indices.reserve(std::min(limit, ordered.size()));

        const auto visit = [&](std::size_t album_index) {
            const auto& album_value = albums_[album_index];
            if (!artist_filter.empty() &&
                album_value.artist_key.find(artist_filter) ==
                    std::wstring::npos) {
                return;
            }
            if (!genre_filter.empty() &&
                album_value.genre_key.find(genre_filter) ==
                    std::wstring::npos) {
                return;
            }
            if (album_value.year_number == 0) {
                if (!value.include_unknown_year) {
                    return;
                }
            } else if (
                album_value.year_number < minimum_year ||
                album_value.year_number > maximum_year) {
                return;
            }
            if (!contains_all(album_value.search_blob, tokens)) {
                return;
            }
            ++result.match_count;
            if (result.album_indices.size() < limit) {
                result.album_indices.push_back(album_index);
            } else {
                result.truncated = true;
            }
        };

        if (configuration_policy::normalize_sort_direction(
                static_cast<std::int32_t>(value.direction)) ==
            SortDirection::ascending) {
            std::size_t visited = 0U;
            for (const auto album_index : ordered) {
                if ((visited++ & 0x3FU) == 0U &&
                    is_cancelled()) {
                    result.album_indices.clear();
                    result.match_count = 0U;
                    result.truncated = false;
                    result.failed = true;
                    return result;
                }
                visit(album_index);
            }
        } else {
            std::size_t visited = 0U;
            for (auto iterator = ordered.rbegin();
                 iterator != ordered.rend();
                 ++iterator) {
                if ((visited++ & 0x3FU) == 0U &&
                    is_cancelled()) {
                    result.album_indices.clear();
                    result.match_count = 0U;
                    result.truncated = false;
                    result.failed = true;
                    return result;
                }
                visit(*iterator);
            }
        }
        if (is_cancelled()) {
            result.album_indices.clear();
            result.match_count = 0U;
            result.truncated = false;
            result.failed = true;
        }
    } catch (...) {
        result.album_indices.clear();
        result.match_count = 0U;
        result.truncated = false;
        result.failed = true;
    }
    return result;
}

} // namespace samuel::library_visualizer
