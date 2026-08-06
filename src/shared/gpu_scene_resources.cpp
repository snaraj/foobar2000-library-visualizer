// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#include "gpu_scene_resources.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace samuel::fb2kui {

std::uint32_t GpuSceneResources::quantize_size(float value) noexcept {
    if (!std::isfinite(value)) {
        return 0U;
    }
    return static_cast<std::uint32_t>(std::clamp<long>(
        std::lround(std::clamp(value, 1.0F, 4096.0F) * 16.0F),
        16L,
        65536L));
}

bool GpuSceneResources::valid_rect(
    const D2D1_RECT_F& value) noexcept {
    return std::isfinite(value.left) &&
           std::isfinite(value.top) &&
           std::isfinite(value.right) &&
           std::isfinite(value.bottom) &&
           value.right > value.left &&
           value.bottom > value.top;
}

bool GpuSceneResources::ensure_dwrite_factory() noexcept {
    if (dwrite_factory_) {
        return true;
    }
    return SUCCEEDED(DWriteCreateFactory(
        DWRITE_FACTORY_TYPE_SHARED,
        __uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown**>(
            dwrite_factory_.ReleaseAndGetAddressOf())));
}

void GpuSceneResources::discard_device_resources() noexcept {
    solid_brush_.Reset();
    target_ = nullptr;
    target_generation_ = 0U;
}

void GpuSceneResources::discard() noexcept {
    discard_device_resources();
    text_formats_.clear();
    text_format_clock_ = 0U;
    dwrite_factory_.Reset();
}

bool GpuSceneResources::prepare_target(
    ID2D1RenderTarget* target,
    std::uint64_t target_generation) noexcept {
    if (!target || target_generation == 0U) {
        discard_device_resources();
        return false;
    }
    if (target_ == target &&
        target_generation_ == target_generation &&
        solid_brush_) {
        return ensure_dwrite_factory();
    }
    discard_device_resources();
    target_ = target;
    target_generation_ = target_generation;
    if (FAILED(target_->CreateSolidColorBrush(
            D2D1::ColorF(D2D1::ColorF::White),
            solid_brush_.ReleaseAndGetAddressOf())) ||
        !solid_brush_) {
        discard_device_resources();
        return false;
    }
    ++statistics_.target_resource_creates;
    return ensure_dwrite_factory();
}

bool GpuSceneResources::prepare_text(
    float pixel_size,
    GpuTextAlignment alignment,
    bool semibold) noexcept {
    const auto quantized = quantize_size(pixel_size);
    if (quantized == 0U || !ensure_dwrite_factory()) {
        return false;
    }
    ++text_format_clock_;
    if (text_format_clock_ == 0U) {
        text_format_clock_ = 1U;
        for (auto& entry : text_formats_) {
            entry.last_use = 0U;
        }
    }
    const auto found = std::find_if(
        text_formats_.begin(),
        text_formats_.end(),
        [quantized, alignment, semibold](
            const TextFormatEntry& entry) {
            return entry.quantized_size == quantized &&
                   entry.alignment == alignment &&
                   entry.semibold == semibold &&
                   entry.format;
        });
    if (found != text_formats_.end()) {
        found->last_use = text_format_clock_;
        return true;
    }
    if (text_formats_.size() >= max_text_formats) {
        // Current-frame formats were just touched by their preflight calls,
        // so bounded LRU replacement removes a cold monitor-DPI variant
        // without invalidating a format required later in this draw.
        const auto oldest = std::min_element(
            text_formats_.begin(),
            text_formats_.end(),
            [](const TextFormatEntry& left,
               const TextFormatEntry& right) {
                return left.last_use < right.last_use;
            });
        if (oldest == text_formats_.end()) {
            return false;
        }
        text_formats_.erase(oldest);
    }

    TextFormatEntry entry;
    entry.quantized_size = quantized;
    entry.alignment = alignment;
    entry.semibold = semibold;
    entry.last_use = text_format_clock_;
    const auto weight = semibold
                            ? DWRITE_FONT_WEIGHT_SEMI_BOLD
                            : DWRITE_FONT_WEIGHT_NORMAL;
    if (FAILED(dwrite_factory_->CreateTextFormat(
            L"Segoe UI",
            nullptr,
            weight,
            DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL,
            static_cast<float>(quantized) / 16.0F,
            L"",
            entry.format.GetAddressOf())) ||
        !entry.format) {
        return false;
    }
    const auto dwrite_alignment =
        alignment == GpuTextAlignment::center
            ? DWRITE_TEXT_ALIGNMENT_CENTER
            : (alignment == GpuTextAlignment::trailing
                   ? DWRITE_TEXT_ALIGNMENT_TRAILING
                   : DWRITE_TEXT_ALIGNMENT_LEADING);
    if (FAILED(entry.format->SetTextAlignment(dwrite_alignment)) ||
        FAILED(entry.format->SetParagraphAlignment(
            DWRITE_PARAGRAPH_ALIGNMENT_CENTER)) ||
        FAILED(entry.format->SetWordWrapping(
            DWRITE_WORD_WRAPPING_NO_WRAP))) {
        return false;
    }
    DWRITE_TRIMMING trimming{};
    trimming.granularity =
        DWRITE_TRIMMING_GRANULARITY_CHARACTER;
    if (SUCCEEDED(dwrite_factory_->CreateEllipsisTrimmingSign(
            entry.format.Get(),
            entry.ellipsis.GetAddressOf()))) {
        (void)entry.format->SetTrimming(
            &trimming, entry.ellipsis.Get());
    }
    try {
        text_formats_.push_back(std::move(entry));
    } catch (...) {
        return false;
    }
    ++statistics_.text_format_creates;
    return true;
}


