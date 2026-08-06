// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace samuel::library_visualizer::table_interaction_policy {

enum class Column : std::uint8_t {
    cover = 0,
    artist,
    album,
    year,
    tracks,
    count,
};

inline constexpr std::size_t column_count =
    static_cast<std::size_t>(Column::count);
inline constexpr std::uint64_t automatic_width_profile = 0U;
inline constexpr unsigned column_weight_bits = 10U;
inline constexpr std::uint16_t minimum_column_weight = 1U;
inline constexpr std::uint16_t maximum_column_weight =
    (1U << column_weight_bits) - 1U;
inline constexpr std::uint64_t column_weight_mask = maximum_column_weight;
inline constexpr std::uint64_t width_profile_mask =
    (std::uint64_t{1U} << (column_count * column_weight_bits)) - 1U;

// These preferences preserve the legacy 38/62 Artist/Album relationship and
// give the compact numeric columns useful widths when they become visible.
// The all-zero persisted profile bypasses this table and keeps the exact
// legacy layout; these values are used only after the user begins resizing.
inline constexpr std::array<std::uint16_t, column_count>
    default_column_weights{{96U, 380U, 620U, 112U, 96U}};
inline constexpr std::array<int, column_count> minimum_column_width_dip{{
    24, 48, 64, 40, 40}};

inline constexpr std::int32_t minimum_marquee_hover_delay_ms = 250;
inline constexpr std::int32_t maximum_marquee_hover_delay_ms = 3000;
inline constexpr std::int32_t default_marquee_hover_delay_ms = 800;
inline constexpr std::array<int, 6> marquee_hover_delay_ms{{
    400, 600, 800, 1100, 1500, 2000}};
inline constexpr int marquee_speed_dip_per_second = 30;
inline constexpr std::uint32_t marquee_frame_interval_ms = 16U;
inline constexpr std::uint32_t marquee_end_pause_ms = 700U;
inline constexpr std::size_t no_row =
    std::numeric_limits<std::size_t>::max();

constexpr std::size_t index_of(Column column) noexcept {
    const auto index = static_cast<std::size_t>(column);
    return index < column_count ? index : column_count;
}

struct Visibility {
    std::array<bool, column_count> values{};

    constexpr bool visible(Column column) const noexcept {
        const auto index = index_of(column);
        return index < column_count && values[index];
    }

    constexpr std::size_t count() const noexcept {
        std::size_t result = 0U;
        for (const bool value : values) {
            result += static_cast<std::size_t>(value);
        }
        return result;
    }
};

struct Widths {
    std::array<int, column_count> pixels{};
    int total_px = 0;
};

struct Band {
    int x = 0;
    int width = 0;
};

struct SeparatorHit {
    bool hit = false;
    Column left = Column::count;
    Column right = Column::count;
    int boundary_x = 0;
};

struct ResizeResult {
    bool valid = false;
    bool changed = false;
    std::uint64_t profile = automatic_width_profile;
    Widths widths{};
};

namespace detail {

constexpr int clamp_int(int value, int minimum, int maximum) noexcept {
    return value < minimum
               ? minimum
               : value > maximum ? maximum : value;
}

constexpr int scale_dip(int dip, int dpi_percent) noexcept {
    const auto bounded_dip = clamp_int(dip, 0, 4096);
    const auto bounded_dpi = clamp_int(dpi_percent, 50, 400);
    return static_cast<int>(
        (static_cast<std::int64_t>(bounded_dip) * bounded_dpi + 50) /
        100);
}

constexpr std::uint16_t clamp_weight(std::uint64_t value) noexcept {
    return static_cast<std::uint16_t>(
        value < minimum_column_weight
            ? minimum_column_weight
            : value > maximum_column_weight
                  ? maximum_column_weight
                  : value);
}

constexpr std::uint32_t bounded_wake(std::uint64_t value) noexcept {
    return static_cast<std::uint32_t>(std::min<std::uint64_t>(
        std::max<std::uint64_t>(1U, value),
        std::numeric_limits<std::uint32_t>::max()));
}

} // namespace detail

