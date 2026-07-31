// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace samuel::fb2kui::diagnostics {

enum class Event : std::uint8_t {
    panel_lifecycle = 0,
    renderer_backend,
    library_rebuild,
    library_commit,
    projection_commit,
    background_request,
    background_commit,
    background_failure,
    scheduler_saturated,
    count
};

struct Decision {
    bool emit = false;
    std::uint32_t suppressed = 0U;
};

// Fixed-memory token bucket plus per-event duplicate coalescing. Automatic
// diagnostics can emit an initial burst of four records, refill one token
// every five seconds, and repeat the same event at most once per ten seconds.
// No message text, paths, tags, artwork, or credentials are retained.
class ConsoleDiagnosticsPolicy final {
public:
    static constexpr std::uint32_t burst = 4U;
    static constexpr std::uint64_t refill_ms = 5000U;
    static constexpr std::uint64_t duplicate_window_ms = 10000U;

    Decision consider(
        bool enabled,
        Event event,
        std::uint64_t now_ms) noexcept {
        if (!enabled) {
            if (enabled_) {
                reset();
            }
            return {};
        }
        if (!enabled_) {
            reset_at(now_ms);
            enabled_ = true;
        } else if (now_ms < last_clock_ms_) {
            reset_at(now_ms);
            enabled_ = true;
        }
        last_clock_ms_ = now_ms;
        refill(now_ms);

        const auto index = static_cast<std::size_t>(event);
        if (index >= entries_.size()) {
            return {};
        }
        auto& entry = entries_[index];
        if (entry.seen &&
            now_ms - entry.last_seen_ms < duplicate_window_ms) {
            increment(entry.suppressed);
            return {};
        }
        entry.seen = true;
        entry.last_seen_ms = now_ms;
        if (tokens_ == 0U) {
            increment(entry.suppressed);
            return {};
        }
        --tokens_;
        const auto suppressed = entry.suppressed;
        entry.suppressed = 0U;
        return {true, suppressed};
    }

    void reset() noexcept {
        entries_ = {};
        tokens_ = burst;
        last_refill_ms_ = 0U;
        last_clock_ms_ = 0U;
        enabled_ = false;
    }

private:
    struct Entry {
        std::uint64_t last_seen_ms = 0U;
        std::uint32_t suppressed = 0U;
        bool seen = false;
    };

    static void increment(std::uint32_t& value) noexcept {
        if (value != UINT32_MAX) {
            ++value;
        }
    }

    void reset_at(std::uint64_t now_ms) noexcept {
        entries_ = {};
        tokens_ = burst;
        last_refill_ms_ = now_ms;
        last_clock_ms_ = now_ms;
    }

    void refill(std::uint64_t now_ms) noexcept {
        if (now_ms < last_refill_ms_) {
            last_refill_ms_ = now_ms;
            tokens_ = burst;
            return;
        }
        const auto elapsed = now_ms - last_refill_ms_;
        const auto gained = elapsed / refill_ms;
        if (gained == 0U) {
            return;
        }
        tokens_ = static_cast<std::uint32_t>(
            std::min<std::uint64_t>(
                burst,
                static_cast<std::uint64_t>(tokens_) + gained));
        last_refill_ms_ += gained * refill_ms;
    }

    std::array<
        Entry,
        static_cast<std::size_t>(Event::count)> entries_{};
    std::uint32_t tokens_ = burst;
    std::uint64_t last_refill_ms_ = 0U;
    std::uint64_t last_clock_ms_ = 0U;
    bool enabled_ = false;
};

inline const char* event_name(Event event) noexcept {
    switch (event) {
    case Event::panel_lifecycle:
        return "panel-lifecycle";
    case Event::renderer_backend:
        return "renderer-backend";
    case Event::library_rebuild:
        return "library-rebuild";
    case Event::library_commit:
        return "library-commit";
    case Event::projection_commit:
        return "projection-commit";
    case Event::background_request:
        return "background-request";
    case Event::background_commit:
        return "background-commit";
    case Event::background_failure:
        return "background-failure";
    case Event::scheduler_saturated:
        return "scheduler-saturated";
    case Event::count:
    default:
        return "unknown";
    }
}

} // namespace samuel::fb2kui::diagnostics
