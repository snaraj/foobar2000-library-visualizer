// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#include "pch.h"
#include "background_raster_cache.h"
#include "background_media.h"
#include "../shared/animated_gif.h"

#include <utility>

namespace samuel::library_visualizer {

namespace {

struct MediaSlot {
    BackgroundMediaType type = BackgroundMediaType::unsupported;
    std::unique_ptr<AnimatedGif> gif;
    std::unique_ptr<AnimatedWicBackground> wic;
    std::unique_ptr<StillImageBackground> still;
    std::unique_ptr<LoopingVideoBackground> video;

    bool valid() const noexcept {
        switch (type) {
        case BackgroundMediaType::animated_gif:
            return gif && gif->valid();
        case BackgroundMediaType::wic_image:
            return wic && wic->valid();
        case BackgroundMediaType::still_image:
            return still && still->valid();
        case BackgroundMediaType::video:
            return video && video->has_frame();
        case BackgroundMediaType::unsupported:
        default:
            return false;
        }
    }

    std::size_t frame_count() const noexcept {
        switch (type) {
        case BackgroundMediaType::animated_gif:
            return gif ? static_cast<std::size_t>(gif->frame_count()) : 0U;
        case BackgroundMediaType::wic_image:
            return wic ? static_cast<std::size_t>(wic->frame_count()) : 0U;
        case BackgroundMediaType::still_image:
            return still && still->valid() ? 1U : 0U;
        case BackgroundMediaType::video:
            // Video advances from Media Foundation notifications rather than
            // the host's raster timer.
            return video && video->has_frame() ? 1U : 0U;
        case BackgroundMediaType::unsupported:
        default:
            return 0U;
        }
    }

    UINT current_delay_ms() const noexcept {
        switch (type) {
        case BackgroundMediaType::animated_gif:
            return gif ? gif->current_delay_ms() : 100U;
        case BackgroundMediaType::wic_image:
            return wic ? wic->current_delay_ms() : 100U;
        case BackgroundMediaType::still_image:
        case BackgroundMediaType::video:
        case BackgroundMediaType::unsupported:
        default:
            return 100U;
        }
    }

    UINT current_frame() const noexcept {
        switch (type) {
        case BackgroundMediaType::animated_gif:
            return gif ? gif->current_frame() : 0U;
        case BackgroundMediaType::wic_image:
            return wic ? wic->current_frame() : 0U;
        case BackgroundMediaType::still_image:
        case BackgroundMediaType::video:
        case BackgroundMediaType::unsupported:
        default:
            return 0U;
        }
    }

    UINT frame_delay_ms(UINT frame) const noexcept {
        switch (type) {
        case BackgroundMediaType::animated_gif:
            return gif ? gif->frame_delay_ms(frame) : 100U;
        case BackgroundMediaType::wic_image:
            return wic ? wic->frame_delay_ms(frame) : 100U;
        case BackgroundMediaType::still_image:
        case BackgroundMediaType::video:
        case BackgroundMediaType::unsupported:
        default:
            return 100U;
        }
    }

    bool advance_by(UINT frame_count_value) noexcept {
        if (frame_count() <= 1U) {
            return false;
        }
        switch (type) {
        case BackgroundMediaType::animated_gif:
            return gif && gif->advance_by(frame_count_value);
        case BackgroundMediaType::wic_image:
            return wic && wic->advance_by(frame_count_value);
        case BackgroundMediaType::still_image:
        case BackgroundMediaType::video:
        case BackgroundMediaType::unsupported:
        default:
            return false;
        }
    }

    const Gdiplus::Bitmap* current_bitmap() const noexcept {
        switch (type) {
        case BackgroundMediaType::animated_gif:
            return gif ? gif->current_bitmap() : nullptr;
        case BackgroundMediaType::wic_image:
            return wic ? wic->current_bitmap() : nullptr;
        case BackgroundMediaType::still_image:
            return still ? still->current_bitmap() : nullptr;
        case BackgroundMediaType::video:
            return video ? video->current_bitmap() : nullptr;
        case BackgroundMediaType::unsupported:
        default:
            return nullptr;
        }
    }