constexpr std::uint64_t pack_width_profile(
    const std::array<std::uint16_t, column_count>& weights) noexcept {
    std::uint64_t result = 0U;
    for (std::size_t index = 0U; index < column_count; ++index) {
        result |= static_cast<std::uint64_t>(
                      detail::clamp_weight(weights[index]))
                  << (index * column_weight_bits);
    }
    return result;
}

constexpr std::uint64_t normalize_width_profile(
    std::uint64_t profile) noexcept {
    profile &= width_profile_mask;
    if (profile == automatic_width_profile) {
        return automatic_width_profile;
    }
    std::array<std::uint16_t, column_count> weights{};
    for (std::size_t index = 0U; index < column_count; ++index) {
        const auto decoded = static_cast<std::uint16_t>(
            (profile >> (index * column_weight_bits)) &
            column_weight_mask);
        weights[index] = decoded == 0U
                             ? default_column_weights[index]
                             : decoded;
    }
    return pack_width_profile(weights);
}

constexpr std::array<std::uint16_t, column_count> width_weights(
    std::uint64_t profile) noexcept {
    profile = normalize_width_profile(profile);
    if (profile == automatic_width_profile) {
        return default_column_weights;
    }
    std::array<std::uint16_t, column_count> result{};
    for (std::size_t index = 0U; index < column_count; ++index) {
        result[index] = static_cast<std::uint16_t>(
            (profile >> (index * column_weight_bits)) &
            column_weight_mask);
    }
    return result;
}

inline Widths resolve_widths(
    int available_width_px,
    int dpi_percent,
    const Visibility& visibility,
    std::uint64_t profile) noexcept {
    Widths result;
    const auto available = std::max(0, available_width_px);
    result.total_px = available;
    if (available == 0 || visibility.count() == 0U) {
        return result;
    }

    const auto weights = width_weights(profile);
    std::array<int, column_count> minimums{};
    std::int64_t minimum_total = 0;
    std::int64_t weight_total = 0;
    for (std::size_t index = 0U; index < column_count; ++index) {
        if (!visibility.values[index]) {
            continue;
        }
        minimums[index] = detail::scale_dip(
            minimum_column_width_dip[index], dpi_percent);
        minimum_total += minimums[index];
        weight_total += weights[index];
    }

    if (available < minimum_total) {
        auto remaining = static_cast<std::int64_t>(available);
        auto remaining_basis = minimum_total;
        std::size_t remaining_columns = visibility.count();
        for (std::size_t index = 0U; index < column_count; ++index) {
            if (!visibility.values[index]) {
                continue;
            }
            --remaining_columns;
            const auto width = remaining_columns == 0U
                                   ? remaining
                                   : remaining * minimums[index] /
                                         std::max<std::int64_t>(
                                             1, remaining_basis);
            result.pixels[index] = static_cast<int>(width);
            remaining -= width;
            remaining_basis -= minimums[index];
        }
        return result;
    }

    auto remaining_extra =
        static_cast<std::int64_t>(available) - minimum_total;
    auto remaining_weight = weight_total;
    std::size_t remaining_columns = visibility.count();
    for (std::size_t index = 0U; index < column_count; ++index) {
        if (!visibility.values[index]) {
            continue;
        }
        --remaining_columns;
        const auto extra = remaining_columns == 0U
                               ? remaining_extra
                               : remaining_extra * weights[index] /
                                     std::max<std::int64_t>(
                                         1, remaining_weight);
        result.pixels[index] = minimums[index] +
                               static_cast<int>(extra);
        remaining_extra -= extra;
        remaining_weight -= weights[index];
    }
    return result;
}

