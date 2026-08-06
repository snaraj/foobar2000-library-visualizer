// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include "../shared/album_art_backdrop_policy.h"
#include "album_art_backdrop_image.h"

#include <SDK/foobar2000.h>

#include <functional>
#include <gdiplus.h>
#include <memory>

namespace samuel::fb2kui {

enum class AlbumArtBackdropSourceKind : std::uint8_t {
    none,
    encoded,
    pixels,
};


struct PreparedAlbumArtBackdrop {
    library_visualizer::album_art_backdrop_policy::Key key{};
    std::unique_ptr<Gdiplus::Bitmap> bitmap;
    AlbumArtBackdropPixelOwner working_owner;
    AlbumArtBackdropSourceKind source_kind =
        AlbumArtBackdropSourceKind::none;
    bool prepared = false;
};

// Panel-owned latest-only derivative queue. Encoded sourceData() is preferred
// but optional. The fallback is an immutable pixel copy of the same accepted
// render-class-0 resident; the worker never touches the GDI+ object used by
// paint. Decode, scaling, blur, and stale-result destruction never run there.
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
    bool request_encoded(
        Key key,
        fb2k::memBlockRef encoded_owner) noexcept;
    bool request_pixels(
        Key key,
        AlbumArtBackdropPixelOwner pixel_owner) noexcept;
    void cancel() noexcept;

    // Best-effort nonblocking retirement for the final panel-owned bitmap.
    // Accepted replacements swap the old bitmap into their result and retire
    // it through the same process-lifetime worker without UI-thread release.
    void retire(
        std::unique_ptr<Gdiplus::Bitmap>& bitmap,
        Key& key) noexcept;

    struct State;

private:
    bool submit_request(
        Key key,
        fb2k::memBlockRef encoded_owner,
        AlbumArtBackdropPixelOwner pixel_owner) noexcept;

    std::shared_ptr<State> state_;
};


} // namespace samuel::fb2kui
