// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Windows.h>
#include <d2d1.h>
#include <gdiplus.h>
#include <wrl/client.h>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace samuel::fb2kui {

enum class GpuRenderBackend : std::uint8_t {
    unavailable = 0,
    hardware = 1,
    software_fallback = 2,
};

struct GpuUploadStatistics final {
    std::uint64_t bitmap_creates = 0U;
    std::uint64_t bitmap_updates = 0U;
    std::uint64_t cache_hits = 0U;
    std::uint64_t uploaded_bytes = 0U;
};

#if defined(SAMUEL_GPU_RENDER_BRIDGE_TESTING)
struct GpuLookupStatistics final {
    std::uint64_t prepared_admission_probes = 0U;
    std::uint64_t resident_admission_probes = 0U;
    std::uint64_t prepared_resolve_probes = 0U;
    std::uint64_t resident_resolve_probes = 0U;
};
#endif

// Per-frame admission guard for the unique source bitmaps that must remain
// resident together. The cache has the same hard limits, but admitting the
// complete working set before BeginDraw prevents alternating oversized
// resources from evicting one another every frame.
class GpuFrameWorkingSet final {
public:
    static constexpr std::size_t max_bitmap_count = 512U;
    static constexpr std::size_t max_bitmap_bytes =
        256U * 1024U * 1024U;

    bool try_include(UINT width, UINT height) noexcept;
    void reset() noexcept {
        bitmap_count_ = 0U;
        bitmap_bytes_ = 0U;
    }
    std::size_t bitmap_count() const noexcept {
        return bitmap_count_;
    }
    std::size_t bitmap_bytes() const noexcept {
        return bitmap_bytes_;
    }

private:
    std::size_t bitmap_count_ = 0U;
    std::size_t bitmap_bytes_ = 0U;
};

// Hardware-first Direct2D HWND target with a bounded bitmap domain.
//
// Stable CPU-rendered layers keep one identity and increment a content
// revision. A same-size revision change updates the existing ID2D1Bitmap with
// CopyFromMemory (and may restrict the upload to the authoritative dirty
// rectangle). Immutable GIF/WIC frames retain their own identities. Callers
// explicitly discard a retired video-frame identity, so temporal playback
// never grows the cache with obsolete frames. No GetDC/GDI interop occurs.
class GpuRenderBridge final {
public:
    GpuRenderBridge() noexcept;
    ~GpuRenderBridge();

    GpuRenderBridge(const GpuRenderBridge&) = delete;
    GpuRenderBridge& operator=(const GpuRenderBridge&) = delete;
    GpuRenderBridge(GpuRenderBridge&&) = delete;
    GpuRenderBridge& operator=(GpuRenderBridge&&) = delete;

    bool initialize(HWND window) noexcept;
    void discard() noexcept;
    void discard_device_resources() noexcept;

    // Establishes the target-domain resources for one frame. Every source
    // bitmap used by that frame must then be admitted with prepare_bitmap()
    // before begin_frame(). Draw calls never upload or create resources.
    bool prepare_frame_resources(
        UINT pixel_width,
        UINT pixel_height) noexcept;
    // Query after prepare_frame_resources() and before begin_frame(). A
    // partial invalidation cannot preserve pixels when this preparation
    // created, resized, or recreated the HWND target, so the caller must
    // compose one complete coherent scene.
    bool prepared_frame_requires_full_redraw(
        const D2D1_RECT_F* dirty_pixels) const noexcept;
    bool prepare_bitmap(
        const Gdiplus::Bitmap* source,
        std::uint64_t content_revision,
        const D2D1_RECT_U* changed_pixels = nullptr) noexcept;