inline std::uint64_t width_profile_from_pixels(
    const Widths& widths,
    int dpi_percent,
    const Visibility& visibility,
    std::uint64_t previous_profile) noexcept {
    auto weights = width_weights(previous_profile);
    std::array<std::uint64_t, column_count> flexible{};
    std::uint64_t maximum_flexible = 0U;
    for (std::size_t index = 0U; index < column_count; ++index) {
        if (!visibility.values[index]) {
            continue;
        }
        const auto minimum = detail::scale_dip(
            minimum_column_width_dip[index], dpi_percent);
        const auto value = std::max(
            1, widths.pixels[index] - minimum);
        flexible[index] = static_cast<std::uint64_t>(value);
        maximum_flexible = std::max(maximum_flexible, flexible[index]);
    }
    if (maximum_flexible == 0U) {
        return pack_width_profile(weights);
    }
    for (std::size_t index = 0U; index < column_count; ++index) {
        if (!visibility.values[index]) {
            continue;
        }
        const auto scaled =
            (flexible[index] * maximum_column_weight +
             maximum_flexible / 2U) /
            maximum_flexible;
        weights[index] = detail::clamp_weight(scaled);
    }
    return pack_width_profile(weights);
}

constexpr bool adjacent_visible_columns(
    const Visibility& visibility,
    Column left,
    Column right) noexcept {
    const auto left_index = index_of(left);
    const auto right_index = index_of(right);
    if (left_index >= column_count || right_index >= column_count ||
        left_index >= right_index || !visibility.values[left_index] ||
        !visibility.values[right_index]) {
        return false;
    }
    for (auto index = left_index + 1U; index < right_index; ++index) {
        if (visibility.values[index]) {
            return false;
        }
    }
    return true;
}

inline SeparatorHit find_separator(
    const std::array<Band, column_count>& bands,
    const Visibility& visibility,
    int x,
    int hit_radius_px) noexcept {
    SeparatorHit result;
    const auto radius = std::max(0, hit_radius_px);
    std::int64_t closest = static_cast<std::int64_t>(radius) + 1;
    std::size_t previous = column_count;
    for (std::size_t index = 0U; index < column_count; ++index) {
        if (!visibility.values[index]) {
            continue;
        }
        if (previous != column_count) {
            const auto left_right =
                static_cast<std::int64_t>(bands[previous].x) +
                std::max(0, bands[previous].width);
            const auto right_left =
                static_cast<std::int64_t>(bands[index].x);
            const auto boundary = left_right +
                                  (right_left - left_right) / 2;
            const auto distance = std::max<std::int64_t>(
                boundary - static_cast<std::int64_t>(x),
                static_cast<std::int64_t>(x) - boundary);
            if (distance <= radius && distance < closest) {
                result.hit = true;
                result.left = static_cast<Column>(previous);
                result.right = static_cast<Column>(index);
                result.boundary_x = static_cast<int>(std::clamp<std::int64_t>(
                    boundary,
                    std::numeric_limits<int>::min(),
                    std::numeric_limits<int>::max()));
                closest = distance;
            }
        }
        previous = index;
    }
    return result;
}

