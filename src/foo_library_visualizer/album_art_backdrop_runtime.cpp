// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#include "pch.h"
#include "album_art_backdrop_runtime.h"

#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <utility>

namespace samuel::fb2kui {

namespace backdrop_policy =
    library_visualizer::album_art_backdrop_policy;

namespace {

struct BackdropRequest {
    backdrop_policy::Key key{};
    fb2k::memBlockRef encoded_owner;
    AlbumArtBackdropPixelOwner pixel_owner;
    AlbumArtBackdropSourceKind source_kind =
        AlbumArtBackdropSourceKind::none;
};

constexpr std::size_t max_owner_queue = 64U;
constexpr std::size_t max_retire_queue = 64U;


} // namespace

struct AlbumArtBackdropRuntime::State {
    std::mutex mutex;
    std::shared_ptr<BackdropRequest> pending;
    Completion completion;
    Key latest_key{};
    bool queued = false;
    bool stopping = false;
};

namespace {

class BackdropExecutor;
BackdropExecutor* backdrop_executor() noexcept;

class BackdropExecutor final {
public:
    bool start() noexcept {
        try {
            std::thread worker([this]() noexcept { worker_loop(); });
            worker.detach();
            return true;
        } catch (...) {
            return false;
        }
    }

    bool submit(
        const std::shared_ptr<
            AlbumArtBackdropRuntime::State>& state) noexcept {
        try {
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if (owners_.size() >= max_owner_queue) {
                    return false;
                }
                owners_.push_back(state);
            }
            changed_.notify_one();
            return true;
        } catch (...) {
            return false;
        }
    }

    bool retire_result(
        std::shared_ptr<PreparedAlbumArtBackdrop> value) noexcept {
        if (!value) {
            return true;
        }
        try {
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if (retired_results_.size() +
                        retired_requests_.size() >=
                    max_retire_queue) {
                    return false;
                }
                retired_results_.push_back(std::move(value));
            }
            changed_.notify_one();
            return true;
        } catch (...) {
            return false;
        }
    }

    bool retire_request(
        std::shared_ptr<BackdropRequest> value) noexcept {
        if (!value) {
            return true;
        }
        try {
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if (retired_results_.size() +
                        retired_requests_.size() >=
                    max_retire_queue) {
                    return false;
                }
                retired_requests_.push_back(std::move(value));
            }
            changed_.notify_one();
            return true;
        } catch (...) {
            return false;
        }
    }

