// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#include "artwork_cache_runtime.h"

#include <algorithm>
#include <limits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace samuel::fb2kui {

namespace policy = artwork_cache_policy;

namespace {

std::size_t mix_hash(std::size_t seed, std::size_t value) noexcept {
    // boost::hash_combine's well-understood mixing step, expressed locally to
    // keep this runtime free of additional dependencies.
    return seed ^
           (value + static_cast<std::size_t>(0x9e3779b9U) +
            (seed << 6U) + (seed >> 2U));
}

struct ArtworkKeyHash {
    std::size_t operator()(const policy::ArtworkKey& key) const noexcept {
        auto result = std::hash<std::uint64_t>{}(key.album_token);
        result = mix_hash(
            result, std::hash<std::uint32_t>{}(key.size.pixel_width));
        result = mix_hash(
            result, std::hash<std::uint32_t>{}(key.size.pixel_height));
        result = mix_hash(
            result, std::hash<std::uint16_t>{}(key.size.dpi_percent));
        return mix_hash(
            result, std::hash<std::uint8_t>{}(key.render_class));
    }
};

void signal_delivery_failure(
    const ArtworkCacheRuntime::DeliveryFailureCallback& callback) noexcept {
    try {
        if (callback) {
            callback();
        }
    } catch (...) {
    }
}

} // namespace

struct ArtworkCacheRuntime::State {
    struct Resident {
        fb2k::imageRef image;
        std::uint64_t decoded_bytes = 0;
        std::uint64_t last_touch_sequence = 0;
        std::uint64_t stable_token = 0;
    };

    struct Pending {
        policy::RequestStamp stamp{};
        policy::Generation cancellation_generation = 0;
        bool present_on_completion = true;
        fb2k::objRef operation;
    };

    using ResidentMap =
        std::unordered_map<Key, Resident, ArtworkKeyHash>;
    using PendingMap =
        std::unordered_map<Key, Pending, ArtworkKeyHash>;

    State(
        ReadyCallback callback,
        DeliveryFailureCallback failure_callback)
        : on_ready(std::move(callback)),
          on_delivery_failure(std::move(failure_callback)) {}

    std::uint64_t next_touch() noexcept {
        if (touch_sequence == std::numeric_limits<std::uint64_t>::max()) {
            // Preserve the most important invariant at an impossible-in-
            // practice wrap: the next touched item stays newer than every
            // untouched item. Stable tokens retain deterministic tie order.
            for (auto& item : residents) {
                item.second.last_touch_sequence = 0;
            }
            touch_sequence = 0;
        }
        return ++touch_sequence;
    }

    std::uint64_t next_stable_token() noexcept {
        stable_sequence = policy::next_generation(stable_sequence);
        return stable_sequence;
    }

    std::uint64_t next_request_sequence() noexcept {
        request_sequence = policy::next_generation(request_sequence);
        return request_sequence;
    }

    bool make_pending_room(
        policy::Generation active_view_generation,
        bool incoming_is_current_present) {
        if (pending.size() < policy::default_queue_cap) {
            return true;
        }
        if (pending.size() != policy::default_queue_cap) {
            return false;
        }

        auto victim = pending.end();
        policy::PendingEntryView victim_view{};
        for (auto candidate = pending.begin();
             candidate != pending.end();
             ++candidate) {
            const policy::PendingEntryView candidate_view{
                candidate->second.stamp.view_generation,
                candidate->second.stamp.request_sequence,
                candidate->second.present_on_completion};
            if (!policy::pending_entry_can_be_displaced(
                    candidate_view,
                    incoming_is_current_present)) {
                continue;
            }
            if (victim == pending.end() ||
                policy::pending_victim_precedes(
                    candidate_view,
                    victim_view,
                    active_view_generation,
                    incoming_is_current_present)) {
                victim = candidate;
                victim_view = candidate_view;
            }
        }
        if (victim == pending.end()) {
            return false;
        }

        // Erase before releasing the loader handle. A cancellation racing a
        // receiver callback then observes no entry (or a later request
        // sequence) and cannot consume the replacement request.
        auto displaced = std::move(victim->second);
        pending.erase(victim);
        (void)displaced;
        return true;
    }

