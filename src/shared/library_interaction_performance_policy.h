#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>

// Dependency-free policy used by the Library Visualizer UI boundary.
//
// The window thread must apply every selection mutation immediately.  Work
// which does not define selection semantics is accumulated here. Bounded
// presentation commits at most once per frame; heavier selection hand-off,
// palette, and artwork work commits once after navigation settles. Repeated
// input never restarts the frame deadline, so a continuous key-repeat stream
// cannot starve local feedback.
namespace samuel::library_visualizer::interaction_performance_policy {

inline constexpr std::size_t no_row =
    std::numeric_limits<std::size_t>::max();
inline constexpr std::uint32_t frame_interval_ms = 16U;
// Host selection publication is independently fixed to four frame intervals.
// Unlike the trailing heavy-work timer this deadline is not restarted, so a
// deliberate click propagates promptly and a held key is capped at 15.625
// complete-album handoffs per second.
inline constexpr std::uint32_t selection_handoff_interval_ms = 64U;
inline constexpr std::uint32_t library_mutation_debounce_ms = 280U;
inline constexpr std::uint32_t library_startup_debounce_ms = 1100U;
// Twenty navigation actions over three seconds arrive roughly every 150 ms.
// Keep the derived-work quiet window comfortably above that cadence while
// remaining well below a deliberate half-second pause.
inline constexpr std::uint32_t navigation_settle_ms = 240U;
inline constexpr std::uint64_t navigation_animation_quiet_ms =
    navigation_settle_ms;

enum class LibraryRebuildCause : std::uint8_t {
    startup = 0U,
    mutation = 1U,
};

enum class LibraryRebuildAdmission : std::uint8_t {
    wait_for_initialization = 0U,
    startup_debounce = 1U,
    mutation_debounce = 2U,
};

struct LibraryRebuildPlan final {
    LibraryRebuildAdmission admission =
        LibraryRebuildAdmission::wait_for_initialization;
    std::uint32_t delay_ms = 0U;

    constexpr bool may_snapshot() const noexcept {
        return admission !=
            LibraryRebuildAdmission::wait_for_initialization;
    }
};

// library_callback_v2 can report item batches while foobar2000 is still
// constructing its initial Media Library. get_all_items() is not an
// authoritative snapshot until library_manager_v4::is_initialized() becomes
// true. Treat every pre-initialization callback as startup work so a partial
// album (and its representative artwork handle) can never be published.
constexpr LibraryRebuildPlan plan_library_rebuild(
    bool library_initialized,
    LibraryRebuildCause cause) noexcept {
    if (!library_initialized) {
        return {};
    }
    return cause == LibraryRebuildCause::startup
               ? LibraryRebuildPlan{
                     LibraryRebuildAdmission::startup_debounce,
                     library_startup_debounce_ms}
               : LibraryRebuildPlan{
                     LibraryRebuildAdmission::mutation_debounce,
                     library_mutation_debounce_ms};
}

// A transition or sustained navigation stream must never restart a long
// transition for every message. The first isolated step may animate; an input
// received while it is still moving snaps to the new authoritative target.
// Subsequent steps inside the quiet window remain snapped. The window is
// extended by each step and naturally rearms after the user pauses.
class NavigationAnimationGate {
public:
    constexpr bool allow(
        std::uint64_t now_ms,
        bool animation_requested,
        bool transition_active = false) noexcept {
        const bool in_burst =
            has_sample_ && now_ms >= last_input_ms_ &&
            now_ms - last_input_ms_ <=
                navigation_animation_quiet_ms;
        last_input_ms_ = now_ms;
        has_sample_ = true;
        return animation_requested && !transition_active && !in_burst;
    }