private:
    void worker_loop() noexcept {
        for (;;) {
            std::shared_ptr<AlbumArtBackdropRuntime::State> state;
            std::shared_ptr<PreparedAlbumArtBackdrop>
                retired_result;
            std::shared_ptr<BackdropRequest> retired_request;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                changed_.wait(lock, [this] {
                    return !owners_.empty() ||
                           !retired_results_.empty() ||
                           !retired_requests_.empty();
                });
                if (!retired_results_.empty()) {
                    retired_result =
                        std::move(retired_results_.front());
                    retired_results_.pop_front();
                } else if (!retired_requests_.empty()) {
                    retired_request =
                        std::move(retired_requests_.front());
                    retired_requests_.pop_front();
                } else {
                    state = std::move(owners_.front());
                    owners_.pop_front();
                }
            }
            if (retired_result) {
                retired_result.reset();
                continue;
            }
            if (retired_request) {
                retired_request.reset();
                continue;
            }
            if (!state) {
                continue;
            }

            std::shared_ptr<BackdropRequest> request;
            {
                std::lock_guard<std::mutex> lock(state->mutex);
                state->queued = false;
                if (state->stopping || !state->pending) {
                    continue;
                }
                request = std::move(state->pending);
            }

            std::shared_ptr<PreparedAlbumArtBackdrop> result;
            try {
                result =
                    std::make_shared<PreparedAlbumArtBackdrop>();
                result->key = request->key;
                result->source_kind = request->source_kind;
                AlbumArtBackdropImagePreparation preparation;
                if (request->source_kind ==
                    AlbumArtBackdropSourceKind::encoded) {
                    preparation =
                        prepare_album_art_backdrop_encoded(
                            request->encoded_owner->data(),
                            request->encoded_owner->size(),
                            request->key.blur_percent);
                } else if (
                    request->source_kind ==
                    AlbumArtBackdropSourceKind::pixels) {
                    preparation =
                        prepare_album_art_backdrop_pixels(
                            request->pixel_owner,
                            request->key.blur_percent);
                }
                result->bitmap = std::move(preparation.bitmap);
                result->working_owner =
                    std::move(preparation.working_owner);
                result->prepared = result->bitmap != nullptr;
            } catch (...) {
                if (result) {
                    result->prepared = false;
                }
            }
            request.reset();

            bool current = false;
            {
                std::lock_guard<std::mutex> lock(state->mutex);
                current =
                    !state->stopping && result &&
                    backdrop_policy::same(
                        result->key, state->latest_key);
            }
            if (!current) {
                result.reset();
                continue;
            }

            try {
                const std::weak_ptr<
                    AlbumArtBackdropRuntime::State> weak = state;
                fb2k::inMainThread(
                    [weak, result = std::move(result)]() mutable {
                        const auto owner = weak.lock();
                        AlbumArtBackdropRuntime::Completion
                            completion;
                        bool accept = false;
                        try {
                            if (owner) {
                                std::lock_guard<std::mutex> lock(
                                    owner->mutex);
                                accept =
                                    !owner->stopping && result &&
                                    backdrop_policy::same(
                                        result->key,
                                        owner->latest_key);
                                if (accept) {
                                    completion = owner->completion;
                                }
                            }
                        } catch (...) {
                            accept = false;
                        }
                        if (accept && completion) {
                            try {
                                completion(result);
                            } catch (...) {
                            }
                        }
                        auto* executor = backdrop_executor();
                        if (!executor ||
                            !executor->retire_result(
                                std::move(result))) {
                            result.reset();
                        }
                    });
            } catch (...) {
                result.reset();
            }
        }
    }

    std::mutex mutex_;
    std::condition_variable changed_;
    std::deque<std::shared_ptr<
        AlbumArtBackdropRuntime::State>> owners_;
    std::deque<std::shared_ptr<
        PreparedAlbumArtBackdrop>> retired_results_;
    std::deque<std::shared_ptr<BackdropRequest>>
        retired_requests_;
};

bool pin_module() noexcept {
    static std::once_flag once;
    static bool pinned = false;
    std::call_once(once, [] {
        static const int module_address = 0;
        HMODULE module = nullptr;
        pinned = GetModuleHandleExW(
                     GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                         GET_MODULE_HANDLE_EX_FLAG_PIN,
                     reinterpret_cast<LPCWSTR>(&module_address),
                     &module) != FALSE;
    });
    return pinned;
}

BackdropExecutor* backdrop_executor() noexcept {
    static BackdropExecutor* executor = []() noexcept {
        if (!pin_module()) {
            return static_cast<BackdropExecutor*>(nullptr);
        }
        try {
            auto* value = new BackdropExecutor();
            if (!value->start()) {
                delete value;
                return static_cast<BackdropExecutor*>(nullptr);
            }
            return value;
        } catch (...) {
            return static_cast<BackdropExecutor*>(nullptr);
        }
    }();
    return executor;
}

void retire_request_off_thread(
    std::shared_ptr<BackdropRequest> request) noexcept {
    if (!request) {
        return;
    }
    auto* executor = backdrop_executor();
    if (!executor ||
        !executor->retire_request(std::move(request))) {
        request.reset();
    }
}

} // namespace

AlbumArtBackdropRuntime::AlbumArtBackdropRuntime()
    : state_(std::make_shared<State>()) {}

AlbumArtBackdropRuntime::~AlbumArtBackdropRuntime() {
    const auto state = std::move(state_);
    if (!state) {
        return;
    }
    std::shared_ptr<BackdropRequest> pending;
    {
        std::lock_guard<std::mutex> lock(state->mutex);
        state->stopping = true;
        state->latest_key = {};
        pending = std::move(state->pending);
        state->completion = {};
    }
    retire_request_off_thread(std::move(pending));
}