int GpuSceneResources::measure_text_width(
    std::wstring_view text,
    float pixel_size,
    bool semibold) noexcept {
    if (text.empty()) {
        return 0;
    }
    if (text.size() >
            static_cast<std::size_t>(
                std::numeric_limits<UINT32>::max()) ||
        !prepare_text(
            pixel_size, GpuTextAlignment::leading, semibold)) {
        return 0;
    }
    auto* format = find_text_format(
        pixel_size, GpuTextAlignment::leading, semibold);
    if (!format || !dwrite_factory_) {
        return 0;
    }
    Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
    constexpr float measurement_extent = 1048576.0F;
    if (FAILED(dwrite_factory_->CreateTextLayout(
            text.data(),
            static_cast<UINT32>(text.size()),
            format,
            measurement_extent,
            measurement_extent,
            layout.GetAddressOf())) ||
        !layout) {
        return 0;
    }
    DWRITE_TEXT_METRICS metrics{};
    if (FAILED(layout->GetMetrics(&metrics)) ||
        !std::isfinite(metrics.widthIncludingTrailingWhitespace)) {
        return 0;
    }
    return static_cast<int>(std::clamp<long>(
        std::lround(std::ceil(std::max(
            0.0F, metrics.widthIncludingTrailingWhitespace))),
        0L,
        static_cast<long>(std::numeric_limits<int>::max())));
}
IDWriteTextFormat* GpuSceneResources::find_text_format(
    float pixel_size,
    GpuTextAlignment alignment,
    bool semibold) noexcept {
    const auto quantized = quantize_size(pixel_size);
    const auto found = std::find_if(
        text_formats_.begin(),
        text_formats_.end(),
        [quantized, alignment, semibold](
            const TextFormatEntry& entry) {
            return entry.quantized_size == quantized &&
                   entry.alignment == alignment &&
                   entry.semibold == semibold &&
                   entry.format;
        });
    return found == text_formats_.end()
               ? nullptr
               : found->format.Get();
}

bool GpuSceneResources::set_color(
    D2D1_COLOR_F color) noexcept {
    if (!solid_brush_) {
        return false;
    }
    color.r = std::clamp(color.r, 0.0F, 1.0F);
    color.g = std::clamp(color.g, 0.0F, 1.0F);
    color.b = std::clamp(color.b, 0.0F, 1.0F);
    color.a = std::clamp(color.a, 0.0F, 1.0F);
    solid_brush_->SetColor(color);
    return true;
}

bool GpuSceneResources::fill_rectangle(
    const D2D1_RECT_F& bounds,
    D2D1_COLOR_F color) noexcept {
    if (!target_ || !valid_rect(bounds) || !set_color(color)) {
        return false;
    }
    target_->FillRectangle(bounds, solid_brush_.Get());
    ++statistics_.primitive_draws;
    return true;
}

