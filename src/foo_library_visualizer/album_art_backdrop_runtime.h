// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include "../shared/album_art_backdrop_policy.h"

#include <SDK/foobar2000.h>

#include <functional>
#include <gdiplus.h>
#include <memory>

namespace samuel::fb2kui {

struct PreparedAlbumArtBackdrop {
    library_visualizer::album_art_backdrop_policy::Key key{};
    std::unique_ptr<Gdiplus::Bitmap> bitmap;
    bool prepared = false;
};

// Panel-owned latest-only derivative queue. The source memBlockRef is the
// immutable encoded owner exposed by ArtworkCacheRuntime's already-accepted
// selected stage image (render class 0); the backdrop never starts a second
// host artwork request or reads a GDI+ object concurrently with paint.
// Decode, scaling, blur, and stale-result destruction never run in WM_PAINT.
class AlbumArtBackdropRuntime final {
public:
    using Key =
        library_visualizer::album_art_backdrop_policy::Key;
    using Completion = std::function<void(
        std::shared_ptr<PreparedAlbumArtBackdrop>)>;

    AlbumArtBackdropRuntime();
    ~AlbumArtBackdropRuntime();

    AlbumArtBackdropRuntime(
        const AlbumArtBackdropRuntime&) = delete;
    AlbumArtBackdropRuntime& operator=(
        const AlbumArtBackdropRuntime&) = delete;

    void set_completion(Completion completion) noexcept;
    bool request(
        Key key,
        fb2k::memBlockRef encoded_owner) noexcept;
    void cancel() noexcept;

    // Best-effort nonblocking retirement for the final panel-owned bitmap.
    // Accepted replacements swap the old bitmap into their result and retire
    // it through the same process-lifetime worker without UI-thread release.
    void retire(
        std::unique_ptr<Gdiplus::Bitmap>& bitmap,
        Key& key) noexcept;

    struct State;

private:
    std::shared_ptr<State> state_;
};

} // namespace samuel::fb2kui
