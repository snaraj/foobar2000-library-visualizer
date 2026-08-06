// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#include "gpu_render_bridge.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <utility>

namespace samuel::fb2kui {

namespace {

bool valid_extent(UINT width, UINT height) noexcept {
    return width > 0U && height > 0U &&
           width <= 16384U && height <= 16384U;
}

bool checked_bitmap_bytes(
    UINT width,
    UINT height,
    std::size_t& output) noexcept {
    if (!valid_extent(width, height) ||
        width > std::numeric_limits<std::size_t>::max() / 4U) {
        return false;
    }
    const std::size_t row =
        static_cast<std::size_t>(width) * 4U;
    if (height > std::numeric_limits<std::size_t>::max() / row) {
        return false;
    }
    output = row * static_cast<std::size_t>(height);
    return true;
}

bool valid_rect(const D2D1_RECT_F& value) noexcept {
    return std::isfinite(value.left) &&
           std::isfinite(value.top) &&
           std::isfinite(value.right) &&
           std::isfinite(value.bottom) &&
           value.right > value.left &&
           value.bottom > value.top;
}

bool rect_covers_target(
    const D2D1_RECT_F& value,
    UINT width,
    UINT height) noexcept {
    return value.left <= 0.0F &&
           value.top <= 0.0F &&
           value.right >= static_cast<float>(width) &&
           value.bottom >= static_cast<float>(height);
}

bool normalize_update_rect(
    const D2D1_RECT_U* requested,
    UINT width,
    UINT height,
    D2D1_RECT_U& output) noexcept {
    if (!valid_extent(width, height)) {
        return false;
    }
    if (!requested) {
        output = D2D1::RectU(0U, 0U, width, height);
        return true;
    }
    output.left = std::min(requested->left, width);
    output.top = std::min(requested->top, height);
    output.right = std::min(requested->right, width);
    output.bottom = std::min(requested->bottom, height);
    return output.right > output.left &&
           output.bottom > output.top;
}

} // namespace

GpuRenderBridge::GpuRenderBridge() noexcept {
    // Reserve the complete fixed metadata domain before the first WM_PAINT.
    // Allocation failure is harmless: vector growth retains the existing
    // coherent fallback behavior, while normal panels stay allocation-free
    // as resident/prepared metadata reaches the 512-entry policy ceiling.
    try {
        bitmap_cache_.reserve(kMaxCachedBitmaps);
    } catch (...) {
    }
    try {
        prepared_bitmaps_.reserve(
            GpuFrameWorkingSet::max_bitmap_count);
    } catch (...) {
    }
}

bool GpuFrameWorkingSet::try_include(
    UINT width,
    UINT height) noexcept {
    std::size_t bytes = 0U;
    if (!checked_bitmap_bytes(width, height, bytes) ||
        bitmap_count_ >= max_bitmap_count ||
        bytes > max_bitmap_bytes ||
        bitmap_bytes_ > max_bitmap_bytes - bytes) {
        return false;
    }
    ++bitmap_count_;
    bitmap_bytes_ += bytes;
    return true;
}

GpuRenderBridge::~GpuRenderBridge() {
    discard();
}

bool GpuRenderBridge::initialize(HWND window) noexcept {
    if (!window || !IsWindow(window)) {
        return false;
    }
    if (window_ != window) {
        discard();
        window_ = window;
    }
    return ensure_factory();
}

void GpuRenderBridge::discard() noexcept {
    discard_device_resources();
    factory_.Reset();
    window_ = nullptr;
}

void GpuRenderBridge::discard_device_resources() noexcept {
    if (frame_open_ && target_) {
        if (clip_pushed_) {
            target_->PopAxisAlignedClip();
        }
        (void)target_->EndDraw();
    }
    frame_open_ = false;
    clip_pushed_ = false;
    target_created_for_frame_ = false;
    frame_preparation_ready_ = false;
    prepared_pixel_width_ = 0U;
    prepared_pixel_height_ = 0U;
    prepared_bitmaps_.clear();
    frame_working_set_.reset();
    clear_brush_.Reset();
    clear_media_cache();
    target_.Reset();
    backend_ = GpuRenderBackend::unavailable;
    hardware_retry_after_tick_ = 0U;
    ++target_generation_;
    if (target_generation_ == 0U) {
        target_generation_ = 1U;
    }
}

bool GpuRenderBridge::ensure_factory() noexcept {
    if (factory_) {
        return true;
    }
    D2D1_FACTORY_OPTIONS options{};
#if defined(_DEBUG)
    options.debugLevel = D2D1_DEBUG_LEVEL_WARNING;
#endif
    return SUCCEEDED(D2D1CreateFactory(
        D2D1_FACTORY_TYPE_SINGLE_THREADED,
        __uuidof(ID2D1Factory),
        &options,
        reinterpret_cast<void**>(
            factory_.ReleaseAndGetAddressOf())));
}

bool GpuRenderBridge::create_target_candidate(
    UINT pixel_width,
    UINT pixel_height,
    D2D1_RENDER_TARGET_TYPE type,
    Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget>&
        candidate) noexcept {
    if (!factory_ || !window_ || !IsWindow(window_) ||
        !valid_extent(pixel_width, pixel_height)) {
        return false;
    }
#if defined(SAMUEL_GPU_RENDER_BRIDGE_TESTING)
    if (type == D2D1_RENDER_TARGET_TYPE_HARDWARE) {
        ++hardware_target_attempt_count_;
    }
    if (type == D2D1_RENDER_TARGET_TYPE_HARDWARE &&
        fail_next_hardware_target_creation_) {
        fail_next_hardware_target_creation_ = false;
        return false;
    }
#endif
    const D2D1_RENDER_TARGET_PROPERTIES properties =
        D2D1::RenderTargetProperties(
            type,
            D2D1::PixelFormat(
                DXGI_FORMAT_B8G8R8A8_UNORM,
                D2D1_ALPHA_MODE_IGNORE),
            96.0F,
            96.0F,
            D2D1_RENDER_TARGET_USAGE_NONE,
            D2D1_FEATURE_LEVEL_DEFAULT);
    const D2D1_HWND_RENDER_TARGET_PROPERTIES window_properties =
        D2D1::HwndRenderTargetProperties(
            window_,
            D2D1::SizeU(pixel_width, pixel_height),
            D2D1_PRESENT_OPTIONS_RETAIN_CONTENTS |
                D2D1_PRESENT_OPTIONS_IMMEDIATELY);

    candidate.Reset();
    if (FAILED(factory_->CreateHwndRenderTarget(
            properties,
            window_properties,
            candidate.GetAddressOf()))) {
        return false;
    }
    return candidate != nullptr;
}

bool GpuRenderBridge::create_target(
    UINT pixel_width,
    UINT pixel_height,
    D2D1_RENDER_TARGET_TYPE type,
    GpuRenderBackend backend) noexcept {
    Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> candidate;
    if (!create_target_candidate(
            pixel_width, pixel_height, type, candidate)) {
        return false;
    }
    target_ = std::move(candidate);
    backend_ = backend;
    target_created_for_frame_ = true;
    if (backend == GpuRenderBackend::hardware) {
        hardware_retry_after_tick_ = 0U;
    }
    return true;
}

void GpuRenderBridge::schedule_hardware_retry(
    ULONGLONG now) noexcept {
    constexpr ULONGLONG retry_interval_ms = 5'000U;
    hardware_retry_after_tick_ =
        now > (std::numeric_limits<ULONGLONG>::max)() -
                  retry_interval_ms
            ? (std::numeric_limits<ULONGLONG>::max)()
            : now + retry_interval_ms;
}

bool GpuRenderBridge::try_promote_hardware(
    UINT pixel_width,
    UINT pixel_height) noexcept {
    Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> candidate;
    if (!create_target_candidate(
            pixel_width,
            pixel_height,
            D2D1_RENDER_TARGET_TYPE_HARDWARE,
            candidate)) {
        return false;
    }

    // A target switch starts a new Direct2D resource domain. Release every
    // bitmap/brush/effect owned by the software target before publishing the
    // hardware candidate.
    discard_device_resources();
    target_ = std::move(candidate);
    backend_ = GpuRenderBackend::hardware;
    target_created_for_frame_ = true;
    hardware_retry_after_tick_ = 0U;
    return true;
}

bool GpuRenderBridge::ensure_target(
    UINT pixel_width,
    UINT pixel_height) noexcept {
    if (!valid_extent(pixel_width, pixel_height) ||
        !initialize(window_)) {
        return false;
    }
    const ULONGLONG now = GetTickCount64();
    if (target_ &&
        backend_ == GpuRenderBackend::software_fallback &&
        hardware_retry_after_tick_ != 0U &&
        now >= hardware_retry_after_tick_) {
        if (try_promote_hardware(pixel_width, pixel_height)) {
            return true;
        }
        // A failed probe must leave the coherent software target and all of
        // its target-owned resources intact.
        schedule_hardware_retry(now);
    }
    if (target_) {
        const D2D1_SIZE_U current = target_->GetPixelSize();
        if (current.width == pixel_width &&
            current.height == pixel_height) {
            return true;
        }
        const HRESULT resized =
            target_->Resize(D2D1::SizeU(pixel_width, pixel_height));
        if (SUCCEEDED(resized)) {
            target_created_for_frame_ = true;
            return true;
        }
        discard_device_resources();
        target_created_for_frame_ = false;
    }
    if (create_target(
            pixel_width,
            pixel_height,
            D2D1_RENDER_TARGET_TYPE_HARDWARE,
            GpuRenderBackend::hardware)) {
        return true;
    }
    schedule_hardware_retry(now);
    return create_target(
        pixel_width,
        pixel_height,
        D2D1_RENDER_TARGET_TYPE_SOFTWARE,
        GpuRenderBackend::software_fallback);
}

bool GpuRenderBridge::ensure_clear_brush(
    D2D1_COLOR_F color) noexcept {
    if (!target_) {
        return false;
    }
    if (clear_brush_) {
        clear_brush_->SetColor(color);
        return true;
    }
    return SUCCEEDED(target_->CreateSolidColorBrush(
        color, clear_brush_.GetAddressOf()));
}

bool GpuRenderBridge::prepare_frame_resources(
    UINT pixel_width,
    UINT pixel_height) noexcept {
    if (frame_open_) {
        return false;
    }
    frame_preparation_ready_ = false;
    prepared_pixel_width_ = 0U;
    prepared_pixel_height_ = 0U;
    prepared_bitmaps_.clear();
    frame_working_set_.reset();
    if (!ensure_target(pixel_width, pixel_height)) {
        return false;
    }
    prepared_pixel_width_ = pixel_width;
    prepared_pixel_height_ = pixel_height;
    frame_preparation_ready_ = true;
    return true;
}

bool GpuRenderBridge::prepared_frame_requires_full_redraw(
    const D2D1_RECT_F* dirty_pixels) const noexcept {
    return frame_preparation_ready_ && target_ &&
           target_created_for_frame_ && dirty_pixels &&
           valid_rect(*dirty_pixels) &&
           !rect_covers_target(
               *dirty_pixels,
               prepared_pixel_width_,
               prepared_pixel_height_);
}

bool GpuRenderBridge::prepare_bitmap(
    const Gdiplus::Bitmap* source,
    std::uint64_t content_revision,
    const D2D1_RECT_U* changed_pixels) noexcept {
    if (frame_open_ || !frame_preparation_ready_ ||
        !target_ || !source) {
        return false;
    }
    for (const auto& prepared : prepared_bitmaps_) {
#if defined(SAMUEL_GPU_RENDER_BRIDGE_TESTING)
        ++lookup_statistics_.prepared_admission_probes;
#endif
        if (prepared.identity != source) {
            continue;
        }
        return prepared.content_revision == content_revision &&
               prepared_bitmap_for(
                   source, content_revision) != nullptr;
    }

    auto* mutable_source =
        const_cast<Gdiplus::Bitmap*>(source);
    if (mutable_source->GetLastStatus() != Gdiplus::Ok) {
        return false;
    }
    GpuFrameWorkingSet next_working_set = frame_working_set_;
    if (!next_working_set.try_include(
            mutable_source->GetWidth(),
            mutable_source->GetHeight())) {
        return false;
    }
    if (!bitmap_for(
            source, content_revision, changed_pixels)) {
        return false;
    }
    try {
        prepared_bitmaps_.push_back(
            PreparedBitmap{source, content_revision});
    } catch (...) {
        return false;
    }
    frame_working_set_ = next_working_set;
    return true;
}

bool GpuRenderBridge::begin_frame(
    UINT pixel_width,
    UINT pixel_height,
    D2D1_COLOR_F clear_color,
    const D2D1_RECT_F* dirty_pixels) noexcept {
    if (frame_open_ || !frame_preparation_ready_ || !target_ ||
        prepared_pixel_width_ != pixel_width ||
        prepared_pixel_height_ != pixel_height) {
        return false;
    }

    const bool use_partial =
        !target_created_for_frame_ &&
        dirty_pixels &&
        valid_rect(*dirty_pixels) &&
        !rect_covers_target(
            *dirty_pixels, pixel_width, pixel_height);
    if (use_partial && !ensure_clear_brush(clear_color)) {
        frame_preparation_ready_ = false;
        prepared_bitmaps_.clear();
        frame_working_set_.reset();
        return false;
    }

    target_->BeginDraw();
    target_->SetTransform(D2D1::Matrix3x2F::Identity());
    frame_open_ = true;
    clip_pushed_ = false;
    if (!use_partial) {
        target_->Clear(clear_color);
        return true;
    }
    target_->PushAxisAlignedClip(
        *dirty_pixels,
        D2D1_ANTIALIAS_MODE_ALIASED);
    clip_pushed_ = true;
    target_->FillRectangle(*dirty_pixels, clear_brush_.Get());
    return true;
}

bool GpuRenderBridge::end_frame(
    bool logical_frame_complete) noexcept {
    if (!frame_open_ || !target_) {
        return false;
    }
    if (clip_pushed_) {
        target_->PopAxisAlignedClip();
    }
    clip_pushed_ = false;
    const HRESULT result = target_->EndDraw();
    frame_open_ = false;
    frame_preparation_ready_ = false;
    prepared_pixel_width_ = 0U;
    prepared_pixel_height_ = 0U;
    prepared_bitmaps_.clear();
    frame_working_set_.reset();
    target_created_for_frame_ = false;
    if (!logical_frame_complete || FAILED(result)) {
        discard_device_resources();
        return false;
    }
    return SUCCEEDED(result);
}

void GpuRenderBridge::clear_media_cache() noexcept {
    bitmap_cache_.clear();
    cached_bitmap_bytes_ = 0U;
    cache_clock_ = 0U;
}

void GpuRenderBridge::discard_bitmap(
    const Gdiplus::Bitmap* source) noexcept {
    if (!source) {
        return;
    }
    for (auto iterator = bitmap_cache_.begin();
         iterator != bitmap_cache_.end();) {
        if (iterator->identity != source) {
            ++iterator;
            continue;
        }
        cached_bitmap_bytes_ -=
            std::min(cached_bitmap_bytes_, iterator->bytes);
        iterator = bitmap_cache_.erase(iterator);
    }
}

void GpuRenderBridge::evict_cache_for(
    std::size_t incoming_bytes) noexcept {
    while (!bitmap_cache_.empty() &&
           (bitmap_cache_.size() >= kMaxCachedBitmaps ||
            incoming_bytes > kMaxCachedBitmapBytes ||
            cached_bitmap_bytes_ >
                kMaxCachedBitmapBytes - incoming_bytes)) {
        const auto oldest = std::min_element(
            bitmap_cache_.begin(),
            bitmap_cache_.end(),
            [](const CachedBitmap& left, const CachedBitmap& right) {
                return left.last_use < right.last_use;
            });
        if (oldest == bitmap_cache_.end()) {
            break;
        }
        cached_bitmap_bytes_ -=
            std::min(cached_bitmap_bytes_, oldest->bytes);
        bitmap_cache_.erase(oldest);
    }
}

bool GpuRenderBridge::update_cached_bitmap(
    CachedBitmap& entry,
    Gdiplus::Bitmap* source,
    const D2D1_RECT_U* changed_pixels) noexcept {
    if (!source || !entry.bitmap) {
        return false;
    }
    D2D1_RECT_U update{};
    if (!normalize_update_rect(
            changed_pixels, entry.width, entry.height, update)) {
        return false;
    }
    const UINT update_width = update.right - update.left;
    const UINT update_height = update.bottom - update.top;
    std::size_t update_bytes = 0U;
    if (!checked_bitmap_bytes(
            update_width, update_height, update_bytes)) {
        return false;
    }

    Gdiplus::Rect lock_rect(
        static_cast<INT>(update.left),
        static_cast<INT>(update.top),
        static_cast<INT>(update_width),
        static_cast<INT>(update_height));
    Gdiplus::BitmapData data{};
    if (source->LockBits(
            &lock_rect,
            Gdiplus::ImageLockModeRead,
            PixelFormat32bppPARGB,
            &data) != Gdiplus::Ok ||
        !data.Scan0 || data.Stride == 0) {
        return false;
    }

    const void* pixels = data.Scan0;
    UINT pitch = static_cast<UINT>(
        data.Stride < 0 ? -data.Stride : data.Stride);
    if (data.Stride < 0) {
        try {
            upload_scratch_.resize(update_bytes);
        } catch (...) {
            source->UnlockBits(&data);
            return false;
        }
        const auto* first =
            static_cast<const BYTE*>(data.Scan0);
        const std::size_t row_bytes =
            static_cast<std::size_t>(update_width) * 4U;
        for (UINT row = 0U; row < update_height; ++row) {
            const auto* source_row =
                first +
                static_cast<std::ptrdiff_t>(row) *
                    static_cast<std::ptrdiff_t>(data.Stride);
            std::memcpy(
                upload_scratch_.data() +
                    static_cast<std::size_t>(row) * row_bytes,
                source_row,
                row_bytes);
        }
        pixels = upload_scratch_.data();
        pitch = static_cast<UINT>(row_bytes);
    }

    HRESULT copied = S_OK;
#if defined(SAMUEL_GPU_RENDER_BRIDGE_TESTING)
    if (fail_next_bitmap_upload_) {
        fail_next_bitmap_upload_ = false;
        copied = E_FAIL;
    } else
#endif
    {
        copied = entry.bitmap->CopyFromMemory(
            &update, pixels, pitch);
    }
    source->UnlockBits(&data);
    if (FAILED(copied)) {
        discard_device_resources();
        return false;
    }
    ++upload_statistics_.bitmap_updates;
    upload_statistics_.uploaded_bytes +=
        static_cast<std::uint64_t>(update_bytes);
    return true;
}

ID2D1Bitmap* GpuRenderBridge::bitmap_for(
    const Gdiplus::Bitmap* source,
    std::uint64_t content_revision,
    const D2D1_RECT_U* changed_pixels) noexcept {
    if (!source || !target_) {
        return nullptr;
    }
    auto* mutable_source =
        const_cast<Gdiplus::Bitmap*>(source);
    if (mutable_source->GetLastStatus() != Gdiplus::Ok) {
        return nullptr;
    }
    const UINT width = mutable_source->GetWidth();
    const UINT height = mutable_source->GetHeight();
    std::size_t bytes = 0U;
    if (!checked_bitmap_bytes(width, height, bytes) ||
        bytes > kMaxCachedBitmapBytes) {
        return nullptr;
    }

    ++cache_clock_;
    if (cache_clock_ == 0U) {
        cache_clock_ = 1U;
        for (auto& entry : bitmap_cache_) {
            entry.last_use = 0U;
        }
    }

    for (auto iterator = bitmap_cache_.begin();
         iterator != bitmap_cache_.end();) {
#if defined(SAMUEL_GPU_RENDER_BRIDGE_TESTING)
        ++lookup_statistics_.resident_admission_probes;
#endif
        if (iterator->identity != source) {
            ++iterator;
            continue;
        }
        if (iterator->width != width ||
            iterator->height != height ||
            !iterator->bitmap) {
            cached_bitmap_bytes_ -=
                std::min(cached_bitmap_bytes_, iterator->bytes);
            iterator = bitmap_cache_.erase(iterator);
            continue;
        }
        iterator->last_use = cache_clock_;
        if (iterator->content_revision == content_revision) {
            ++upload_statistics_.cache_hits;
            return iterator->bitmap.Get();
        }
        if (update_cached_bitmap(
                *iterator, mutable_source, changed_pixels)) {
            iterator->content_revision = content_revision;
            return iterator->bitmap.Get();
        }
        if (!target_) {
            return nullptr;
        }
        cached_bitmap_bytes_ -=
            std::min(cached_bitmap_bytes_, iterator->bytes);
        iterator = bitmap_cache_.erase(iterator);
    }

    Gdiplus::Rect lock_rect(
        0,
        0,
        static_cast<INT>(width),
        static_cast<INT>(height));
    Gdiplus::BitmapData data{};
    if (mutable_source->LockBits(
            &lock_rect,
            Gdiplus::ImageLockModeRead,
            PixelFormat32bppPARGB,
            &data) != Gdiplus::Ok ||
        !data.Scan0 || data.Stride == 0) {
        return nullptr;
    }

    const void* pixels = data.Scan0;
    UINT pitch = static_cast<UINT>(
        data.Stride < 0 ? -data.Stride : data.Stride);
    if (data.Stride < 0) {
        try {
            upload_scratch_.resize(bytes);
        } catch (...) {
            mutable_source->UnlockBits(&data);
            return nullptr;
        }
        const auto* first =
            static_cast<const BYTE*>(data.Scan0);
        const std::size_t row_bytes =
            static_cast<std::size_t>(width) * 4U;
        for (UINT row = 0U; row < height; ++row) {
            const auto* source_row =
                first +
                static_cast<std::ptrdiff_t>(row) *
                    static_cast<std::ptrdiff_t>(data.Stride);
            std::memcpy(
                upload_scratch_.data() +
                    static_cast<std::size_t>(row) * row_bytes,
                source_row,
                row_bytes);
        }
        pixels = upload_scratch_.data();
        pitch = static_cast<UINT>(row_bytes);
    }

    Microsoft::WRL::ComPtr<ID2D1Bitmap> bitmap;
    HRESULT created = S_OK;
#if defined(SAMUEL_GPU_RENDER_BRIDGE_TESTING)
    if (fail_next_bitmap_creation_) {
        fail_next_bitmap_creation_ = false;
        created = E_FAIL;
    } else
#endif
    {
        created = target_->CreateBitmap(
            D2D1::SizeU(width, height),
            pixels,
            pitch,
            D2D1::BitmapProperties(
                D2D1::PixelFormat(
                    DXGI_FORMAT_B8G8R8A8_UNORM,
                    D2D1_ALPHA_MODE_PREMULTIPLIED),
                96.0F,
                96.0F),
            bitmap.GetAddressOf());
    }
    mutable_source->UnlockBits(&data);
    if (FAILED(created) || !bitmap) {
        discard_device_resources();
        return nullptr;
    }

    evict_cache_for(bytes);
    try {
        bitmap_cache_.push_back(
            CachedBitmap{
                source,
                content_revision,
                width,
                height,
                bytes,
                cache_clock_,
                std::move(bitmap)});
    } catch (...) {
        return nullptr;
    }
    cached_bitmap_bytes_ += bytes;
    ++upload_statistics_.bitmap_creates;
    upload_statistics_.uploaded_bytes +=
        static_cast<std::uint64_t>(bytes);
    return bitmap_cache_.back().bitmap.Get();
}

ID2D1Bitmap* GpuRenderBridge::prepared_bitmap_for(
    const Gdiplus::Bitmap* source,
    std::uint64_t content_revision) noexcept {
    auto prepared = prepared_bitmaps_.begin();
    for (; prepared != prepared_bitmaps_.end(); ++prepared) {
#if defined(SAMUEL_GPU_RENDER_BRIDGE_TESTING)
        ++lookup_statistics_.prepared_resolve_probes;
#endif
        if (prepared->identity == source &&
            prepared->content_revision == content_revision) {
            break;
        }
    }
    if (prepared == prepared_bitmaps_.end()) {
        return nullptr;
    }
    auto cached = bitmap_cache_.begin();
    for (; cached != bitmap_cache_.end(); ++cached) {
#if defined(SAMUEL_GPU_RENDER_BRIDGE_TESTING)
        ++lookup_statistics_.resident_resolve_probes;
#endif
        if (cached->identity == source &&
            cached->content_revision == content_revision &&
            cached->bitmap) {
            break;
        }
    }
    return cached == bitmap_cache_.end()
               ? nullptr
               : cached->bitmap.Get();
}

bool GpuRenderBridge::draw_bitmap(
    const Gdiplus::Bitmap* source,
    std::uint64_t content_revision,
    const D2D1_RECT_F& destination,
    float opacity,
    D2D1_BITMAP_INTERPOLATION_MODE interpolation) noexcept {
    if (!source) {
        return false;
    }
    auto* mutable_source =
        const_cast<Gdiplus::Bitmap*>(source);
    const auto width =
        static_cast<float>(mutable_source->GetWidth());
    const auto height =
        static_cast<float>(mutable_source->GetHeight());
    return draw_bitmap_region(
        source,
        content_revision,
        D2D1::RectF(0.0F, 0.0F, width, height),
        destination,
        nullptr,
        opacity,
        interpolation);
}

bool GpuRenderBridge::draw_bitmap_region(
    const Gdiplus::Bitmap* source,
    std::uint64_t content_revision,
    const D2D1_RECT_F& source_pixels,
    const D2D1_RECT_F& destination,
    const D2D1_RECT_U* changed_pixels,
    float opacity,
    D2D1_BITMAP_INTERPOLATION_MODE interpolation) noexcept {
    if (!frame_open_ || !target_ || !source ||
        !valid_rect(source_pixels) ||
        !valid_rect(destination)) {
        return false;
    }
    (void)changed_pixels;
    ID2D1Bitmap* bitmap =
        prepared_bitmap_for(source, content_revision);
    if (!bitmap) {
        return false;
    }
    const D2D1_SIZE_U size = bitmap->GetPixelSize();
    D2D1_RECT_F bounded_source = source_pixels;
    bounded_source.left = std::clamp(
        bounded_source.left, 0.0F, static_cast<float>(size.width));
    bounded_source.top = std::clamp(
        bounded_source.top, 0.0F, static_cast<float>(size.height));
    bounded_source.right = std::clamp(
        bounded_source.right, 0.0F, static_cast<float>(size.width));
    bounded_source.bottom = std::clamp(
        bounded_source.bottom, 0.0F, static_cast<float>(size.height));
    if (!valid_rect(bounded_source)) {
        return false;
    }
    target_->DrawBitmap(
        bitmap,
        destination,
        std::clamp(opacity, 0.0F, 1.0F),
        interpolation,
        bounded_source);
    return true;
}

bool GpuRenderBridge::draw_bitmap_aspect_fill(
    const Gdiplus::Bitmap* source,
    std::uint64_t content_revision,
    const D2D1_RECT_F& bounds,
    float opacity,
    D2D1_BITMAP_INTERPOLATION_MODE interpolation) noexcept {
    if (!frame_open_ || !target_ || !source ||
        !valid_rect(bounds)) {
        return false;
    }
    ID2D1Bitmap* bitmap =
        prepared_bitmap_for(source, content_revision);
    if (!bitmap) {
        return false;
    }
    const D2D1_SIZE_U source_size = bitmap->GetPixelSize();
    if (!valid_extent(source_size.width, source_size.height)) {
        return false;
    }
    const float target_width = bounds.right - bounds.left;
    const float target_height = bounds.bottom - bounds.top;
    const float source_width =
        static_cast<float>(source_size.width);
    const float source_height =
        static_cast<float>(source_size.height);
    const float target_aspect = target_width / target_height;
    const float source_aspect = source_width / source_height;

    D2D1_RECT_F source_rect =
        D2D1::RectF(0.0F, 0.0F, source_width, source_height);
    if (source_aspect > target_aspect) {
        const float crop_width = source_height * target_aspect;
        const float crop_left =
            (source_width - crop_width) * 0.5F;
        source_rect.left = crop_left;
        source_rect.right = crop_left + crop_width;
    } else {
        const float crop_height = source_width / target_aspect;
        const float crop_top =
            (source_height - crop_height) * 0.5F;
        source_rect.top = crop_top;
        source_rect.bottom = crop_top + crop_height;
    }
    target_->DrawBitmap(
        bitmap,
        bounds,
        std::clamp(opacity, 0.0F, 1.0F),
        interpolation,
        source_rect);
    return true;
}

const wchar_t* GpuRenderBridge::backend_name() const noexcept {
    switch (backend_) {
    case GpuRenderBackend::hardware:
        return L"hardware";
    case GpuRenderBackend::software_fallback:
        return L"software-fallback";
    case GpuRenderBackend::unavailable:
    default:
        return L"unavailable";
    }
}

} // namespace samuel::fb2kui