    std::uint64_t current_bitmap_revision() const noexcept {
        return type == BackgroundMediaType::video && video
                   ? video->current_bitmap_revision()
                   : 0U;
    }

    VideoFramePoolDiagnostics
    frame_pool_diagnostics() const noexcept {
        return type == BackgroundMediaType::video && video
                   ? video->frame_pool_diagnostics()
                   : VideoFramePoolDiagnostics{};
    }

    void set_active(bool active) noexcept {
        if (video) {
            video->set_active(active);
        }
    }

    void draw(
        Gdiplus::Graphics& graphics,
        const Gdiplus::RectF& bounds) const {
        switch (type) {
        case BackgroundMediaType::animated_gif:
            if (gif) {
                gif->draw(graphics, bounds);
            }
            break;
        case BackgroundMediaType::wic_image:
            if (wic) {
                wic->draw(graphics, bounds);
            }
            break;
        case BackgroundMediaType::still_image:
            if (still) {
                still->draw(graphics, bounds);
            }
            break;
        case BackgroundMediaType::video:
            if (video) {
                video->draw(graphics, bounds);
            }
            break;
        case BackgroundMediaType::unsupported:
        default:
            break;
        }
    }
};

bool decode_raster(
    const std::vector<BYTE>& bytes,
    BackgroundMediaType type,
    MediaSlot& output) {
    MediaSlot candidate;
    candidate.type = type;
    switch (type) {
    case BackgroundMediaType::animated_gif:
        candidate.gif = std::make_unique<AnimatedGif>();
        if (!candidate.gif->load_memory(bytes.data(), bytes.size())) {
            return false;
        }
        break;
    case BackgroundMediaType::wic_image:
        candidate.wic = std::make_unique<AnimatedWicBackground>();
        if (!candidate.wic->load_memory(bytes.data(), bytes.size())) {
            return false;
        }
        break;
    case BackgroundMediaType::still_image:
        candidate.still = std::make_unique<StillImageBackground>();
        if (!candidate.still->load_memory(bytes.data(), bytes.size())) {
            return false;
        }
        break;
    case BackgroundMediaType::video:
    case BackgroundMediaType::unsupported:
    default:
        return false;
    }
    if (!candidate.valid()) {
        return false;
    }
    output = std::move(candidate);
    return true;
}

bool settle_pending_video(
    MediaSlot& current,
    std::unique_ptr<MediaSlot>& pending,
    bool active,
    bool& last_load_failed) noexcept {
    if (!pending || !pending->video) {
        return false;
    }
    if (pending->video->has_frame()) {
        current = std::move(*pending);
        pending.reset();
        current.set_active(active);
        last_load_failed = false;
        return true;
    }
    if (pending->video->failed()) {
        pending.reset();
        last_load_failed = true;
        return true;
    }
    return false;
}

} // namespace

struct BackgroundRasterCache::Impl {
    MediaSlot current;
    std::unique_ptr<MediaSlot> pending_video;
    bool active = true;
    bool last_load_failed = false;
};

BackgroundRasterCache::BackgroundRasterCache()
    : impl_(std::make_unique<Impl>()) {
}

BackgroundRasterCache::~BackgroundRasterCache() = default;

BackgroundRasterCache::BackgroundRasterCache(
    BackgroundRasterCache&&) noexcept = default;

BackgroundRasterCache& BackgroundRasterCache::operator=(
    BackgroundRasterCache&&) noexcept = default;

void BackgroundRasterCache::clear() noexcept {
    if (!impl_) {
        return;
    }
    impl_->pending_video.reset();
    impl_->current = {};
    impl_->last_load_failed = false;
}

BackgroundRasterCache::Preparation
BackgroundRasterCache::prepare_file(
    const std::wstring& path) noexcept {
    Preparation output;
    try {
        auto file = open_stable_local_media_file(path);
        std::vector<BYTE> raster_bytes;
        output.type = probe_background_media_file(
            file, &raster_bytes);
        if (output.type == BackgroundMediaType::unsupported) {
            return output;
        }
        if (output.type == BackgroundMediaType::video) {
            output.file = std::move(file);
            output.prepared = true;
            return output;
        }

        auto raster = std::make_unique<BackgroundRasterCache>();
        MediaSlot slot;
        if (!decode_raster(raster_bytes, output.type, slot) ||
            !slot.valid()) {
            return output;
        }
        raster->impl_->current = std::move(slot);
        raster->impl_->last_load_failed = false;
        output.raster = std::move(raster);
        output.prepared = true;
    } catch (...) {
        output = {};
    }
    return output;
}

bool BackgroundRasterCache::start_prepared_video(
    const Preparation& preparation,
    HWND notification_window,
    UINT notification_message) noexcept {
    try {
        if (!preparation.ready() ||
            preparation.type != BackgroundMediaType::video ||
            !preparation.file) {
            return false;
        }
        if (!impl_) {
            impl_ = std::make_unique<Impl>();
        }
        auto candidate = std::make_unique<MediaSlot>();
        candidate->type = BackgroundMediaType::video;
        candidate->video =
            std::make_unique<LoopingVideoBackground>();
        if (!candidate->video->start(
                preparation.file,
                notification_window,
                notification_message)) {
            impl_->last_load_failed = true;
            return false;
        }
        candidate->set_active(impl_->active);
        impl_->pending_video = std::move(candidate);
        impl_->last_load_failed = false;
        return true;
    } catch (...) {
        if (impl_) {
            impl_->last_load_failed = true;
        }
        return false;
    }
}

void BackgroundRasterCache::swap(
    BackgroundRasterCache& other) noexcept {
    impl_.swap(other.impl_);
}

bool BackgroundRasterCache::load(
    const std::wstring& path) noexcept {
    try {
        if (!impl_) {
            impl_ = std::make_unique<Impl>();
        }
        auto preparation = prepare_file(path);
        if (!preparation.ready() ||
            preparation.type == BackgroundMediaType::video ||
            !preparation.raster) {
            impl_->last_load_failed = true;
            return false;
        }
        const bool active = impl_->active;
        impl_->pending_video.reset();
        impl_->current =
            std::move(preparation.raster->impl_->current);
        impl_->active = active;
        impl_->current.set_active(active);
        impl_->last_load_failed = false;
        return true;
    } catch (...) {
        if (impl_) {
            impl_->last_load_failed = true;
        }
        return false;
    }
}

bool BackgroundRasterCache::load(
    const std::wstring& path,
    HWND notification_window,
    UINT notification_message) noexcept {
    try {
        if (!impl_) {
            impl_ = std::make_unique<Impl>();
        }
        auto preparation = prepare_file(path);
        if (!preparation.ready()) {
            impl_->last_load_failed = true;
            return false;
        }
        if (preparation.type == BackgroundMediaType::video) {
            return start_prepared_video(
                preparation,
                notification_window,
                notification_message);
        }
        if (!preparation.raster) {
            impl_->last_load_failed = true;
            return false;
        }
        const bool active = impl_->active;
        impl_->pending_video.reset();
        impl_->current =
            std::move(preparation.raster->impl_->current);
        impl_->active = active;
        impl_->current.set_active(active);
        impl_->last_load_failed = false;
        return true;
    } catch (...) {
        if (impl_) {
            impl_->last_load_failed = true;
        }
        return false;
    }
}

BackgroundMediaType BackgroundRasterCache::media_type() const noexcept {
    return impl_ ? impl_->current.type
                 : BackgroundMediaType::unsupported;
}

bool BackgroundRasterCache::valid() const noexcept {
    return impl_ && impl_->current.valid();
}

bool BackgroundRasterCache::loading() const noexcept {
    if (!impl_ || !impl_->pending_video ||
        !impl_->pending_video->video) {
        return false;
    }
    return impl_->pending_video->video->running() &&
           !impl_->pending_video->video->has_frame();
}

bool BackgroundRasterCache::failed() const noexcept {
    return impl_ && impl_->last_load_failed;
}

bool BackgroundRasterCache::uses_frame_notifications() const noexcept {
    return impl_ &&
           impl_->current.type == BackgroundMediaType::video;
}

std::size_t BackgroundRasterCache::frame_count() const noexcept {
    return impl_ ? impl_->current.frame_count() : 0U;
}

UINT BackgroundRasterCache::current_frame() const noexcept {
    return impl_ ? impl_->current.current_frame() : 0U;
}

UINT BackgroundRasterCache::frame_delay_ms(
    UINT frame) const noexcept {
    return impl_ ? impl_->current.frame_delay_ms(frame) : 100U;
}

UINT BackgroundRasterCache::current_delay_ms() const noexcept {
    return impl_ ? impl_->current.current_delay_ms() : 100U;
}

bool BackgroundRasterCache::advance_by(
    UINT frame_count_value) noexcept {
    return impl_ &&
           impl_->current.advance_by(frame_count_value);
}

const Gdiplus::Bitmap*
BackgroundRasterCache::current_bitmap() const noexcept {
    return impl_ ? impl_->current.current_bitmap() : nullptr;
}

std::uint64_t
BackgroundRasterCache::current_bitmap_revision() const noexcept {
    return impl_
               ? impl_->current.current_bitmap_revision()
               : 0U;
}

VideoFramePoolDiagnostics
BackgroundRasterCache::frame_pool_diagnostics() const noexcept {
    return impl_
               ? impl_->current.frame_pool_diagnostics()
               : VideoFramePoolDiagnostics{};
}

void BackgroundRasterCache::set_active(bool active) noexcept {
    if (!impl_) {
        return;
    }
    impl_->active = active;
    impl_->current.set_active(active);
    if (impl_->pending_video) {
        impl_->pending_video->set_active(active);
    }
}

bool BackgroundRasterCache::acknowledge_notification(
    UINT_PTR token) noexcept {
    if (!impl_) {
        return false;
    }

    if (impl_->pending_video &&
        impl_->pending_video->video &&
        impl_->pending_video->video->acknowledge_notification(token)) {
        settle_pending_video(
            impl_->current,
            impl_->pending_video,
            impl_->active,
            impl_->last_load_failed);
        return true;
    }

    return impl_->current.video &&
           impl_->current.video->acknowledge_notification(token);
}

bool BackgroundRasterCache::consume_current_notification() noexcept {
    if (!impl_) {
        return false;
    }

    if (impl_->pending_video &&
        impl_->pending_video->video &&
        impl_->pending_video->video->consume_current_notification()) {
        settle_pending_video(
            impl_->current,
            impl_->pending_video,
            impl_->active,
            impl_->last_load_failed);
        return true;
    }

    return impl_->current.video &&
           impl_->current.video->consume_current_notification();
}

void BackgroundRasterCache::draw_aspect_fill(
    Gdiplus::Graphics& graphics,
    const Gdiplus::RectF& bounds) const noexcept {
    if (!impl_ || !impl_->current.valid() ||
        !std::isfinite(bounds.X) || !std::isfinite(bounds.Y) ||
        !std::isfinite(bounds.Width) || !std::isfinite(bounds.Height) ||
        bounds.Width <= 0.0f || bounds.Height <= 0.0f) {
        return;
    }
    try {
        impl_->current.draw(graphics, bounds);
    } catch (...) {
        // Paint must remain noexcept even if a platform decoder reports a
        // transient drawing failure.
    }
}

} // namespace samuel::library_visualizer