    void notify_later(
        const Key& key,
        policy::Generation library_generation,
        policy::Generation view_generation,
        policy::Generation expected_cancellation_generation) {
        const std::weak_ptr<State> weak = shared_from_this;
        const auto failure_callback = on_delivery_failure;
        try {
            fb2k::inMainThread(
                [weak,
                 key,
                 library_generation,
                 view_generation,
                 expected_cancellation_generation,
                 failure_callback] {
                    try {
                        const auto state = weak.lock();
                        if (!state || !state->alive ||
                            state->cancellation_generation !=
                                expected_cancellation_generation ||
                            state->current_library_generation !=
                                library_generation ||
                            state->current_view_generation !=
                                view_generation ||
                            state->residents.find(key) ==
                                state->residents.end()) {
                            return;
                        }

                        // Copy before invocation so a callback-triggered panel
                        // teardown cannot invalidate the callable currently
                        // running.
                        const auto callback = state->on_ready;
                        if (callback) {
                            callback(key);
                        }
                    } catch (...) {
                        signal_delivery_failure(failure_callback);
                    }
                });
        } catch (...) {
            signal_delivery_failure(failure_callback);
        }
    }

    bool admit(const Key& key, fb2k::imageRef image) {
        if (!image.is_valid()) {
            return false;
        }

        const auto incoming_bytes =
            policy::estimated_argb_bytes(key.size);
        if (policy::can_admit_without_eviction(
                resident_bytes,
                residents.size(),
                incoming_bytes,
                byte_budget,
                entry_cap)) {
            Resident entry;
            entry.image = std::move(image);
            entry.decoded_bytes = incoming_bytes;
            entry.last_touch_sequence = next_touch();
            entry.stable_token = next_stable_token();
            const auto inserted =
                residents.emplace(key, std::move(entry));
            if (!inserted.second) {
                return false;
            }
            resident_bytes = policy::saturating_add(
                resident_bytes, incoming_bytes);
            return true;
        }

        // Construct and sort an eviction view only under real pressure. Cache
        // fill and replacement-free admissions stay constant-time on the main
        // thread.
        std::vector<policy::ResidentEntryView> views;
        std::vector<Key> keys;
        views.reserve(residents.size());
        keys.reserve(residents.size());
        for (const auto& item : residents) {
            views.push_back(
                {item.second.stable_token,
                 item.second.decoded_bytes,
                 item.second.last_touch_sequence,
                 false});
            keys.push_back(item.first);
        }

        const auto plan = policy::plan_lru_admission(
            views, incoming_bytes, byte_budget, entry_cap);
        if (!plan.admit) {
            return false;
        }

        for (const auto index : plan.eviction_indices) {
            const auto found = residents.find(keys[index]);
            if (found == residents.end()) {
                continue;
            }
            resident_bytes =
                found->second.decoded_bytes > resident_bytes
                    ? 0
                    : resident_bytes - found->second.decoded_bytes;
            residents.erase(found);
        }

        Resident entry;
        entry.image = std::move(image);
        entry.decoded_bytes = incoming_bytes;
        entry.last_touch_sequence = next_touch();
        entry.stable_token = next_stable_token();

        const auto inserted =
            residents.emplace(key, std::move(entry));
        if (!inserted.second) {
            return false;
        }
        resident_bytes = policy::saturating_add(
            resident_bytes, incoming_bytes);
        return true;
    }