    // When dirty_pixels is supplied, the existing target is cleared and
    // composed only inside that region. A newly created/recreated target
    // ignores the partial region and renders one complete coherent frame.
    bool begin_frame(
        UINT pixel_width,
        UINT pixel_height,
        D2D1_COLOR_F clear_color,
        const D2D1_RECT_F* dirty_pixels = nullptr) noexcept;
    ID2D1RenderTarget* target() const noexcept {
        return target_.Get();
    }
    // logical_frame_complete describes the complete application scene, not
    // merely Direct2D's EndDraw result. A rejected logical frame drops the
    // target domain so it can never become the retained incumbent.
    bool end_frame(bool logical_frame_complete = true) noexcept;

    bool draw_bitmap(
        const Gdiplus::Bitmap* source,
        std::uint64_t content_revision,
        const D2D1_RECT_F& destination,
        float opacity = 1.0F,
        D2D1_BITMAP_INTERPOLATION_MODE interpolation =
            D2D1_BITMAP_INTERPOLATION_MODE_LINEAR) noexcept;

    // Draws a bounded source sub-rectangle. changed_pixels describes the
    // portion of a mutable same-size source changed since the prior revision;
    // it is ignored when the bitmap must be created from scratch.
    bool draw_bitmap_region(
        const Gdiplus::Bitmap* source,
        std::uint64_t content_revision,
        const D2D1_RECT_F& source_pixels,
        const D2D1_RECT_F& destination,
        const D2D1_RECT_U* changed_pixels = nullptr,
        float opacity = 1.0F,
        D2D1_BITMAP_INTERPOLATION_MODE interpolation =
            D2D1_BITMAP_INTERPOLATION_MODE_LINEAR) noexcept;

    bool draw_bitmap_aspect_fill(
        const Gdiplus::Bitmap* source,
        std::uint64_t content_revision,
        const D2D1_RECT_F& bounds,
        float opacity = 1.0F,
        D2D1_BITMAP_INTERPOLATION_MODE interpolation =
            D2D1_BITMAP_INTERPOLATION_MODE_LINEAR) noexcept;

    void discard_bitmap(const Gdiplus::Bitmap* source) noexcept;
    void clear_media_cache() noexcept;

    GpuRenderBackend backend() const noexcept {
        return backend_;
    }
    const wchar_t* backend_name() const noexcept;
    std::size_t cached_bitmap_count() const noexcept {
        return bitmap_cache_.size();
    }
    std::size_t cached_bitmap_bytes() const noexcept {
        return cached_bitmap_bytes_;
    }
    std::size_t prepared_bitmap_count() const noexcept {
        return frame_working_set_.bitmap_count();
    }
    std::size_t prepared_bitmap_bytes() const noexcept {
        return frame_working_set_.bitmap_bytes();
    }
    GpuUploadStatistics upload_statistics() const noexcept {
        return upload_statistics_;
    }
    // Changes whenever the complete target-domain resource set is dropped.
    // Consumers use this instead of a raw COM pointer comparison so an HWND
    // target recreated at the same address cannot retain an obsolete brush.
    std::uint64_t target_generation() const noexcept {
        return target_generation_;
    }

#if defined(SAMUEL_GPU_RENDER_BRIDGE_TESTING)
    std::size_t cached_bitmap_capacity_for_test() const noexcept {
        return bitmap_cache_.capacity();
    }
    std::size_t prepared_bitmap_capacity_for_test() const noexcept {
        return prepared_bitmaps_.capacity();
    }
    GpuLookupStatistics lookup_statistics_for_test() const noexcept {
        return lookup_statistics_;
    }
    void reset_lookup_statistics_for_test() noexcept {
        lookup_statistics_ = {};
    }
    void fail_next_hardware_target_creation_for_test() noexcept {
        fail_next_hardware_target_creation_ = true;
    }
    void fail_next_bitmap_creation_for_test() noexcept {
        fail_next_bitmap_creation_ = true;
    }
    void fail_next_bitmap_upload_for_test() noexcept {
        fail_next_bitmap_upload_ = true;
    }
    void force_hardware_retry_due_for_test() noexcept {
        hardware_retry_after_tick_ = GetTickCount64();
    }
    bool has_device_resources_for_test() const noexcept {
        return target_.Get() != nullptr;
    }
    std::uint64_t hardware_target_attempt_count_for_test()
        const noexcept {
        return hardware_target_attempt_count_;
    }
#endif

private:
    struct CachedBitmap {
        const Gdiplus::Bitmap* identity = nullptr;
        std::uint64_t content_revision = 0U;
        UINT width = 0U;
        UINT height = 0U;
        std::size_t bytes = 0U;
        std::uint64_t last_use = 0U;
        Microsoft::WRL::ComPtr<ID2D1Bitmap> bitmap;
    };

