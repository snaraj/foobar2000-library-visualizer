// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#include "animated_gif.h"
#include "runtime_safety.h"

#include <gdiplusimaging.h>
#include <shlwapi.h>

#include <cstdint>
#include <cstring>
#include <limits>

namespace samuel::library_visualizer {
namespace {

} // namespace

void AnimatedGif::clear() {
    frames_.clear();
    current_frame_ = 0;
    delays_ms_.clear();
}

bool AnimatedGif::load(const std::wstring& path) {
    clear();
    std::vector<BYTE> bytes;
    if (!read_bounded_image_file(path, bytes)) {
        return false;
    }
    return load_memory(bytes.data(), bytes.size());
}

bool AnimatedGif::load_memory(
    const void* bytes,
    std::size_t byte_count) {
    clear();
    if (!bytes ||
        !safety::valid_image_source_bytes(byte_count) ||
        byte_count > std::numeric_limits<UINT>::max()) {
        return false;
    }

    try {
        IStream* raw_stream = SHCreateMemStream(
            static_cast<const BYTE*>(bytes),
            static_cast<UINT>(byte_count));
        if (!raw_stream) {
            return false;
        }
        const auto release_stream = [](IStream* value) {
            if (value) {
                value->Release();
            }
        };
        std::unique_ptr<IStream, decltype(release_stream)> stream(
            raw_stream, release_stream);
        std::unique_ptr<Gdiplus::Bitmap> source(
            Gdiplus::Bitmap::FromStream(stream.get(), FALSE));
        return source && decode(*source);
    } catch (...) {
        clear();
        return false;
    }
}

bool AnimatedGif::decode(Gdiplus::Bitmap& source) {
    clear();
    const UINT width = source.GetWidth();
    const UINT height = source.GetHeight();
    if (source.GetLastStatus() != Gdiplus::Ok ||
        width == 0 || height == 0 ||
        width > safety::k_max_media_dimension ||
        height > safety::k_max_media_dimension) {
        return false;
    }

    const UINT dimensions = source.GetFrameDimensionsCount();
    if (dimensions == 0 || dimensions > 32) {
        return false;
    }
    std::vector<GUID> ids(dimensions);
    if (source.GetFrameDimensionsList(ids.data(), dimensions) != Gdiplus::Ok) {
        return false;
    }

    GUID dimension = ids.front();
    for (const auto& id : ids) {
        if (IsEqualGUID(id, Gdiplus::FrameDimensionTime)) {
            dimension = id;
            break;
        }
    }

    const UINT frame_count = source.GetFrameCount(&dimension);
    std::size_t retained_bytes = 0;
    if (!safety::checked_gif_retained_bytes(
            width, height, frame_count, retained_bytes)) {
        return false;
    }

    delays_ms_.assign(frame_count, 100);
    const UINT property_size = source.GetPropertyItemSize(PropertyTagFrameDelay);
    if (property_size >= sizeof(Gdiplus::PropertyItem) &&
        property_size <= safety::k_max_gif_property_bytes) {
        std::vector<BYTE> buffer(property_size);
        auto* item = reinterpret_cast<Gdiplus::PropertyItem*>(buffer.data());
        if (source.GetPropertyItem(
                PropertyTagFrameDelay, property_size, item) == Gdiplus::Ok &&
            item->value != nullptr && item->length >= sizeof(UINT)) {
            const size_t count =
                std::min<size_t>(frame_count, item->length / sizeof(UINT));
            for (size_t index = 0; index < count; ++index) {
                UINT centiseconds = 0;
                std::memcpy(
                    &centiseconds,
                    static_cast<const BYTE*>(item->value) +
                        index * sizeof(UINT),
                    sizeof(UINT));
                delays_ms_[index] =
                    safety::normalize_gif_delay_ms(centiseconds);
            }
        }
    }

    frames_.reserve(frame_count);
    for (UINT index = 0; index < frame_count; ++index) {
        if (source.SelectActiveFrame(&dimension, index) != Gdiplus::Ok) {
            clear();
            return false;
        }

        auto frame = std::make_unique<Gdiplus::Bitmap>(
            width, height, PixelFormat32bppPARGB);
        if (frame->GetLastStatus() != Gdiplus::Ok) {
            clear();
            return false;
        }
        Gdiplus::Graphics graphics(frame.get());
        graphics.Clear(Gdiplus::Color(0, 0, 0, 0));
        graphics.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
        if (graphics.DrawImage(
                &source,
                Gdiplus::Rect(
                    0,
                    0,
                    static_cast<INT>(width),
                    static_cast<INT>(height)),
                0,
                0,
                static_cast<INT>(width),
                static_cast<INT>(height),
                Gdiplus::UnitPixel) != Gdiplus::Ok) {
            clear();
            return false;
        }
        frames_.push_back(std::move(frame));
    }

    current_frame_ = 0;
    return true;
}

UINT AnimatedGif::frame_delay_ms(UINT frame) const noexcept {
    if (delays_ms_.empty()) {
        return 100;
    }
    return delays_ms_[std::min<size_t>(
        frame, delays_ms_.size() - 1)];
}

UINT AnimatedGif::current_delay_ms() const noexcept {
    return frame_delay_ms(current_frame_);
}

bool AnimatedGif::advance_by(UINT frame_count) noexcept {
    if (!valid()) {
        return false;
    }
    const auto count = static_cast<UINT>(frames_.size());
    current_frame_ =
        (current_frame_ + frame_count % count) % count;
    return true;
}

void AnimatedGif::draw(
    Gdiplus::Graphics& graphics,
    const Gdiplus::RectF& bounds) {
    if (!valid()) {
        return;
    }
    const auto index = std::min<std::size_t>(
        current_frame_, frames_.size() - 1);
    auto* frame = frames_[index].get();
    if (!frame || frame->GetLastStatus() != Gdiplus::Ok ||
        !std::isfinite(bounds.X) || !std::isfinite(bounds.Y) ||
        !std::isfinite(bounds.Width) || !std::isfinite(bounds.Height) ||
        bounds.Width <= 0.0f || bounds.Height <= 0.0f) {
        return;
    }
    const float width = static_cast<float>(frame->GetWidth());
    const float height = static_cast<float>(frame->GetHeight());
    const float scale = std::max(bounds.Width / width, bounds.Height / height);
    const float crop_w = bounds.Width / scale;
    const float crop_h = bounds.Height / scale;
    const float crop_x = (width - crop_w) * 0.5f;
    const float crop_y = (height - crop_h) * 0.5f;
    graphics.SetInterpolationMode(Gdiplus::InterpolationModeNearestNeighbor);
    graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    graphics.DrawImage(
        frame,
        bounds,
        crop_x,
        crop_y,
        crop_w,
        crop_h,
        Gdiplus::UnitPixel);
}

} // namespace samuel::library_visualizer