    void trim_to_budget() noexcept {
        if (residents.empty() ||
            (resident_bytes <= byte_budget &&
             residents.size() <= entry_cap)) {
            return;
        }
        try {
            std::vector<policy::ResidentEntryView> views;
            std::vector<Key> keys;
            views.reserve(residents.size());
            keys.reserve(residents.size());
            for (const auto& item : residents) {
                views.push_back({
                    item.second.stable_token,
                    item.second.decoded_bytes,
                    item.second.last_touch_sequence,
                    false});
                keys.push_back(item.first);
            }
            const auto plan = policy::plan_lru_trim(
                views, byte_budget, entry_cap);
            for (const auto index : plan.eviction_indices) {
                if (index < keys.size()) {
                    residents.erase(keys[index]);
                }
            }
            resident_bytes = plan.resident_bytes_after;
        } catch (...) {
            // A transient allocation failure retains the prior coherent
            // cache. The next budget change/admission retries under pressure.
        }
    }

    // Set immediately after make_shared(). A weak self-reference avoids a
    // reference cycle while letting State helpers schedule safe UI callbacks.
    std::weak_ptr<State> shared_from_this;
    ReadyCallback on_ready;
    DeliveryFailureCallback on_delivery_failure;
    bool alive = true;

    std::uint64_t byte_budget = policy::default_budget_bytes;
    std::size_t entry_cap = policy::default_entry_cap;
    std::uint64_t resident_bytes = 0;

    std::uint64_t touch_sequence = 0;
    std::uint64_t stable_sequence = 0;
    std::uint64_t request_sequence = 0;
    policy::Generation cancellation_generation = 1;
    policy::Generation current_library_generation = 0;
    policy::Generation current_view_generation = 0;

    ResidentMap residents;
    PendingMap pending;
};

ArtworkCacheRuntime::ArtworkCacheRuntime(
    ReadyCallback on_ready,
    DeliveryFailureCallback on_delivery_failure)
    : state_(std::make_shared<State>(
          std::move(on_ready),
          std::move(on_delivery_failure))) {
    state_->shared_from_this = state_;
}

ArtworkCacheRuntime::~ArtworkCacheRuntime() noexcept {
    const auto state = std::move(state_);
    if (!state) {
        return;
    }

    state->alive = false;
    state->on_ready = {};
    state->on_delivery_failure = {};
    state->cancellation_generation =
        policy::next_generation(state->cancellation_generation);
    state->pending.clear();
    state->residents.clear();
    state->resident_bytes = 0;
    state->shared_from_this.reset();
}