inline ResizeResult resize_adjacent(
    std::uint64_t starting_profile,
    const Widths& starting_widths,
    int dpi_percent,
    const Visibility& visibility,
    Column left,
    Column right,
    int delta_px) noexcept {
    ResizeResult result;
    result.valid = adjacent_visible_columns(visibility, left, right);
    result.profile = normalize_width_profile(starting_profile);
    result.widths = starting_widths;
    if (!result.valid || delta_px == 0) {
        return result;
    }

    const auto base_profile =
        result.profile == automatic_width_profile
            ? width_profile_from_pixels(
                  starting_widths,
                  dpi_percent,
                  visibility,
                  automatic_width_profile)
            : result.profile;
    const auto left_index = index_of(left);
    const auto right_index = index_of(right);
    const auto pair_pixels = std::max<std::int64_t>(
        0,
        static_cast<std::int64_t>(
            std::max(0, starting_widths.pixels[left_index])) +
            std::max(0, starting_widths.pixels[right_index]));
    if (pair_pixels == 0) {
        return result;
    }

    const auto old_left = static_cast<std::int64_t>(
        std::max(0, starting_widths.pixels[left_index]));
    auto minimum_left = static_cast<std::int64_t>(
        detail::scale_dip(
            minimum_column_width_dip[left_index], dpi_percent));
    auto maximum_left =
        pair_pixels -
        detail::scale_dip(
            minimum_column_width_dip[right_index], dpi_percent);
    if (minimum_left > maximum_left) {
        // A severely compressed table already lies below both nominal DIP
        // minima. Keep its coherent split instead of invoking clamp with an
        // inverted range or jumping a divider on the first pointer pixel.
        minimum_left = std::clamp<std::int64_t>(
            old_left, 0, pair_pixels);
        maximum_left = minimum_left;
    }
    const auto requested_left =
        old_left + static_cast<std::int64_t>(delta_px);
    const auto new_left = std::clamp<std::int64_t>(
        requested_left, minimum_left, maximum_left);
    if (new_left == old_left) {
        return result;
    }

    auto adjusted = starting_widths;
    adjusted.pixels[left_index] =
        static_cast<int>(new_left);
    adjusted.pixels[right_index] =
        static_cast<int>(pair_pixels - new_left);
    result.profile = width_profile_from_pixels(
        adjusted,
        dpi_percent,
        visibility,
        base_profile);
    result.widths = resolve_widths(
        starting_widths.total_px,
        dpi_percent,
        visibility,
        result.profile);
    result.changed = result.profile !=
                     normalize_width_profile(starting_profile);
    return result;
}

constexpr std::int32_t normalize_marquee_hover_delay_ms(
    std::int64_t value) noexcept {
    return static_cast<std::int32_t>(
        value < minimum_marquee_hover_delay_ms
            ? minimum_marquee_hover_delay_ms
            : value > maximum_marquee_hover_delay_ms
                  ? maximum_marquee_hover_delay_ms
                  : value);
}

struct MarqueePlan {
    bool eligible = false;
    bool waiting_for_dwell = false;
    bool animating = false;
    float offset_px = 0.0F;
    std::uint32_t next_wake_ms = 0U;
};

enum class MarqueeSource : std::uint8_t {
    none = 0U,
    highlighted,
    hovered,
};

enum class MarqueeItem : std::uint8_t {
    none = 0U,
    album,
    track,
};

struct MarqueeTarget {
    MarqueeSource source = MarqueeSource::none;
    MarqueeItem item = MarqueeItem::none;
    std::uint64_t stable_album_token = 0U;
    std::size_t track_index = no_row;
    std::size_t row = no_row;
    int text_extent_px = 0;
    int viewport_extent_px = 0;

    constexpr bool valid() const noexcept {
        if (source == MarqueeSource::none ||
            item == MarqueeItem::none ||
            stable_album_token == 0U || row == no_row) {
            return false;
        }
        return item != MarqueeItem::track ||
               track_index != no_row;
    }

    constexpr bool operator==(
        const MarqueeTarget& other) const noexcept {
        return source == other.source && item == other.item &&
               stable_album_token == other.stable_album_token &&
               track_index == other.track_index && row == other.row &&
               text_extent_px == other.text_extent_px &&
               viewport_extent_px == other.viewport_extent_px;
    }
};

constexpr MarqueeTarget choose_marquee_target(
    const MarqueeTarget& hovered,
    const MarqueeTarget& highlighted) noexcept {
    // Pointer ownership has precedence even when its text fits. Otherwise a
    // fitting title under the pointer would animate a different highlighted row.
    return hovered.valid() ? hovered : highlighted;
}