    constexpr void reset() noexcept {
        last_input_ms_ = 0U;
        has_sample_ = false;
    }

private:
    std::uint64_t last_input_ms_ = 0U;
    bool has_sample_ = false;
};

enum class DeferredEffect : std::uint32_t {
    none = 0U,
    publish_selection = 1U << 0U,
    refresh_palette = 1U << 1U,
    refresh_artwork_requests = 1U << 2U,
    repaint_stage = 1U << 3U,
    repaint_rows = 1U << 4U,
    repaint_row_viewport = 1U << 5U,
    repaint_toolbar = 1U << 6U,
    repaint_full_layout = 1U << 7U,
    // Latest-only selected render-class-0 request; never the prefetch batch.
    request_selected_artwork = 1U << 8U,
    // Header plus virtual row viewport only. Column-drag previews never dirty
    // the artwork stage or schedule secondary work.
    repaint_table = 1U << 9U,
    // Re-resolve one hover/highlight title owner at the next interaction commit.
    // Rapid pointer and keyboard changes collapse to the latest owner.
    refresh_marquee_owner = 1U << 10U,
};

constexpr DeferredEffect operator|(
    DeferredEffect left,
    DeferredEffect right) noexcept {
    return static_cast<DeferredEffect>(
        static_cast<std::uint32_t>(left) |
        static_cast<std::uint32_t>(right));
}

constexpr DeferredEffect operator&(
    DeferredEffect left,
    DeferredEffect right) noexcept {
    return static_cast<DeferredEffect>(
        static_cast<std::uint32_t>(left) &
        static_cast<std::uint32_t>(right));
}

constexpr bool has_effect(
    DeferredEffect value,
    DeferredEffect requested) noexcept {
    return (value & requested) != DeferredEffect::none;
}

constexpr DeferredEffect without_effect(
    DeferredEffect value,
    DeferredEffect removed) noexcept {
    return static_cast<DeferredEffect>(
        static_cast<std::uint32_t>(value) &
        ~static_cast<std::uint32_t>(removed));
}

constexpr DeferredEffect fixed_handoff_effects(
    DeferredEffect value) noexcept {
    return value &
           (DeferredEffect::publish_selection |
            DeferredEffect::request_selected_artwork);
}

struct DirtyRows {
    std::size_t begin = no_row;
    std::size_t end = no_row; // Inclusive.

    constexpr bool empty() const noexcept {
        return begin == no_row || end == no_row || end < begin;
    }
};

constexpr DirtyRows include_row(
    DirtyRows value,
    std::size_t row) noexcept {
    if (row == no_row) {
        return value;
    }
    if (value.empty()) {
        return {row, row};
    }
    value.begin = std::min(value.begin, row);
    value.end = std::max(value.end, row);
    return value;
}

// Snapshot returned by consume().  The revision is diagnostic only; callers
// use it to prove that all mutations were observed even when secondary work
// was collapsed into one frame.
struct EffectBatch {
    DeferredEffect effects = DeferredEffect::none;
    DirtyRows dirty_rows{};
    std::uint64_t revision = 0U;

    constexpr bool empty() const noexcept {
        return effects == DeferredEffect::none;
    }
};

class EffectAccumulator {
public:
    // Returns true only when the owner must arm a new frame timer.  Once armed,
    // further note() calls merge work without moving the deadline.
    constexpr bool note(
        DeferredEffect effects,
        std::size_t previous_row = no_row,
        std::size_t current_row = no_row) noexcept {
        if (effects == DeferredEffect::none) {
            return false;
        }
        effects_ = effects_ | effects;
        if (has_effect(effects, DeferredEffect::repaint_rows)) {
            dirty_rows_ = include_row(dirty_rows_, previous_row);
            dirty_rows_ = include_row(dirty_rows_, current_row);
        }
        ++revision_;
        const bool must_arm = !timer_armed_;
        timer_armed_ = true;
        return must_arm;
    }

    constexpr bool timer_armed() const noexcept {
        return timer_armed_;
    }

    constexpr std::uint64_t revision() const noexcept {
        return revision_;
    }

    constexpr EffectBatch consume() noexcept {
        const EffectBatch result{effects_, dirty_rows_, revision_};
        effects_ = DeferredEffect::none;
        dirty_rows_ = {};
        timer_armed_ = false;
        return result;
    }

    constexpr void cancel() noexcept {
        effects_ = DeferredEffect::none;
        dirty_rows_ = {};
        timer_armed_ = false;
    }

private:
    DeferredEffect effects_ = DeferredEffect::none;
    DirtyRows dirty_rows_{};
    std::uint64_t revision_ = 0U;
    bool timer_armed_ = false;
};

// Complete-album host publication and the selected render-class-0 cover
// request share one fixed, non-restarting deadline. note() updates the
// revision/latest target but asks the owner to arm a timer only when no
// handoff is pending. Full artwork-window/prefetch work remains settled.
class HandoffEffectAccumulator {
public:
    constexpr bool note(DeferredEffect effects) noexcept {
        effects = fixed_handoff_effects(effects);
        if (effects == DeferredEffect::none) {
            return false;
        }
        effects_ = effects_ | effects;
        ++revision_;
        const bool must_arm = !pending_;
        pending_ = true;
        return must_arm;
    }

    constexpr bool pending() const noexcept {
        return pending_;
    }

    constexpr std::uint64_t revision() const noexcept {
        return revision_;
    }

    constexpr EffectBatch consume() noexcept {
        if (!pending_) {
            return {};
        }
        pending_ = false;
        const EffectBatch result{effects_, {}, revision_};
        effects_ = DeferredEffect::none;
        return result;
    }