    struct PreparedBitmap {
        const Gdiplus::Bitmap* identity = nullptr;
        std::uint64_t content_revision = 0U;
    };

    bool ensure_factory() noexcept;
    bool ensure_target(UINT pixel_width, UINT pixel_height) noexcept;
    bool create_target(
        UINT pixel_width,
        UINT pixel_height,
        D2D1_RENDER_TARGET_TYPE type,
        GpuRenderBackend backend) noexcept;
    bool create_target_candidate(
        UINT pixel_width,
        UINT pixel_height,
        D2D1_RENDER_TARGET_TYPE type,
        Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget>&
            candidate) noexcept;
    bool try_promote_hardware(
        UINT pixel_width,
        UINT pixel_height) noexcept;
    void schedule_hardware_retry(ULONGLONG now) noexcept;
    bool ensure_clear_brush(D2D1_COLOR_F color) noexcept;
    ID2D1Bitmap* bitmap_for(
        const Gdiplus::Bitmap* source,
        std::uint64_t content_revision,
        const D2D1_RECT_U* changed_pixels) noexcept;
    ID2D1Bitmap* prepared_bitmap_for(
        const Gdiplus::Bitmap* source,
        std::uint64_t content_revision) noexcept;
    bool update_cached_bitmap(
        CachedBitmap& entry,
        Gdiplus::Bitmap* source,
        const D2D1_RECT_U* changed_pixels) noexcept;
    void evict_cache_for(std::size_t incoming_bytes) noexcept;

    static constexpr std::size_t kMaxCachedBitmaps =
        GpuFrameWorkingSet::max_bitmap_count;
    static constexpr std::size_t kMaxCachedBitmapBytes =
        GpuFrameWorkingSet::max_bitmap_bytes;

    HWND window_ = nullptr;
    Microsoft::WRL::ComPtr<ID2D1Factory> factory_;
    Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> target_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> clear_brush_;
    std::vector<CachedBitmap> bitmap_cache_;
    std::vector<PreparedBitmap> prepared_bitmaps_;
    std::vector<BYTE> upload_scratch_;
    GpuFrameWorkingSet frame_working_set_;
    std::size_t cached_bitmap_bytes_ = 0U;
    std::uint64_t cache_clock_ = 0U;
    std::uint64_t target_generation_ = 1U;
    GpuUploadStatistics upload_statistics_{};
    GpuRenderBackend backend_ = GpuRenderBackend::unavailable;
    ULONGLONG hardware_retry_after_tick_ = 0U;
    bool frame_open_ = false;
    bool clip_pushed_ = false;
    bool target_created_for_frame_ = false;
    bool frame_preparation_ready_ = false;
    UINT prepared_pixel_width_ = 0U;
    UINT prepared_pixel_height_ = 0U;
#if defined(SAMUEL_GPU_RENDER_BRIDGE_TESTING)
    bool fail_next_hardware_target_creation_ = false;
    GpuLookupStatistics lookup_statistics_{};
    bool fail_next_bitmap_creation_ = false;
    bool fail_next_bitmap_upload_ = false;
    std::uint64_t hardware_target_attempt_count_ = 0U;
#endif
};

} // namespace samuel::fb2kui