ArtworkCacheRuntime::RequestResult ArtworkCacheRuntime::request(
    const Request& request_value) {
    const auto state = state_;
    if (!state || !state->alive ||
        !request_value.key.size.valid() ||
        !request_value.representative.is_valid()) {
        return RequestResult::invalid;
    }

    const auto generation = policy::plan_generation_advance(
        state->current_library_generation,
        state->current_view_generation,
        state->cancellation_generation,
        request_value.library_generation,
        request_value.view_generation);
    if (generation.cancel_pending) {
        state->cancellation_generation =
            generation.cancellation_generation;
        state->pending.clear();
    }
    state->current_library_generation =
        generation.library_generation;
    state->current_view_generation = request_value.view_generation;

    if (auto resident = state->residents.find(request_value.key);
        resident != state->residents.end()) {
        resident->second.last_touch_sequence = state->next_touch();
        return RequestResult::resident;
    }

    if (auto pending = state->pending.find(request_value.key);
        pending != state->pending.end()) {
        // Promote a coalesced request to the newest presentation context.
        pending->second.stamp.library_generation =
            request_value.library_generation;
        pending->second.stamp.view_generation =
            request_value.view_generation;
        pending->second.present_on_completion =
            pending->second.present_on_completion ||
            request_value.present_on_completion;
        return RequestResult::coalesced;
    }

    fb2k::imageLocation_t location;
    if (!location.setTrack2(
            request_value.representative,
            album_art_ids::cover_front)) {
        return RequestResult::invalid;
    }

    const fb2k::imageLoader::arg_t loader_argument{
        fb2k::imageSizeMake(
            static_cast<double>(request_value.key.size.pixel_width),
            static_cast<double>(request_value.key.size.pixel_height))};

    try {
        const auto loader = fb2k::imageLoader::get();

        // Contractually cache-only: this returns immediately and performs no
        // file access. It is intentionally attempted before beginLoad().
        auto cached =
            loader->tryLoadFromCache(location, loader_argument);
        if (cached.is_valid()) {
            if (!state->admit(request_value.key, std::move(cached))) {
                return RequestResult::failed;
            }
            if (request_value.present_on_completion) {
                state->notify_later(
                    request_value.key,
                    request_value.library_generation,
                    request_value.view_generation,
                    state->cancellation_generation);
            }
            return RequestResult::resident;
        }

        const bool incoming_is_current_present =
            request_value.present_on_completion &&
            request_value.library_generation ==
                state->current_library_generation &&
            request_value.view_generation ==
                state->current_view_generation;
        if (!state->make_pending_room(
                state->current_view_generation,
                incoming_is_current_present)) {
            return RequestResult::rejected_capacity;
        }

        policy::RequestStamp stamp;
        stamp.key = request_value.key;
        stamp.library_generation =
            request_value.library_generation;
        stamp.view_generation = request_value.view_generation;
        stamp.request_sequence = state->next_request_sequence();

        State::Pending pending;
        pending.stamp = stamp;
        pending.cancellation_generation =
            state->cancellation_generation;
        pending.present_on_completion =
            request_value.present_on_completion;

        const auto insertion =
            state->pending.emplace(request_value.key, std::move(pending));
        if (!insertion.second) {
            return RequestResult::coalesced;
        }

        const std::weak_ptr<State> weak = state;
        const auto expected_sequence = stamp.request_sequence;
        const auto key = request_value.key;
        const auto delivery_failure =
            state->on_delivery_failure;
        const auto receiver =
            fb2k::makeObjReceiverTyped<fb2k::image>(
                [weak,
                 key,
                 expected_sequence,
                 delivery_failure](
                    fb2k::imageRef image) {
                    // The SDK does not promise this receiver is a UI callback.
                    // Never touch State or HWND here; transfer the retained
                    // imageRef to foobar2000's FIFO main-thread dispatcher.
                    try {
                        fb2k::inMainThread(
                            [weak,
                             key,
                             expected_sequence,
                             delivery_failure,
                             image = std::move(image)]() mutable {
                                try {
                                    const auto completed = weak.lock();
                                    if (!completed ||
                                        !completed->alive) {
                                        return;
                                    }

                                    const auto found =
                                        completed->pending.find(key);
                                    if (found ==
                                            completed->pending.end() ||
                                        found->second.stamp
                                                .request_sequence !=
                                            expected_sequence) {
                                        return;
                                    }

                                    auto pending_value =
                                        std::move(found->second);
                                    completed->pending.erase(found);

                                    const auto disposition =
                                        policy::classify_result(
                                            pending_value.stamp,
                                            completed
                                                ->current_library_generation,
                                            completed
                                                ->current_view_generation,
                                            completed->alive &&
                                                pending_value
                                                        .cancellation_generation ==
                                                    completed
                                                        ->cancellation_generation,
                                            image.is_valid(),
                                            true,
                                            pending_value
                                                .present_on_completion);
                                    if (disposition ==
                                        policy::ResultDisposition::
                                            discard) {
                                        return;
                                    }
                                    if (!completed->admit(
                                            key, std::move(image))) {
                                        return;
                                    }
                                    if (disposition !=
                                        policy::ResultDisposition::
                                            cache_and_present) {
                                        return;
                                    }

                                    const auto callback =
                                        completed->on_ready;
                                    if (callback) {
                                        callback(key);
                                    }
                                } catch (...) {
                                    // This lambda executes inside the SDK's
                                    // noexcept main-thread callback wrapper.
                                    // Convert allocation/callback failure into
                                    // bounded panel recovery instead of process
                                    // termination.
                                    const auto completed = weak.lock();
                                    if (completed &&
                                        completed->alive) {
                                        const auto failed =
                                            completed->pending.find(key);
                                        if (failed !=
                                                completed->pending.end() &&
                                            failed->second.stamp
                                                    .request_sequence ==
                                                expected_sequence) {
                                            completed->pending.erase(failed);
                                        }
                                    }
                                    signal_delivery_failure(
                                        delivery_failure);
                                }
                            });
                    } catch (...) {
                        // Do not touch the main-owned pending map here. The
                        // worker-safe bridge wakes the panel, which clears the
                        // bounded set and resubmits the current visible batch.
                        signal_delivery_failure(delivery_failure);
                    }
                });

        auto operation =
            loader->beginLoad(
                location, loader_argument, receiver);

        // The cache-only fast path above handles already-decoded images.
        // The pending sequence check prevents assigning an operation handle
        // to a replacement request for the same key.
        if (auto current = state->pending.find(request_value.key);
            current != state->pending.end() &&
            current->second.stamp.request_sequence ==
                expected_sequence) {
            current->second.operation = std::move(operation);
        }
        return RequestResult::started;
    } catch (...) {
        state->pending.erase(request_value.key);
        signal_delivery_failure(state->on_delivery_failure);
        return RequestResult::failed;
    }
}

