// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace samuel::fb2kui {

enum class GpuTextAlignment : std::uint8_t {
    leading = 0,
    center = 1,
    trailing = 2,
};

struct GpuSceneStatistics final {
    std::uint64_t target_resource_creates = 0U;
    std::uint64_t text_format_creates = 0U;
    std::uint64_t primitive_draws = 0U;
    std::uint64_t text_draws = 0U;
};

// Small target-domain resource owner for the native Direct2D scene.
//
// The only target-dependent object is one recolored solid brush. DirectWrite
// formats are device-independent and retained in a fixed 32-entry cache.
// prepare_* is called before BeginDraw; draw_* never creates a COM resource.
class GpuSceneResources final {
public:
    static constexpr std::size_t max_text_formats = 32U;

    bool prepare_target(
        ID2D1RenderTarget* target,
        std::uint64_t target_generation) noexcept;
    bool prepare_text(
        float pixel_size,
        GpuTextAlignment alignment,
        bool semibold = false) noexcept;
    int measure_text_width(
        std::wstring_view text,
        float pixel_size,
        bool semibold = false) noexcept;

    void discard_device_resources() noexcept;
    void discard() noexcept;

    bool fill_rectangle(
        const D2D1_RECT_F& bounds,
        D2D1_COLOR_F color) noexcept;
    bool fill_rounded_rectangle(
        const D2D1_RECT_F& bounds,
        float radius,
        D2D1_COLOR_F color) noexcept;
    bool draw_rounded_rectangle(
        const D2D1_RECT_F& bounds,
        float radius,
        D2D1_COLOR_F color,
        float stroke_width) noexcept;
    bool draw_line(
        D2D1_POINT_2F start,
        D2D1_POINT_2F end,
        D2D1_COLOR_F color,
        float stroke_width = 1.0F) noexcept;
    bool draw_ellipse(
        const D2D1_ELLIPSE& ellipse,
        D2D1_COLOR_F color,
        float stroke_width = 1.0F) noexcept;
    bool fill_ellipse(
        const D2D1_ELLIPSE& ellipse,
        D2D1_COLOR_F color) noexcept;
    bool draw_text(
        std::wstring_view text,
        const D2D1_RECT_F& bounds,
        float pixel_size,
        GpuTextAlignment alignment,
        D2D1_COLOR_F color,
        bool semibold = false) noexcept;

    GpuSceneStatistics statistics() const noexcept {
        return statistics_;
    }
    std::size_t cached_text_format_count() const noexcept {
        return text_formats_.size();
    }

private:
    struct TextFormatEntry final {
        std::uint32_t quantized_size = 0U;
        GpuTextAlignment alignment = GpuTextAlignment::leading;
        bool semibold = false;
        std::uint64_t last_use = 0U;
        Microsoft::WRL::ComPtr<IDWriteTextFormat> format;
        Microsoft::WRL::ComPtr<IDWriteInlineObject> ellipsis;
    };

    bool ensure_dwrite_factory() noexcept;
    bool set_color(D2D1_COLOR_F color) noexcept;
    IDWriteTextFormat* find_text_format(
        float pixel_size,
        GpuTextAlignment alignment,
        bool semibold) noexcept;
    static std::uint32_t quantize_size(float value) noexcept;
    static bool valid_rect(const D2D1_RECT_F& value) noexcept;

    ID2D1RenderTarget* target_ = nullptr;
    std::uint64_t target_generation_ = 0U;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> solid_brush_;
    Microsoft::WRL::ComPtr<IDWriteFactory> dwrite_factory_;
    std::vector<TextFormatEntry> text_formats_;
    std::uint64_t text_format_clock_ = 0U;
    GpuSceneStatistics statistics_{};
};

} // namespace samuel::fb2kui