    constexpr void cancel() noexcept {
        effects_ = DeferredEffect::none;
        pending_ = false;
    }

private:
    DeferredEffect effects_ = DeferredEffect::none;
    std::uint64_t revision_ = 0U;
    bool pending_ = false;
};

// Heavy navigation effects are latest-wins and intentionally use a trailing
// debounce. Every note restarts the owner's quiet timer, so sustained input
// keeps palette extraction and artwork queue recalculation out of the hot
// path without delaying local selection identity or the bounded host handoff.
class SettledEffectAccumulator {
public:
    constexpr bool note(DeferredEffect effects) noexcept {
        effects = without_effect(
            without_effect(
                effects, DeferredEffect::publish_selection),
            DeferredEffect::request_selected_artwork);
        if (effects == DeferredEffect::none) {
            return false;
        }
        effects_ = effects_ | effects;
        ++revision_;
        pending_ = true;
        return true;
    }

    constexpr bool pending() const noexcept {
        return pending_;
    }

    constexpr std::uint64_t revision() const noexcept {
        return revision_;
    }

    constexpr EffectBatch consume() noexcept {
        const EffectBatch result{effects_, {}, revision_};
        effects_ = DeferredEffect::none;
        pending_ = false;
        return result;
    }

    constexpr void cancel() noexcept {
        effects_ = DeferredEffect::none;
        pending_ = false;
    }

private:
    DeferredEffect effects_ = DeferredEffect::none;
    std::uint64_t revision_ = 0U;
    bool pending_ = false;
};

enum class SearchApply : std::uint8_t {
    none = 0U,
    debounce_filtered_projection,
    request_full_projection_now,
};

enum class TimerFallback : std::uint8_t {
    wait_for_timer = 0U,
    request_immediately,
};

constexpr TimerFallback timer_fallback(
    bool timer_was_armed) noexcept {
    return timer_was_armed
               ? TimerFallback::wait_for_timer
               : TimerFallback::request_immediately;
}

constexpr bool is_query_spacing(wchar_t value) noexcept {
    return value == L' ' || value == L'\t' || value == L'\r' ||
           value == L'\n' || value == L'\f' || value == L'\v';
}

constexpr bool normalized_query_empty(
    std::wstring_view value) noexcept {
    for (const auto character : value) {
        if (!is_query_spacing(character)) {
            return false;
        }
    }
    return true;
}

constexpr SearchApply classify_search_edit(
    std::wstring_view previous,
    std::wstring_view current) noexcept {
    if (previous == current) {
        return SearchApply::none;
    }
    return normalized_query_empty(current)
               ? SearchApply::request_full_projection_now
               : SearchApply::debounce_filtered_projection;
}

struct SearchAnchor {
    std::uint64_t album_token = 0U;
    std::size_t album_row = no_row;
    std::size_t first_visible_row = 0U;
    std::size_t focused_track = no_row;
    bool expanded = false;

    constexpr bool valid() const noexcept {
        return album_token != 0U && album_row != no_row;
    }
};

struct ProjectionRestore {
    std::size_t selected_row = no_row;
    std::size_t first_visible_row = 0U;
    std::size_t focused_track = no_row;
    bool restore_expanded = false;
};

// matched_anchor_row is supplied by the panel's existing stable-token index.
// If the token disappeared during a library rebuild, the old ordinal is
// clamped instead of leaving selection/viewport outside the full projection.
constexpr ProjectionRestore restore_full_projection(
    const SearchAnchor& anchor,
    std::size_t matched_anchor_row,
    std::size_t result_count,
    std::size_t visible_rows) noexcept {
    if (result_count == 0U) {
        return {};
    }
    std::size_t selected = no_row;
    bool matched = false;
    if (matched_anchor_row != no_row &&
        matched_anchor_row < result_count) {
        selected = matched_anchor_row;
        matched = true;
    } else if (anchor.album_row != no_row) {
        selected = std::min(anchor.album_row, result_count - 1U);
    } else {
        selected = 0U;
    }

    const auto capacity = std::max<std::size_t>(1U, visible_rows);
    const auto maximum_first =
        result_count > capacity ? result_count - capacity : 0U;
    auto first = std::min(anchor.first_visible_row, maximum_first);
    if (selected < first) {
        first = selected;
    } else if (selected - first >= capacity) {
        first = std::min(
            maximum_first, selected - capacity + 1U);
    }

    return {
        selected,
        first,
        matched && anchor.expanded ? anchor.focused_track : no_row,
        matched && anchor.expanded};
}

} // namespace
// samuel::library_visualizer::interaction_performance_policy
