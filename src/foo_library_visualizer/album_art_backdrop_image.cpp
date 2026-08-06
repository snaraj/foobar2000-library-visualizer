// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#include "album_art_backdrop_image.h"

#include <objidl.h>
#include <shlwapi.h>

#include <algorithm>
#include <climits>
#include <cstring>
#include <limits>
#include <utility>

namespace samuel::fb2kui {

namespace backdrop_policy =
    library_visualizer::album_art_backdrop_policy;

namespace {

using PixelOwner = AlbumArtBackdropPixelOwner;

PixelOwner copy_bitmap_pixels(
    Gdiplus::Bitmap* source,
    std::uint32_t maximum_edge,
    std::uint64_t maximum_pixels) {
    if (!source || source->GetLastStatus() != Gdiplus::Ok) {
        return {};
    }
    const auto width = source->GetWidth();
    const auto height = source->GetHeight();
    const auto count =
        static_cast<std::uint64_t>(width) * height;
    if (width == 0U || height == 0U || width > maximum_edge ||
        height > maximum_edge || count > maximum_pixels ||
        count > static_cast<std::uint64_t>(
                    std::numeric_limits<std::size_t>::max())) {
        return {};
    }

    Gdiplus::BitmapData locked{};
    const Gdiplus::Rect bounds(
        0,
        0,
        static_cast<INT>(width),
        static_cast<INT>(height));
    if (source->LockBits(
            &bounds,
            Gdiplus::ImageLockModeRead,
            PixelFormat32bppPARGB,
            &locked) != Gdiplus::Ok ||
        !locked.Scan0 || locked.Stride == 0) {
        return {};
    }

    PixelOwner output;
    try {
        const auto stride =
            static_cast<std::int64_t>(locked.Stride);
        const auto stride_magnitude =
            stride < 0 ? -stride : stride;
        const auto row_bytes =
            static_cast<std::uint64_t>(width) *
            sizeof(std::uint32_t);
        if (static_cast<std::uint64_t>(stride_magnitude) <
            row_bytes) {
            source->UnlockBits(&locked);
            return {};
        }

        auto pixels = std::make_shared<AlbumArtBackdropPixels>();
        pixels->width = width;
        pixels->height = height;
        pixels->pargb.resize(static_cast<std::size_t>(count));
        for (std::uint32_t y = 0U; y < height; ++y) {
            const auto* row =
                static_cast<const std::uint8_t*>(locked.Scan0) +
                static_cast<std::ptrdiff_t>(y) *
                    static_cast<std::ptrdiff_t>(locked.Stride);
            std::memcpy(
                pixels->pargb.data() +
                    static_cast<std::size_t>(y) * width,
                row,
                static_cast<std::size_t>(row_bytes));
        }
        output = std::move(pixels);
    } catch (...) {
    }
    source->UnlockBits(&locked);
    return output;
}

std::unique_ptr<Gdiplus::Bitmap> bitmap_from_pixels(
    const AlbumArtBackdropPixels& source) {
    if (!source.valid() ||
        source.width > static_cast<std::uint32_t>(INT_MAX) ||
        source.height > static_cast<std::uint32_t>(INT_MAX)) {
        return {};
    }
    auto output = std::make_unique<Gdiplus::Bitmap>(
        static_cast<INT>(source.width),
        static_cast<INT>(source.height),
        PixelFormat32bppPARGB);
    if (!output || output->GetLastStatus() != Gdiplus::Ok) {
        return {};
    }

    Gdiplus::BitmapData locked{};
    const Gdiplus::Rect bounds(
        0,
        0,
        static_cast<INT>(source.width),
        static_cast<INT>(source.height));
    if (output->LockBits(
            &bounds,
            Gdiplus::ImageLockModeWrite,
            PixelFormat32bppPARGB,
            &locked) != Gdiplus::Ok ||
        !locked.Scan0 || locked.Stride == 0) {
        return {};
    }

    bool copied = false;
    try {
        const auto stride =
            static_cast<std::int64_t>(locked.Stride);
        const auto stride_magnitude =
            stride < 0 ? -stride : stride;
        const auto row_bytes =
            static_cast<std::uint64_t>(source.width) *
            sizeof(std::uint32_t);
        if (static_cast<std::uint64_t>(stride_magnitude) >=
            row_bytes) {
            for (std::uint32_t y = 0U; y < source.height; ++y) {
                auto* row =
                    static_cast<std::uint8_t*>(locked.Scan0) +
                    static_cast<std::ptrdiff_t>(y) *
                        static_cast<std::ptrdiff_t>(locked.Stride);
                std::memcpy(
                    row,
                    source.pargb.data() +
                        static_cast<std::size_t>(y) * source.width,
                    static_cast<std::size_t>(row_bytes));
            }
            copied = true;
        }
    } catch (...) {
    }
    output->UnlockBits(&locked);
    return copied ? std::move(output) : nullptr;
}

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
    auto result = std::make_unique<Gdiplus::Bitmap>(
        static_cast<INT>(size.width),
        static_cast<INT>(size.height),
        PixelFormat32bppPARGB);
    if (!result || result->GetLastStatus() != Gdiplus::Ok) {
        return {};
    }
    Gdiplus::Graphics graphics(result.get());
    graphics.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
    graphics.SetInterpolationMode(
        Gdiplus::InterpolationModeHighQualityBicubic);
    if (graphics.DrawImage(
            source,
            Gdiplus::Rect(
                0,
                0,
                static_cast<INT>(size.width),
                static_cast<INT>(size.height)),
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
    const auto plan = backdrop_policy::blur_plan(blur_percent);
    if (plan.operation == backdrop_policy::BlurOperation::none) {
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
        const auto row = [&](int y) noexcept {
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
        if (plan.operation ==
            backdrop_policy::BlurOperation::complete_diffusion) {
            success = backdrop_policy::diffuse_argb_completely(
                pixels.data(), pixels.size());
        } else {
            std::vector<std::uint32_t> scratch(count);
            for (int pass = 0; pass < plan.passes; ++pass) {
                box_blur_horizontal(
                    pixels,
                    scratch,
                    width,
                    height,
                    plan.radius_pixels);
                box_blur_vertical(
                    scratch,
                    pixels,
                    width,
                    height,
                    plan.radius_pixels);
            }
            success = true;
        }
        if (success) {
            for (int y = 0; y < height; ++y) {
                std::memcpy(
                    row(y),
                    pixels.data() +
                        static_cast<std::size_t>(y) *
                            static_cast<std::size_t>(width),
                    static_cast<std::size_t>(width) *
                        sizeof(std::uint32_t));
            }
        }
    } catch (...) {
    }
    bitmap.UnlockBits(&locked);
    return success;
}

} // namespace

bool AlbumArtBackdropPixels::valid() const noexcept {
    return width > 0U && height > 0U &&
           width <= backdrop_policy::maximum_decoded_capture_edge &&
           height <= backdrop_policy::maximum_decoded_capture_edge &&
           static_cast<std::uint64_t>(width) * height <=
               backdrop_policy::maximum_decoded_capture_pixels &&
           pargb.size() ==
               static_cast<std::size_t>(width) * height;
}

AlbumArtBackdropPixelOwner capture_album_art_backdrop_pixels(
    Gdiplus::Bitmap* source) noexcept {
    try {
        return copy_bitmap_pixels(
            source,
            backdrop_policy::maximum_decoded_capture_edge,
            backdrop_policy::maximum_decoded_capture_pixels);
    } catch (...) {
        return {};
    }
}

AlbumArtBackdropImagePreparation prepare_album_art_backdrop_encoded(
    const void* data,
    std::size_t size,
    int blur_percent) noexcept {
    AlbumArtBackdropImagePreparation output;
    try {
        if (!data || size == 0U ||
            size > backdrop_policy::maximum_encoded_bytes ||
            size > static_cast<std::size_t>(UINT_MAX)) {
            return output;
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
                static_cast<const BYTE*>(data),
                static_cast<UINT>(size)));
        if (!stream) {
            return output;
        }
        std::unique_ptr<Gdiplus::Bitmap> source(
            Gdiplus::Bitmap::FromStream(stream.get()));
        if (!source || source->GetLastStatus() != Gdiplus::Ok ||
            !backdrop_policy::source_size_allowed(
                source->GetWidth(), source->GetHeight())) {
            return output;
        }
        output.bitmap = make_working_copy(source.get());
        if (!output.bitmap ||
            !blur_bitmap(*output.bitmap, blur_percent)) {
            output.bitmap.reset();
        }
    } catch (...) {
        output = {};
    }
    return output;
}

AlbumArtBackdropImagePreparation prepare_album_art_backdrop_pixels(
    AlbumArtBackdropPixelOwner source,
    int blur_percent) noexcept {
    AlbumArtBackdropImagePreparation output;
    try {
        if (!source || !source->valid()) {
            return output;
        }
        auto decoded = bitmap_from_pixels(*source);
        if (!decoded) {
            return output;
        }
        const bool already_bounded =
            source->width <= backdrop_policy::working_dimension &&
            source->height <= backdrop_policy::working_dimension;
        if (already_bounded) {
            output.bitmap = std::move(decoded);
            output.working_owner = std::move(source);
        } else {
            output.bitmap = make_working_copy(decoded.get());
            if (output.bitmap) {
                output.working_owner = copy_bitmap_pixels(
                    output.bitmap.get(),
                    backdrop_policy::working_dimension,
                    backdrop_policy::working_pixels);
            }
        }
        if (!output.bitmap || !output.working_owner ||
            !output.working_owner->valid() ||
            !blur_bitmap(*output.bitmap, blur_percent)) {
            output = {};
        }
    } catch (...) {
        output = {};
    }
    return output;
}

} // namespace samuel::fb2kui