void AlbumArtBackdropRuntime::set_completion(
    Completion completion) noexcept {
    const auto state = state_;
    if (!state) {
        return;
    }
    try {
        std::lock_guard<std::mutex> lock(state->mutex);
        if (!state->stopping) {
            state->completion = std::move(completion);
        }
    } catch (...) {
    }
}

bool AlbumArtBackdropRuntime::request_encoded(
    Key key,
    fb2k::memBlockRef encoded_owner) noexcept {
    if (encoded_owner.is_empty() ||
        encoded_owner->size() == 0U ||
        encoded_owner->size() >
            backdrop_policy::maximum_encoded_bytes) {
        return false;
    }
    return submit_request(
        key, std::move(encoded_owner), {});
}

bool AlbumArtBackdropRuntime::request_pixels(
    Key key,
    AlbumArtBackdropPixelOwner pixel_owner) noexcept {
    if (!pixel_owner || !pixel_owner->valid()) {
        return false;
    }
    return submit_request(
        key, {}, std::move(pixel_owner));
}

bool AlbumArtBackdropRuntime::submit_request(
    Key key,
    fb2k::memBlockRef encoded_owner,
    AlbumArtBackdropPixelOwner pixel_owner) noexcept {
    const auto state = state_;
    key.blur_percent =
        backdrop_policy::normalize_percent(key.blur_percent);
    const bool has_encoded =
        !encoded_owner.is_empty() &&
        encoded_owner->size() > 0U &&
        encoded_owner->size() <=
            backdrop_policy::maximum_encoded_bytes;
    const bool has_pixels =
        pixel_owner && pixel_owner->valid();
    if (!state || !backdrop_policy::valid(key) ||
        has_encoded == has_pixels) {
        return false;
    }

    std::shared_ptr<BackdropRequest> request;
    std::shared_ptr<BackdropRequest> replaced;
    std::shared_ptr<BackdropRequest> rejected;
    try {
        request = std::make_shared<BackdropRequest>();
        request->key = key;
        request->encoded_owner = std::move(encoded_owner);
        request->pixel_owner = std::move(pixel_owner);
        request->source_kind =
            has_encoded
                ? AlbumArtBackdropSourceKind::encoded
                : AlbumArtBackdropSourceKind::pixels;
        bool submitted = false;
        {
            std::lock_guard<std::mutex> lock(state->mutex);
            if (state->stopping) {
                return false;
            }
            state->latest_key = key;
            replaced = std::move(state->pending);
            state->pending = request;
            if (state->queued) {
                submitted = true;
            } else {
                auto* executor = backdrop_executor();
                submitted = executor && executor->submit(state);
                state->queued = submitted;
                if (!submitted) {
                    rejected = std::move(state->pending);
                    state->latest_key = {};
                }
            }
        }
        retire_request_off_thread(std::move(replaced));
        retire_request_off_thread(std::move(rejected));
        return submitted;
    } catch (...) {
        return false;
    }
}
void AlbumArtBackdropRuntime::cancel() noexcept {
    const auto state = state_;
    if (!state) {
        return;
    }
    std::shared_ptr<BackdropRequest> pending;
    try {
        {
            std::lock_guard<std::mutex> lock(state->mutex);
            state->latest_key = {};
            pending = std::move(state->pending);
        }
        retire_request_off_thread(std::move(pending));
    } catch (...) {
    }
}

void AlbumArtBackdropRuntime::retire(
    std::unique_ptr<Gdiplus::Bitmap>& bitmap,
    Key& key) noexcept {
    if (!bitmap) {
        key = {};
        return;
    }
    try {
        auto value =
            std::make_shared<PreparedAlbumArtBackdrop>();
        value->bitmap.swap(bitmap);
        std::swap(value->key, key);
        auto* executor = backdrop_executor();
        if (!executor ||
            !executor->retire_result(value)) {
            value->bitmap.swap(bitmap);
            std::swap(value->key, key);
        }
    } catch (...) {
    }
}

} // namespace samuel::fb2kui
