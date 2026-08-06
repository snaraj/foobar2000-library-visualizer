// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include "background_media.h"

#include <Windows.h>
#include <gdiplus.h>

#include <cstddef>
#include <memory>
#include <string>

namespace samuel::library_visualizer {

// Transactional facade over every supported background decoder.
//
// Raster sources are fully decoded before they replace the current media.
// Video sources decode asynchronously and replace the current media only
// after acknowledge_notification() observes their first coherent frame.
// Paint and timer callbacks therefore never reopen source files and a failed
// replacement never produces a one-frame black flash.
class BackgroundRasterCache final {
public:
    struct Preparation;

    BackgroundRasterCache();
    ~BackgroundRasterCache();

    BackgroundRasterCache(BackgroundRasterCache&&) noexcept;
    BackgroundRasterCache& operator=(BackgroundRasterCache&&) noexcept;
    BackgroundRasterCache(const BackgroundRasterCache&) = delete;
    BackgroundRasterCache& operator=(const BackgroundRasterCache&) = delete;

    void clear() noexcept;

    // Decoder-heavy classification and raster preparation. Call this only on
    // the bounded background preparation lane; the returned object contains
    // a fully decoded raster or its still-open exact video file authority.
    static Preparation prepare_file(
        const std::wstring& path) noexcept;

    // Starts a video already classified by prepare_file(), without probing
    // the file or opening a decoder on the window thread.
    bool start_prepared_video(
        const Preparation& preparation,
        HWND notification_window,
        UINT notification_message) noexcept;

    // O(1) publication. The other cache receives the replaced media and can
    // be retired on the preparation worker.
    void swap(BackgroundRasterCache& other) noexcept;

    // Synchronous, byte-signature-authoritative raster load. Still images,
    // GIF, APNG and WIC-backed WebP are supported. A video source returns
    // false because asynchronous video requires a notification target.
    bool load(const std::wstring& path) noexcept;

    // Full media load. Raster inputs commit synchronously. Video inputs start
    // a bounded Media Foundation worker and remain pending until their first
    // notification is acknowledged.
    bool load(
        const std::wstring& path,
        HWND notification_window,
        UINT notification_message) noexcept;

    BackgroundMediaType media_type() const noexcept;
    bool valid() const noexcept;
    bool loading() const noexcept;
    bool failed() const noexcept;
    bool uses_frame_notifications() const noexcept;

    std::size_t frame_count() const noexcept;
    UINT current_frame() const noexcept;
    UINT frame_delay_ms(UINT frame) const noexcept;
    UINT current_delay_ms() const noexcept;
    bool advance_by(UINT frame_count) noexcept;
    bool advance() noexcept { return advance_by(1U); }
    // Returns the decoder-prepared complete bitmap currently selected for
    // paint. The pointer remains owned by this cache and is never wrapped or
    // decoded by the Direct2D compositor.
    const Gdiplus::Bitmap* current_bitmap() const noexcept;
    std::uint64_t current_bitmap_revision() const noexcept;
    VideoFramePoolDiagnostics
    frame_pool_diagnostics() const noexcept;

    // Park/resume asynchronous video work when the host element is hidden or
    // reduced motion is active. Raster frame scheduling remains host-owned.
    void set_active(bool active) noexcept;

    // Pass the WPARAM token from the configured video frame message. Returns
    // true only for a notification owned by this cache.
    bool acknowledge_notification(UINT_PTR token) noexcept;
    // Paint-path fallback for a failed PostMessage. This consumes only the
    // currently owned session and never accepts an external/stale token.
    bool consume_current_notification() noexcept;

    void draw_aspect_fill(
        Gdiplus::Graphics& graphics,
        const Gdiplus::RectF& bounds) const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

struct BackgroundRasterCache::Preparation final {
    BackgroundMediaType type = BackgroundMediaType::unsupported;
    StableMediaFileRef file;
    std::unique_ptr<BackgroundRasterCache> raster;
    bool prepared = false;

    bool ready() const noexcept {
        return prepared;
    }
};

} // namespace samuel::library_visualizer
