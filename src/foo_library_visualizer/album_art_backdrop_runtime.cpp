// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#include "pch.h"
#include "album_art_backdrop_runtime.h"

#include <objidl.h>
#include <shlwapi.h>

#include <algorithm>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

namespace samuel::fb2kui {

namespace backdrop_policy =
    library_visualizer::album_art_backdrop_policy;

namespace {

struct BackdropRequest {
    backdrop_policy::Key key{};
    fb2k::memBlockRef encoded_owner;
};

constexpr std::size_t max_owner_queue = 64U;
constexpr std::size_t max_retire_queue = 64U;

std::unique_ptr<Gdiplus::Bitmap> make_working_copy(
    Gdiplus::Image* source) {
    if (!source || source->GetLastStatus() != Gdiplus::Ok ||
        source->GetWidth() == 0U || source->GetHeight() == 0U) {
        return {};
    }
    const auto size = backdrop_policy::working_size(
        source->GetWidth(), source->GetHeight());
    if (!size.valid()) {
        return {};
    }
    const int width = static_cast<int>(size.width);
    const int height = static_cast<int>(size.height);
    auto result = std::make_unique<Gdiplus::Bitmap>(
        width, height, PixelFormat32bppPARGB);
    if (!result || result->GetLastStatus() != Gdiplus::Ok) {
        return {};
    }
    Gdiplus::Graphics graphics(result.get());
    graphics.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
    graphics.SetInterpolationMode(
        Gdiplus::InterpolationModeHighQualityBicubic);
    if (graphics.DrawImage(
            source,
            Gdiplus::Rect(0, 0, width, height),
            0,
            0,
            static_cast<INT>(source->GetWidth()),
            static_cast<INT>(source->GetHeight()),
            Gdiplus::UnitPixel) != Gdiplus::Ok) {
        return {};
    }
    return result;
}

void box_blur_horizontal(
    const std::vector<std::uint32_t>& source,
    std::vector<std::uint32_t>& destination,
    int width,
    int height,
    int radius) noexcept {
    const int diameter = radius * 2 + 1;
    for (int y = 0; y < height; ++y) {
        std::uint64_t alpha = 0U;
        std::uint64_t red = 0U;
        std::uint64_t green = 0U;
        std::uint64_t blue = 0U;
        const auto sample = [&](int x) noexcept {
            return source[
                static_cast<std::size_t>(y) *
                    static_cast<std::size_t>(width) +
                static_cast<std::size_t>(
                    std::clamp(x, 0, width - 1))];
        };
        const auto add = [&](std::uint32_t pixel) noexcept {
            alpha += (pixel >> 24U) & 0xffU;
            red += (pixel >> 16U) & 0xffU;
            green += (pixel >> 8U) & 0xffU;
            blue += pixel & 0xffU;
        };
        const auto subtract = [&](std::uint32_t pixel) noexcept {
            alpha -= (pixel >> 24U) & 0xffU;
            red -= (pixel >> 16U) & 0xffU;
            green -= (pixel >> 8U) & 0xffU;
            blue -= pixel & 0xffU;
        };
        for (int x = -radius; x <= radius; ++x) {
            add(sample(x));
        }
        for (int x = 0; x < width; ++x) {
            destination[
                static_cast<std::size_t>(y) *
                    static_cast<std::size_t>(width) +
                static_cast<std::size_t>(x)] =
                (static_cast<std::uint32_t>(
                     alpha / static_cast<std::uint64_t>(diameter))
                 << 24U) |
                (static_cast<std::uint32_t>(
                     red / static_cast<std::uint64_t>(diameter))
                 << 16U) |
                (static_cast<std::uint32_t>(
                     green / static_cast<std::uint64_t>(diameter))
                 << 8U) |
                static_cast<std::uint32_t>(
                    blue / static_cast<std::uint64_t>(diameter));
            subtract(sample(x - radius));
            add(sample(x + radius + 1));
        }
    }
}

void box_blur_vertical(
    const std::vector<std::uint32_t>& source,
    std::vector<std::uint32_t>& destination,
    int width,
    int height,
    int radius) noexcept {
    const int diameter = radius * 2 + 1;
    for (int x = 0; x < width; ++x) {
        std::uint64_t alpha = 0U;
        std::uint64_t red = 0U;
        std::uint64_t green = 0U;
        std::uint64_t blue = 0U;
        const auto sample = [&](int y) noexcept {
            return source[
                static_cast<std::size_t>(
                    std::clamp(y, 0, height - 1)) *
                    static_cast<std::size_t>(width) +
                static_cast<std::size_t>(x)];
        };
        const auto add = [&](std::uint32_t pixel) noexcept {
            alpha += (pixel >> 24U) & 0xffU;
            red += (pixel >> 16U) & 0xffU;
            green += (pixel >> 8U) & 0xffU;
            blue += pixel & 0xffU;
        };
        const auto subtract = [&](std::uint32_t pixel) noexcept {
            alpha -= (pixel >> 24U) & 0xffU;
            red -= (pixel >> 16U) & 0xffU;
            green -= (pixel >> 8U) & 0xffU;
            blue -= pixel & 0xffU;
        };
        for (int y = -radius; y <= radius; ++y) {
            add(sample(y));
        }
        for (int y = 0; y < height; ++y) {
            destination[
                static_cast<std::size_t>(y) *
                    static_cast<std::size_t>(width) +
                static_cast<std::size_t>(x)] =
                (static_cast<std::uint32_t>(
                     alpha / static_cast<std::uint64_t>(diameter))
                 << 24U) |
                (static_cast<std::uint32_t>(
                     red / static_cast<std::uint64_t>(diameter))
                 << 16U) |
                (static_cast<std::uint32_t>(
                     green / static_cast<std::uint64_t>(diameter))
                 << 8U) |
                static_cast<std::uint32_t>(
                    blue / static_cast<std::uint64_t>(diameter));
            subtract(sample(y - radius));
            add(sample(y + radius + 1));
        }
    }
}

bool blur_bitmap(
    Gdiplus::Bitmap& bitmap,
    int blur_percent) noexcept {
    const int radius =
        backdrop_policy::blur_radius_pixels(blur_percent);
    if (radius == 0) {
        return true;
    }
    const int width = static_cast<int>(bitmap.GetWidth());
    const int height = static_cast<int>(bitmap.GetHeight());
    if (width <= 0 || height <= 0) {
        return false;
    }
    Gdiplus::BitmapData locked{};
    const Gdiplus::Rect bounds(0, 0, width, height);
    if (bitmap.LockBits(
            &bounds,
            Gdiplus::ImageLockModeRead |
                Gdiplus::ImageLockModeWrite,
            PixelFormat32bppPARGB,
            &locked) != Gdiplus::Ok ||
        !locked.Scan0 || locked.Stride == 0) {
        return false;
    }
    bool success = false;
    try {
        const auto count =
            static_cast<std::size_t>(width) *
            static_cast<std::size_t>(height);
        std::vector<std::uint32_t> pixels(count);
        std::vector<std::uint32_t> scratch(count);
        const auto row = [&](int y) noexcept {
            // Scan0 is the logical first row. Signed stepping handles either
            // positive or negative GDI+ stride without changing orientation.
            return static_cast<std::uint8_t*>(locked.Scan0) +
                   static_cast<std::ptrdiff_t>(y) *
                       static_cast<std::ptrdiff_t>(locked.Stride);
        };
        for (int y = 0; y < height; ++y) {
            std::memcpy(
                pixels.data() +
                    static_cast<std::size_t>(y) *
                        static_cast<std::size_t>(width),
                row(y),
                static_cast<std::size_t>(width) *
                    sizeof(std::uint32_t));
        }
        for (int pass = 0; pass < 3; ++pass) {
            box_blur_horizontal(
                pixels, scratch, width, height, radius);
            box_blur_vertical(
                scratch, pixels, width, height, radius);
        }
        for (int y = 0; y < height; ++y) {
            std::memcpy(
                row(y),
                pixels.data() +
                    static_cast<std::size_t>(y) *
                        static_cast<std::size_t>(width),
                static_cast<std::size_t>(width) *
                    sizeof(std::uint32_t));
        }
        success = true;
    } catch (...) {
    }
    bitmap.UnlockBits(&locked);
    return success;
}

std::unique_ptr<Gdiplus::Bitmap> prepare_backdrop(
    const fb2k::memBlockRef& encoded_owner,
    int blur_percent) {
    if (encoded_owner.is_empty() ||
        encoded_owner->size() == 0U ||
        encoded_owner->size() >
            backdrop_policy::maximum_encoded_bytes ||
        encoded_owner->size() >
            static_cast<std::size_t>(UINT_MAX)) {
        return {};
    }
    struct StreamRelease {
        void operator()(IStream* value) const noexcept {
            if (value) {
                value->Release();
            }
        }
    };
    std::unique_ptr<IStream, StreamRelease> stream(
        SHCreateMemStream(
            static_cast<const BYTE*>(encoded_owner->data()),
            static_cast<UINT>(encoded_owner->size())));
    if (!stream) {
        return {};
    }
    std::unique_ptr<Gdiplus::Bitmap> source(
        Gdiplus::Bitmap::FromStream(stream.get()));
    if (!source ||
        source->GetLastStatus() != Gdiplus::Ok ||
        !backdrop_policy::source_size_allowed(
            source->GetWidth(), source->GetHeight())) {
        return {};
    }
    auto result = make_working_copy(source.get());
    if (!result || !blur_bitmap(*result, blur_percent)) {
        return {};
    }
    return result;
}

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
                result->bitmap = prepare_backdrop(
                    request->encoded_owner,
                    request->key.blur_percent);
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

bool AlbumArtBackdropRuntime::request(
    Key key,
    fb2k::memBlockRef encoded_owner) noexcept {
    const auto state = state_;
    key.blur_percent =
        backdrop_policy::normalize_percent(key.blur_percent);
    if (!state || !backdrop_policy::valid(key) ||
        encoded_owner.is_empty() ||
        encoded_owner->size() == 0U ||
        encoded_owner->size() >
            backdrop_policy::maximum_encoded_bytes) {
        return false;
    }

    std::shared_ptr<BackdropRequest> request;
    std::shared_ptr<BackdropRequest> replaced;
    std::shared_ptr<BackdropRequest> rejected;
    try {
        request = std::make_shared<BackdropRequest>();
        request->key = key;
        request->encoded_owner =
            std::move(encoded_owner);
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
