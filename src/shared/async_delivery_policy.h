// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include <atomic>
#include <cstdint>
#include <limits>

namespace samuel::fb2kui::async_delivery_policy {

enum class Failure : std::uint32_t {
    none = 0U,
    library = 1U << 0U,
    projection = 1U << 1U,
    artwork = 1U << 2U,
};

constexpr std::uint32_t mask(Failure value) noexcept {
    return static_cast<std::uint32_t>(value);
}

struct RecoveryPlan {
    bool library = false;
    bool projection = false;
    bool artwork = false;

    constexpr bool empty() const noexcept {
        return !library && !projection && !artwork;
    }
};

constexpr RecoveryPlan plan(std::uint32_t failures) noexcept {
    return {
        (failures & mask(Failure::library)) != 0U,
        (failures & mask(Failure::projection)) != 0U,
        (failures & mask(Failure::artwork)) != 0U};
}

constexpr std::uint64_t next_window_epoch(
    std::uint64_t current) noexcept {
    return current == std::numeric_limits<std::uint64_t>::max()
               ? 1U
               : current + 1U;
}

constexpr bool accepts_window_epoch(
    std::uint64_t current,
    std::uint64_t requested,
    bool window_bound) noexcept {
    return window_bound && requested != 0U &&
           requested == current;
}

// Worker-safe, allocation-free failure handoff. Payload ownership remains in
// the caller's bounded bridge; this mailbox only makes its availability
// visible to the window thread. exchange() gives each failure bit exact-once
// recovery while a concurrent note() is either consumed now or on the next
// wakeup.
class FailureMailbox final {
public:
    void note(Failure failure) noexcept {
        failures_.fetch_or(mask(failure), std::memory_order_release);
    }

    std::uint32_t consume() noexcept {
        return failures_.exchange(0U, std::memory_order_acq_rel);
    }

    bool pending() const noexcept {
        return failures_.load(std::memory_order_acquire) != 0U;
    }

private:
    std::atomic<std::uint32_t> failures_{0U};
};

} // namespace samuel::fb2kui::async_delivery_policy
