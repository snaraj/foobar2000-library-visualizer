// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include "../shared/album_art_backdrop_policy.h"

#include <Windows.h>
#include <objidl.h>
#include <cstddef>
#include <cstdint>
#include <gdiplus.h>
#include <memory>
#include <vector>

namespace samuel::fb2kui {

// Immutable pixels copied from the already accepted render-class-0 image.
// The main thread performs only the bounded copy; scaling and blur remain on
// AlbumArtBackdropRuntime's worker. No GDI+ object crosses that boundary.
struct AlbumArtBackdropPixels final {
    std::uint32_t width = 0U;
    std::uint32_t height = 0U;
    std::vector<std::uint32_t> pargb;

    bool valid() const noexcept;
};

using AlbumArtBackdropPixelOwner =
    std::shared_ptr<const AlbumArtBackdropPixels>;

struct AlbumArtBackdropImagePreparation final {
    std::unique_ptr<Gdiplus::Bitmap> bitmap;
    // Populated only for the decoded-pixel fallback. An initial source is
    // compacted to the fixed 768-edge working set so later reblur operations
    // never repeat the larger main-thread capture.
    AlbumArtBackdropPixelOwner working_owner;
};

AlbumArtBackdropPixelOwner capture_album_art_backdrop_pixels(
    Gdiplus::Bitmap* source) noexcept;

AlbumArtBackdropImagePreparation prepare_album_art_backdrop_encoded(
    const void* data,
    std::size_t size,
    int blur_percent) noexcept;

AlbumArtBackdropImagePreparation prepare_album_art_backdrop_pixels(
    AlbumArtBackdropPixelOwner source,
    int blur_percent) noexcept;

} // namespace samuel::fb2kui
