// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include "background_media_types.h"
#include "../shared/media_file_io.h"

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

#include <chrono>
#include <memory>
#include <string>
#include <vector>

namespace samuel::library_visualizer {

// Opens a regular local file with the wide Win32 API and reads a bounded
// signature prefix. Known signatures are authoritative. Unknown bytes are
// offered first to a bounded WIC capability probe and then to Media
// Foundation, allowing installed Windows codecs without trusting suffixes.
// Spaces and non-ASCII characters are preserved.
BackgroundMediaType probe_background_media_file(
    const std::wstring& path) noexcept;
// Internal authoritative overload. Raster callers may retain the exact bytes
// used for signature/WIC classification and decode them without reopening.
BackgroundMediaType probe_background_media_file(
    const StableMediaFileRef& file,
    std::vector<BYTE>* retained_raster_bytes = nullptr) noexcept;

// Owns one bounded, fully decoded still image. Loading is transactional:
// malformed/oversized input leaves the object empty.
class StillImageBackground {
public:
    bool load(const std::wstring& path);
    bool load_memory(const void* bytes, std::size_t byte_count);
    void clear() noexcept;
    bool valid() const noexcept;
    const Gdiplus::Bitmap* current_bitmap() const noexcept;
    void draw(
        Gdiplus::Graphics& graphics,
        const Gdiplus::RectF& bounds) const;

private:
    std::unique_ptr<Gdiplus::Bitmap> bitmap_;
};

// Owns a bounded raster sequence. APNG is parsed and composited explicitly
// before each reconstructed frame is decoded by WIC; static PNG/WebP is a
// one-frame sequence; animated WebP advances using WIC's exposed frames and
// ANMF timing.
class AnimatedWicBackground {
public:
    bool load(const std::wstring& path);
    bool load_memory(const void* bytes, std::size_t byte_count);
    void clear() noexcept;

    bool valid() const noexcept;
    UINT frame_count() const noexcept;
    UINT current_frame() const noexcept;
    UINT frame_delay_ms(UINT frame) const noexcept;
    UINT current_delay_ms() const noexcept;
    bool advance_by(UINT frame_count) noexcept;
    bool advance() noexcept { return advance_by(1U); }
    const Gdiplus::Bitmap* current_bitmap() const noexcept;
    void draw(
        Gdiplus::Graphics& graphics,
        const Gdiplus::RectF& bounds) const;

private:
    std::vector<std::unique_ptr<Gdiplus::Bitmap>> frames_;
    std::vector<UINT> delays_ms_;
    UINT current_frame_ = 0;
};

struct VideoFramePoolDiagnostics {
    std::uint64_t slot_allocations = 0U;
    std::uint64_t slot_reuses = 0U;
    std::uint64_t buffer_allocations = 0U;
    std::uint64_t buffer_reuses = 0U;
    std::uint64_t bitmap_allocations = 0U;
    std::uint64_t bitmap_reuses = 0U;
    std::uint64_t exhaustion_drops = 0U;
    std::uint32_t live_slots = 0U;
    std::uint32_t live_high_water = 0U;
};

#if defined(SAMUEL_MEDIA_FIXTURE_TEST)
struct VideoFramePoolSelfTestResult {
    bool passed = false;
    bool dynamic_resolution_reused = false;
    bool exhaustion_dropped = false;
    bool allocation_failure_recovered = false;
    VideoFramePoolDiagnostics diagnostics;
};
#endif

class LoopingVideoBackground {
public:
    LoopingVideoBackground() = default;
    ~LoopingVideoBackground();

    LoopingVideoBackground(const LoopingVideoBackground&) = delete;
    LoopingVideoBackground& operator=(const LoopingVideoBackground&) = delete;

    bool start(
        const std::wstring& path,
        HWND notification_window,
        UINT notification_message);
    bool start(
        StableMediaFileRef file,
        HWND notification_window,
        UINT notification_message);
    void stop() noexcept;
    void set_active(bool active) noexcept;
    bool acknowledge_notification(UINT_PTR token) noexcept;
    // Window-thread fallback used after a failed PostMessage. It commits only
    // this object's current session, so no external stale token is trusted.
    bool consume_current_notification() noexcept;

    bool running() const noexcept;
    bool has_frame() const noexcept;
    bool failed() const noexcept;
    const Gdiplus::Bitmap* current_bitmap() const noexcept;
    std::uint64_t current_bitmap_revision() const noexcept;
    VideoFramePoolDiagnostics frame_pool_diagnostics() const noexcept;
#if defined(SAMUEL_MEDIA_FIXTURE_TEST)
    static bool
    run_pending_admission_deadline_self_test() noexcept;
    static VideoFramePoolSelfTestResult
    run_frame_pool_self_test() noexcept;
#endif
    void draw(
        Gdiplus::Graphics& graphics,
        const Gdiplus::RectF& bounds) const;

private:
    // State is reference-counted independently of the panel. A process-pinned,
    // hard-capped raw MTA session owns hazardous Media Foundation work so a
    // broken codec can neither stall foobar2000 shutdown nor create unbounded
    // replacement threads. stop() only revokes, signals, and returns.
    struct State;
    struct Scheduler;
    struct PublishedVideoFrame;
    class OpenCallback;
    class ReaderCallback;

    static Scheduler& video_scheduler() noexcept;
    static bool ensure_state_retirement_lane() noexcept;
    static DWORD WINAPI state_retirement_thread(void*) noexcept;
    static void retire_state(State* state) noexcept;
    static void expire_pending_sessions(
        std::chrono::steady_clock::time_point now) noexcept;
    static bool launch_worker(
        std::shared_ptr<State> state,
        StableMediaFileRef file) noexcept;
    static bool schedule_worker(
        const std::shared_ptr<State>& state,
        StableMediaFileRef file) noexcept;
    static void cancel_queued_worker(
        const std::shared_ptr<State>& state) noexcept;
    static void worker_finished() noexcept;
    static void worker_main(
        std::shared_ptr<State> state,
        StableMediaFileRef file) noexcept;
    static bool wait_until_active(const std::shared_ptr<State>& state);
    static bool wait_until_frame_time(
        const std::shared_ptr<State>& state,
        std::chrono::steady_clock::time_point due);
    static std::shared_ptr<PublishedVideoFrame> acquire_frame_slot(
        const std::shared_ptr<State>& state,
        UINT width,
        UINT height) noexcept;
    static bool publish_frame(
        const std::shared_ptr<State>& state,
        std::shared_ptr<PublishedVideoFrame> frame,
        UINT width,
        UINT height) noexcept;
    static void post_notification(const std::shared_ptr<State>& state);
    bool commit_latest_frame(
        const std::shared_ptr<State>& state) noexcept;

    std::shared_ptr<State> state_;
    // Committed only by acknowledge_notification() on the window thread.
    // The worker constructs the GDI+ wrapper before publication, so draw()
    // performs neither allocation nor frame upload.
    std::shared_ptr<const PublishedVideoFrame> ui_frame_;
};

} // namespace samuel::library_visualizer
