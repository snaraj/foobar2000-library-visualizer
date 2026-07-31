// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include "media_file_io.h"

#include <objidl.h>
#include <gdiplus.h>

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace samuel::library_visualizer {

class AnimatedGif {
public:
    void clear();
    bool load(const std::wstring& path);
    bool load_memory(const void* bytes, std::size_t byte_count);

    bool valid() const noexcept { return !frames_.empty(); }
    UINT frame_count() const noexcept {
        return static_cast<UINT>(frames_.size());
    }
    UINT current_frame() const noexcept { return current_frame_; }
    UINT frame_delay_ms(UINT frame) const noexcept;
    UINT current_delay_ms() const noexcept;
    bool advance_by(UINT frame_count) noexcept;
    bool advance() noexcept { return advance_by(1U); }
    const Gdiplus::Bitmap* current_bitmap() const noexcept {
        return current_frame_ < frames_.size()
                   ? frames_[current_frame_].get()
                   : nullptr;
    }

    void draw(Gdiplus::Graphics& graphics, const Gdiplus::RectF& bounds);

private:
    bool decode(Gdiplus::Bitmap& source);

    std::vector<std::unique_ptr<Gdiplus::Bitmap>> frames_;
    UINT current_frame_ = 0;
    std::vector<UINT> delays_ms_;
};

} // namespace samuel::library_visualizer