fb2k::imageRef ArtworkCacheRuntime::get(const Key& key) const noexcept {
    const auto state = state_;
    if (!state || !state->alive) {
        return {};
    }
    const auto found = state->residents.find(key);
    return found == state->residents.end()
               ? fb2k::imageRef{}
               : found->second.image;
}

ArtworkCacheRuntime::ResidentView
ArtworkCacheRuntime::get_resident(const Key& key) const noexcept {
    const auto state = state_;
    if (!state || !state->alive) {
        return {};
    }
    const auto found = state->residents.find(key);
    return found == state->residents.end()
               ? ResidentView{}
               : ResidentView{
                     found->second.image,
                     found->second.stable_token};
}

bool ArtworkCacheRuntime::touch(const Key& key) noexcept {
    const auto state = state_;
    if (!state || !state->alive) {
        return false;
    }
    const auto found = state->residents.find(key);
    if (found == state->residents.end()) {
        return false;
    }
    found->second.last_touch_sequence = state->next_touch();
    return true;
}

void ArtworkCacheRuntime::cancel_all() noexcept {
    const auto state = state_;
    if (!state || !state->alive) {
        return;
    }
    state->cancellation_generation =
        policy::next_generation(state->cancellation_generation);
    state->pending.clear();
}

void ArtworkCacheRuntime::advance_generation(
    Generation library_generation,
    Generation view_generation) noexcept {
    const auto state = state_;
    if (!state || !state->alive) {
        return;
    }
    const auto generation = policy::plan_generation_advance(
        state->current_library_generation,
        state->current_view_generation,
        state->cancellation_generation,
        library_generation,
        view_generation);
    state->current_library_generation =
        generation.library_generation;
    state->current_view_generation =
        generation.view_generation;
    state->cancellation_generation =
        generation.cancellation_generation;
    if (generation.cancel_pending) {
        state->pending.clear();
    }
}

void ArtworkCacheRuntime::set_budget(
    std::uint64_t decoded_byte_budget,
    std::size_t requested_entry_cap) noexcept {
    const auto state = state_;
    if (!state || !state->alive) {
        return;
    }
    state->byte_budget =
        policy::normalize_budget_bytes(decoded_byte_budget);
    state->entry_cap =
        policy::normalize_entry_cap(requested_entry_cap);
    state->trim_to_budget();
}

} // namespace samuel::fb2kui