bool GpuSceneResources::fill_rounded_rectangle(
    const D2D1_RECT_F& bounds,
    float radius,
    D2D1_COLOR_F color) noexcept {
    if (!target_ || !valid_rect(bounds) ||
        !std::isfinite(radius) || !set_color(color)) {
        return false;
    }
    const float bounded_radius = std::clamp(
        radius,
        0.0F,
        std::min(
            bounds.right - bounds.left,
            bounds.bottom - bounds.top) *
            0.5F);
    target_->FillRoundedRectangle(
        D2D1::RoundedRect(
            bounds, bounded_radius, bounded_radius),
        solid_brush_.Get());
    ++statistics_.primitive_draws;
    return true;
}

bool GpuSceneResources::draw_rounded_rectangle(
    const D2D1_RECT_F& bounds,
    float radius,
    D2D1_COLOR_F color,
    float stroke_width) noexcept {
    if (!target_ || !valid_rect(bounds) ||
        !std::isfinite(radius) ||
        !std::isfinite(stroke_width) ||
        stroke_width <= 0.0F || !set_color(color)) {
        return false;
    }
    const float bounded_radius = std::clamp(
        radius,
        0.0F,
        std::min(
            bounds.right - bounds.left,
            bounds.bottom - bounds.top) *
            0.5F);
    target_->DrawRoundedRectangle(
        D2D1::RoundedRect(
            bounds, bounded_radius, bounded_radius),
        solid_brush_.Get(),
        stroke_width);
    ++statistics_.primitive_draws;
    return true;
}

bool GpuSceneResources::draw_line(
    D2D1_POINT_2F start,
    D2D1_POINT_2F end,
    D2D1_COLOR_F color,
    float stroke_width) noexcept {
    if (!target_ || !std::isfinite(start.x) ||
        !std::isfinite(start.y) || !std::isfinite(end.x) ||
        !std::isfinite(end.y) ||
        !std::isfinite(stroke_width) ||
        stroke_width <= 0.0F || !set_color(color)) {
        return false;
    }
    target_->DrawLine(
        start, end, solid_brush_.Get(), stroke_width);
    ++statistics_.primitive_draws;
    return true;
}

bool GpuSceneResources::draw_ellipse(
    const D2D1_ELLIPSE& ellipse,
    D2D1_COLOR_F color,
    float stroke_width) noexcept {
    if (!target_ || !std::isfinite(ellipse.point.x) ||
        !std::isfinite(ellipse.point.y) ||
        !std::isfinite(ellipse.radiusX) ||
        !std::isfinite(ellipse.radiusY) ||
        ellipse.radiusX <= 0.0F || ellipse.radiusY <= 0.0F ||
        !std::isfinite(stroke_width) ||
        stroke_width <= 0.0F || !set_color(color)) {
        return false;
    }
    target_->DrawEllipse(
        ellipse, solid_brush_.Get(), stroke_width);
    ++statistics_.primitive_draws;
    return true;
}

bool GpuSceneResources::fill_ellipse(
    const D2D1_ELLIPSE& ellipse,
    D2D1_COLOR_F color) noexcept {
    if (!target_ || !std::isfinite(ellipse.point.x) ||
        !std::isfinite(ellipse.point.y) ||
        !std::isfinite(ellipse.radiusX) ||
        !std::isfinite(ellipse.radiusY) ||
        ellipse.radiusX <= 0.0F || ellipse.radiusY <= 0.0F ||
        !set_color(color)) {
        return false;
    }
    target_->FillEllipse(ellipse, solid_brush_.Get());
    ++statistics_.primitive_draws;
    return true;
}

bool GpuSceneResources::draw_text(
    std::wstring_view text,
    const D2D1_RECT_F& bounds,
    float pixel_size,
    GpuTextAlignment alignment,
    D2D1_COLOR_F color,
    bool semibold) noexcept {
    if (!target_ || text.empty() || !valid_rect(bounds) ||
        text.size() >
            static_cast<std::size_t>(
                std::numeric_limits<UINT32>::max()) ||
        !set_color(color)) {
        return text.empty();
    }
    auto* format = find_text_format(
        pixel_size, alignment, semibold);
    if (!format) {
        return false;
    }
    target_->DrawText(
        text.data(),
        static_cast<UINT32>(text.size()),
        format,
        bounds,
        solid_brush_.Get(),
        D2D1_DRAW_TEXT_OPTIONS_CLIP,
        DWRITE_MEASURING_MODE_NATURAL);
    ++statistics_.text_draws;
    return true;
}

} // namespace samuel::fb2kui
