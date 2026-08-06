// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include "../shared/artwork_cache_policy.h"

#include <Windows.h>
#include <mmsystem.h>
#include <objidl.h>

#include <SDK/foobar2000.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>

namespace samuel::fb2kui {

// Main-thread facade over foobar2000 2.x's asynchronous image loader.
//
// Threading contract:
// - Construct, destroy, and call every public method on foobar2000's main
//   thread. In particular, request() must be called from model/event code and
//   never from WM_PAINT.
// - get() and touch() are memory-only operations and are safe to use while
//   preparing a paint pass. They never probe the filesystem or invoke an
//   image decoder.
// - imageLoader may invoke its receiver from an implementation-defined
//   context. The implementation retains only a weak cache-state reference
//   there, then marshals completion to fb2k::inMainThread().
// - ReadyCallback is therefore invoked on the main thread and outside cache
//   mutation. Runtime destruction makes all queued callbacks no-ops, even if
//   the callback itself captured the owning panel's `this` pointer.
class ArtworkCacheRuntime final {
public:
    using Key = artwork_cache_policy::ArtworkKey;
    using Generation = artwork_cache_policy::Generation;
    using ReadyCallback = std::function<void(const Key&)>;
    using DeliveryFailureCallback = std::function<void()>;

    struct Request {
        Key key{};
        metadb_handle_ptr representative;
        Generation library_generation = 0;
        Generation view_generation = 0;

        // True for an image that belongs to the current visible/presentation
        // set. False allows speculative work to warm the bounded cache without
        // causing a repaint callback.
        bool present_on_completion = true;
    };

    enum class RequestResult : std::uint8_t {
        invalid = 0,
        resident = 1,
        coalesced = 2,
        started = 3,
        rejected_capacity = 4,
        failed = 5,
    };

    struct ResidentView final {
        fb2k::imageRef image;
        std::uint64_t stable_token = 0U;

        bool valid() const noexcept {
            return image.is_valid() && stable_token != 0U;
        }
    };

    explicit ArtworkCacheRuntime(
        ReadyCallback on_ready = {},
        DeliveryFailureCallback on_delivery_failure = {});
    ~ArtworkCacheRuntime() noexcept;

    ArtworkCacheRuntime(const ArtworkCacheRuntime&) = delete;
    ArtworkCacheRuntime& operator=(const ArtworkCacheRuntime&) = delete;
    ArtworkCacheRuntime(ArtworkCacheRuntime&&) = delete;
    ArtworkCacheRuntime& operator=(ArtworkCacheRuntime&&) = delete;

    // Cache-only fast path first, then imageLoader::beginLoadEx(). Requests for
    // an already resident or outstanding key are coalesced without I/O.
    RequestResult request(const Request& request);

    // Memory-only lookup. The returned imageRef keeps the SDK image alive
    // independently of a later LRU eviction.
    fb2k::imageRef get(const Key& key) const noexcept;

    // Cache-only image plus the resident admission identity. The monotonic
    // token remains stable across imageRef copies and changes on eviction and
    // re-admission, unlike optional sourceData() wrapper addresses.
    ResidentView get_resident(const Key& key) const noexcept;


    // Marks a resident entry as recently used. Returns false for a cache miss.
    bool touch(const Key& key) noexcept;

    // Invalidates and releases every outstanding loader operation while
    // retaining already decoded residents. The runtime remains reusable.
    void cancel_all() noexcept;

    // Publishes the current request generation. A library change advances
    // cancellation and clears pending work. A view-only change keeps useful
    // loads alive: stale completions may warm the cache but cannot present.
    // At the fixed pending cap, current presentation requests displace the
    // oldest stale/speculative work before current presentation work;
    // speculative requests never displace presentation requests.
    void advance_generation(
        Generation library_generation,
        Generation view_generation) noexcept;

    // Applies normalized shared-policy limits immediately. Oldest residents
    // are released until both the decoded-byte and entry caps are satisfied.
    void set_budget(
        std::uint64_t decoded_byte_budget,
        std::size_t entry_cap =
            artwork_cache_policy::default_entry_cap) noexcept;

private:
    struct State;
    std::shared_ptr<State> state_;
};

} // namespace samuel::fb2kui