class MarqueeState {
public:
    constexpr bool resolve(
        const MarqueeTarget& target,
        std::uint64_t now_ms) noexcept {
        if (!target.valid()) {
            const bool changed = active_;
            reset();
            return changed;
        }
        const auto overflow = std::max(
            0,
            std::max(0, target.text_extent_px) -
                std::max(0, target.viewport_extent_px));
        if (active_ && target_ == target &&
            overflow_px_ == overflow) {
            return false;
        }
        active_ = true;
        target_ = target;
        overflow_px_ = overflow;
        dwell_started_ms_ = now_ms;
        return true;
    }

    constexpr bool leave() noexcept {
        const bool changed = active_;
        reset();
        return changed;
    }

    constexpr void reset() noexcept {
        active_ = false;
        target_ = {};
        overflow_px_ = 0;
        dwell_started_ms_ = 0U;
    }

    constexpr bool active() const noexcept { return active_; }
    constexpr bool hovered() const noexcept {
        return active_ &&
               target_.source == MarqueeSource::hovered;
    }
    constexpr const MarqueeTarget& target() const noexcept {
        return target_;
    }
    constexpr MarqueeSource source() const noexcept {
        return target_.source;
    }
    constexpr MarqueeItem item() const noexcept {
        return target_.item;
    }
    constexpr std::uint64_t stable_album_token() const noexcept {
        return target_.stable_album_token;
    }
    constexpr std::size_t track_index() const noexcept {
        return target_.track_index;
    }
    constexpr std::size_t row() const noexcept { return target_.row; }
    constexpr int overflow_px() const noexcept { return overflow_px_; }

    MarqueePlan sample(
        std::uint64_t now_ms,
        std::int64_t hover_delay_ms,
        int dpi_percent) const noexcept {
        MarqueePlan result;
        if (!active_ || !target_.valid() ||
            overflow_px_ <= 0) {
            return result;
        }
        result.eligible = true;
        const auto delay = static_cast<std::uint64_t>(
            normalize_marquee_hover_delay_ms(hover_delay_ms));
        const auto elapsed = now_ms >= dwell_started_ms_
                                 ? now_ms - dwell_started_ms_
                                 : 0U;
        if (elapsed < delay) {
            // One bounded dwell wake is sufficient; high-frequency motion
            // timing does not begin before the configured threshold.
            result.waiting_for_dwell = true;
            result.next_wake_ms = detail::bounded_wake(delay - elapsed);
            return result;
        }

        result.animating = true;
        const auto speed = static_cast<std::uint64_t>(std::max(
            1,
            detail::scale_dip(
                marquee_speed_dip_per_second, dpi_percent)));
        const auto travel_ms = std::max<std::uint64_t>(
            1U,
            (static_cast<std::uint64_t>(overflow_px_) * 1000U +
             speed - 1U) /
                speed);
        const auto cycle_ms = travel_ms + marquee_end_pause_ms;
        const auto phase = (elapsed - delay) % cycle_ms;
        if (phase < travel_ms) {
            const auto offset = std::min<double>(
                static_cast<double>(overflow_px_),
                static_cast<double>(phase) *
                    static_cast<double>(speed) / 1000.0);
            result.offset_px = static_cast<float>(offset);
            result.next_wake_ms = detail::bounded_wake(
                std::min<std::uint64_t>(
                    marquee_frame_interval_ms, travel_ms - phase));
        } else {
            result.offset_px = static_cast<float>(overflow_px_);
            result.next_wake_ms = detail::bounded_wake(
                cycle_ms - phase);
        }
        return result;
    }

private:
    bool active_ = false;
    MarqueeTarget target_{};
    int overflow_px_ = 0;
    std::uint64_t dwell_started_ms_ = 0U;
};

static_assert(column_count == 5U);
static_assert(normalize_width_profile(automatic_width_profile) ==
              automatic_width_profile);
static_assert(normalize_marquee_hover_delay_ms(
                  default_marquee_hover_delay_ms) ==
              default_marquee_hover_delay_ms);

} // namespace samuel::library_visualizer::table_interaction_policy
