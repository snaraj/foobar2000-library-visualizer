// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#include <Windows.h>
#include <objidl.h>
#include <gdiplus.h>

#include "background_media.h"
#include "background_raster_cache.h"
#include "animated_gif.h"
#include "media_file_io.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

using samuel::library_visualizer::AnimatedGif;
using samuel::library_visualizer::AnimatedWicBackground;
using samuel::library_visualizer::BackgroundRasterCache;
using samuel::library_visualizer::LoopingVideoBackground;
using samuel::library_visualizer::StillImageBackground;

namespace {

constexpr UINT k_frame_message = WM_APP + 0x51A;
constexpr UINT k_cache_frame_message = WM_APP + 0x51B;
constexpr ULONGLONG k_probe_duration_ms = 10200;
constexpr ULONGLONG k_max_video_stop_ms = 100;
constexpr LONGLONG k_completed_loop_min_timestamp = 28000000;

struct SampleObservation {
    ULONGLONG wall_ms = 0;
    LONGLONG media_timestamp = 0;
    std::uint64_t content_hash = 0;
};

struct EpochSummary {
    std::size_t sample_count = 0;
    LONGLONG first_timestamp = 0;
    LONGLONG last_timestamp = 0;
    LONGLONG maximum_timestamp = 0;
    std::uint64_t first_hash = 0;
    std::unordered_set<std::uint64_t> unique_hashes;
};

std::mutex g_observation_mutex;
std::vector<SampleObservation> g_observations;
ULONGLONG g_probe_start_ms = 0;
LoopingVideoBackground* g_video = nullptr;
BackgroundRasterCache* g_cache = nullptr;
std::size_t g_notifications = 0;
std::size_t g_cache_notifications = 0;
std::atomic<bool> g_fail_next_retirement_wake{false};
std::atomic<std::uint32_t> g_state_retirements{0U};
std::atomic<DWORD> g_retirement_thread_id{0U};
struct RetirementObservation {
    std::uint64_t state_id = 0U;
    DWORD thread_id = 0U;
};
std::mutex g_retirement_mutex;
std::vector<RetirementObservation> g_retirement_observations;
std::uint64_t g_last_video_revision = 0U;
std::size_t g_video_revision_changes = 0U;
bool g_video_revisions_ordered = true;
bool g_recycled_pointer_has_new_revision = false;
std::unordered_map<
    const Gdiplus::Bitmap*,
    std::uint64_t> g_pointer_revisions;

std::uint64_t hash_frame(
    const BYTE* bytes,
    std::size_t byte_count) noexcept {
    constexpr std::uint64_t offset_basis = 14695981039346656037ULL;
    constexpr std::uint64_t prime = 1099511628211ULL;
    std::uint64_t hash = offset_basis;
    for (std::size_t index = 0; index < byte_count; ++index) {
        hash ^= bytes[index];
        hash *= prime;
    }
    return hash;
}

LRESULT CALLBACK probe_window_proc(
    HWND window,
    UINT message,
    WPARAM wparam,
    LPARAM lparam) {
    if (message == k_cache_frame_message && g_cache) {
        if (g_cache->acknowledge_notification(
                static_cast<UINT_PTR>(wparam))) {
            ++g_cache_notifications;
        }
        return 0;
    }
    if (message == k_frame_message && g_video) {
        if (g_video->acknowledge_notification(
                static_cast<UINT_PTR>(wparam))) {
            ++g_notifications;
            const auto revision =
                g_video->current_bitmap_revision();
            const auto* bitmap = g_video->current_bitmap();
            if (revision == 0U ||
                (g_last_video_revision != 0U &&
                 revision < g_last_video_revision)) {
                g_video_revisions_ordered = false;
            } else if (revision > g_last_video_revision) {
                g_last_video_revision = revision;
                ++g_video_revision_changes;
            }
            if (bitmap) {
                const auto found =
                    g_pointer_revisions.find(bitmap);
                if (found != g_pointer_revisions.end()) {
                    if (revision > found->second) {
                        g_recycled_pointer_has_new_revision = true;
                        found->second = revision;
                    } else {
                        g_video_revisions_ordered = false;
                    }
                } else {
                    g_pointer_revisions.emplace(bitmap, revision);
                }
            }
        }
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

std::vector<EpochSummary> summarize_epochs(
    const std::vector<SampleObservation>& samples) {
    std::vector<EpochSummary> epochs;
    for (const auto& sample : samples) {
        if (epochs.empty() ||
            sample.media_timestamp <
                epochs.back().last_timestamp) {
            epochs.emplace_back();
            epochs.back().first_timestamp =
                sample.media_timestamp;
            epochs.back().first_hash = sample.content_hash;
        }
        auto& epoch = epochs.back();
        ++epoch.sample_count;
        epoch.last_timestamp = sample.media_timestamp;
        epoch.maximum_timestamp =
            std::max(
                epoch.maximum_timestamp,
                sample.media_timestamp);
        epoch.unique_hashes.insert(sample.content_hash);
    }
    return epochs;
}

} // namespace

namespace samuel::library_visualizer {

void observe_video_fixture_sample(
    LONGLONG timestamp,
    const BYTE* bytes,
    std::size_t byte_count) {
    if (!bytes || byte_count == 0) {
        return;
    }
    SampleObservation observation;
    observation.wall_ms =
        GetTickCount64() - g_probe_start_ms;
    observation.media_timestamp = timestamp;
    observation.content_hash =
        hash_frame(bytes, byte_count);
    std::lock_guard<std::mutex> lock(
        g_observation_mutex);
    g_observations.push_back(observation);
}

bool consume_video_fixture_retirement_wake_failure() noexcept {
    return g_fail_next_retirement_wake.exchange(false);
}

void observe_video_fixture_state_retirement(
    std::uint64_t state_id,
    DWORD thread_id) noexcept {
    try {
        std::lock_guard<std::mutex> lock(g_retirement_mutex);
        g_retirement_observations.push_back(
            {state_id, thread_id});
    } catch (...) {
    }
    g_retirement_thread_id.store(thread_id);
    g_state_retirements.fetch_add(1U);
}

} // namespace samuel::library_visualizer

bool retirement_observations_are_valid(
    std::size_t expected,
    DWORD ui_thread_id) {
    std::lock_guard<std::mutex> lock(g_retirement_mutex);
    if (g_retirement_observations.size() < expected) {
        return false;
    }
    std::unordered_set<std::uint64_t> state_ids;
    for (const auto& observation :
         g_retirement_observations) {
        if (observation.state_id == 0U ||
            observation.thread_id == 0U ||
            observation.thread_id == ui_thread_id ||
            !state_ids.insert(observation.state_id).second) {
            return false;
        }
    }
    return state_ids.size() >= expected;
}

template <typename Image>
bool image_fixture_draws(
    Image& image,
    unsigned int width,
    unsigned int height) {
    Gdiplus::Bitmap target(
        width,
        height,
        PixelFormat32bppPARGB);
    Gdiplus::Graphics graphics(&target);
    constexpr Gdiplus::ARGB sentinel = 0xFF010203U;
    graphics.Clear(Gdiplus::Color(sentinel));
    image.draw(
        graphics,
        Gdiplus::RectF(
            0.0f,
            0.0f,
            static_cast<float>(width),
            static_cast<float>(height)));
    // Transparent animation content can legitimately leave the exact centre
    // untouched, especially after cover-cropping a portrait frame into a
    // landscape panel.  Verify that the renderer affected the destination,
    // rather than assuming one particular source pixel must be opaque.
    Gdiplus::BitmapData locked{};
    Gdiplus::Rect bounds(
        0,
        0,
        static_cast<INT>(width),
        static_cast<INT>(height));
    if (target.LockBits(
            &bounds,
            Gdiplus::ImageLockModeRead,
            PixelFormat32bppPARGB,
            &locked) != Gdiplus::Ok ||
        !locked.Scan0) {
        return false;
    }
    bool changed = false;
    const auto* origin =
        static_cast<const BYTE*>(locked.Scan0);
    const std::size_t stride = static_cast<std::size_t>(
        locked.Stride < 0 ? -locked.Stride : locked.Stride);
    for (unsigned int y = 0U; y < height && !changed; ++y) {
        const auto* row = reinterpret_cast<const Gdiplus::ARGB*>(
            locked.Stride >= 0
                ? origin + static_cast<std::size_t>(y) * stride
                : origin +
                      static_cast<std::size_t>(
                          height - 1U - y) *
                          stride);
        for (unsigned int x = 0U; x < width; ++x) {
            if (row[x] != sentinel) {
                changed = true;
                break;
            }
        }
    }
    target.UnlockBits(&locked);
    return changed;
}

bool cache_fixture_draws(
    const BackgroundRasterCache& cache,
    unsigned int width,
    unsigned int height) {
    Gdiplus::Bitmap target(
        width,
        height,
        PixelFormat32bppPARGB);
    Gdiplus::Graphics graphics(&target);
    constexpr Gdiplus::ARGB sentinel = 0xFF010203U;
    graphics.Clear(Gdiplus::Color(sentinel));
    cache.draw_aspect_fill(
        graphics,
        Gdiplus::RectF(
            0.0f,
            0.0f,
            static_cast<float>(width),
            static_cast<float>(height)));
    Gdiplus::Color center;
    return target.GetPixel(
               static_cast<INT>(width / 2U),
               static_cast<INT>(height / 2U),
               &center) == Gdiplus::Ok &&
           center.GetValue() != sentinel;
}

template <typename Image>
bool image_sequence_draws(
    Image& image,
    unsigned int width,
    unsigned int height) {
    const UINT frames = image.frame_count();
    if (frames == 0U) {
        return false;
    }
    const UINT initial = image.current_frame();
    bool drew_visible_content = false;
    for (UINT index = 0U; index < frames; ++index) {
        drew_visible_content =
            image_fixture_draws(image, width, height) ||
            drew_visible_content;
        if (!image.advance()) {
            return false;
        }
    }
    return drew_visible_content &&
           image.current_frame() == initial;
}

template <typename Image>
std::optional<std::uint64_t> rendered_image_hash(Image& image) {
    constexpr UINT extent = 96U;
    Gdiplus::Bitmap target(
        extent,
        extent,
        PixelFormat32bppPARGB);
    Gdiplus::Graphics graphics(&target);
    graphics.Clear(Gdiplus::Color(0, 0, 0, 0));
    image.draw(
        graphics,
        Gdiplus::RectF(
            0.0f,
            0.0f,
            static_cast<float>(extent),
            static_cast<float>(extent)));
    Gdiplus::BitmapData locked{};
    Gdiplus::Rect bounds(0, 0, extent, extent);
    if (target.LockBits(
            &bounds,
            Gdiplus::ImageLockModeRead,
            PixelFormat32bppPARGB,
            &locked) != Gdiplus::Ok ||
        !locked.Scan0) {
        return std::nullopt;
    }
    std::uint64_t hash = 14695981039346656037ULL;
    constexpr std::uint64_t prime = 1099511628211ULL;
    const std::size_t row_bytes =
        static_cast<std::size_t>(extent) * 4U;
    const std::size_t stride =
        static_cast<std::size_t>(
            locked.Stride < 0 ? -locked.Stride : locked.Stride);
    const auto* origin =
        static_cast<const BYTE*>(locked.Scan0);
    for (UINT y = 0U; y < extent; ++y) {
        const BYTE* row =
            locked.Stride >= 0
                ? origin + static_cast<std::size_t>(y) * stride
                : origin +
                      static_cast<std::size_t>(
                          extent - 1U - y) *
                          stride;
        for (std::size_t index = 0U;
             index < row_bytes;
             ++index) {
            hash ^= row[index];
            hash *= prime;
        }
    }
    target.UnlockBits(&locked);
    return hash;
}

template <typename Image>
bool image_sequence_changes_and_loops(Image& image) {
    const UINT frames = image.frame_count();
    if (frames <= 1U) {
        return false;
    }
    const UINT initial = image.current_frame();
    std::unordered_set<std::uint64_t> hashes;
    for (UINT index = 0U; index < frames; ++index) {
        const auto hash = rendered_image_hash(image);
        if (!hash) {
            return false;
        }
        hashes.insert(*hash);
        if (!image.advance()) {
            return false;
        }
    }
    if (image.current_frame() != initial ||
        hashes.size() <= 1U) {
        return false;
    }
    // Exercise the production cadence path's final-frame-only jump as well
    // as its one-frame wrapper, and prove modulo advancement restores the
    // exact sequence phase.
    return image.advance_by(frames - 1U) &&
           image.current_frame() ==
               (initial + frames - 1U) % frames &&
           image.advance_by(1U) &&
           image.current_frame() == initial;
}

bool write_test_bytes(
    const std::wstring& path,
    const BYTE* bytes,
    DWORD byte_count) noexcept {
    HANDLE file = CreateFileW(
        path.c_str(),
        GENERIC_WRITE,
        0U,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    DWORD written = 0U;
    const bool success = WriteFile(
                             file,
                             bytes,
                             byte_count,
                             &written,
                             nullptr) != FALSE &&
                         written == byte_count;
    CloseHandle(file);
    return success;
}

std::wstring test_path(
    const std::wstring& root,
    const wchar_t* leaf) {
    return root + L"\\" + leaf;
}

bool run_path_authority_self_test(
    const std::wstring& root,
    const std::wstring& still_fixture,
    const std::wstring& reparse_media) {
    using samuel::library_visualizer::BackgroundMediaType;
    using samuel::library_visualizer::open_stable_local_media_file;
    using samuel::library_visualizer::probe_background_media_file;

    const wchar_t* const forbidden[]{
        LR"(\\127.0.0.1\codex-no-network\missing.mp4)",
        LR"(\\?\UNC\127.0.0.1\codex-no-network\missing.mp4)",
        LR"(\\.\NUL)",
        LR"(\\?\C:\Windows\notepad.exe)",
        LR"(\??\C:\Windows\notepad.exe)",
    };
    bool namespaces_rejected = true;
    for (const auto* path : forbidden) {
        namespaces_rejected = namespaces_rejected &&
                              !open_stable_local_media_file(path) &&
                              probe_background_media_file(path) ==
                                  BackgroundMediaType::unsupported;
    }

    const bool reparse_rejected =
        !open_stable_local_media_file(reparse_media) &&
        probe_background_media_file(reparse_media) ==
            BackgroundMediaType::unsupported;

    const auto current = test_path(root, L"authority-current.bmp");
    const auto retired = test_path(root, L"authority-retired.bmp");
    const auto replacement = test_path(root, L"authority-next.bin");
    DeleteFileW(current.c_str());
    DeleteFileW(retired.c_str());
    DeleteFileW(replacement.c_str());
    static const BYTE unsupported_bytes[]{
        0x6eU, 0x6fU, 0x74U, 0x2dU, 0x6dU, 0x65U, 0x64U, 0x69U, 0x61U};
    if (!CopyFileW(still_fixture.c_str(), current.c_str(), TRUE) ||
        !write_test_bytes(
            replacement,
            unsupported_bytes,
            static_cast<DWORD>(sizeof(unsupported_bytes)))) {
        return false;
    }

    auto authority = open_stable_local_media_file(current);
    std::vector<BYTE> retained_bytes;
    const auto stable_type = probe_background_media_file(
        authority, &retained_bytes);
    StillImageBackground stable_image;
    const bool stable_decode =
        stable_type == BackgroundMediaType::still_image &&
        stable_image.load_memory(
            retained_bytes.data(), retained_bytes.size()) &&
        stable_image.valid();

    const bool rename_blocked =
        !MoveFileExW(
            current.c_str(),
            retired.c_str(),
            MOVEFILE_REPLACE_EXISTING);
    HANDLE writer = CreateFileW(
        current.c_str(),
        GENERIC_WRITE,
        FILE_SHARE_READ,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    const bool write_blocked = writer == INVALID_HANDLE_VALUE;
    if (writer != INVALID_HANDLE_VALUE) {
        CloseHandle(writer);
    }

    authority.reset();
    const bool released_rename = rename_blocked &&
        MoveFileExW(
            current.c_str(),
            retired.c_str(),
            MOVEFILE_REPLACE_EXISTING) != FALSE;
    const bool replacement_committed = released_rename &&
        MoveFileExW(
            replacement.c_str(),
            current.c_str(),
            MOVEFILE_REPLACE_EXISTING) != FALSE;
    const bool replacement_observed = replacement_committed &&
        probe_background_media_file(current) ==
            BackgroundMediaType::unsupported;

    DeleteFileW(current.c_str());
    DeleteFileW(retired.c_str());
    DeleteFileW(replacement.c_str());
    return namespaces_rejected && reparse_rejected && authority == nullptr &&
           stable_decode && rename_blocked && write_blocked &&
           released_rename && replacement_observed;
}

int wmain(int argc, wchar_t** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const bool images_only =
        argc == 4 &&
        std::wcscmp(argv[1], L"--images-only") == 0;
    const bool still_only =
        argc == 3 &&
        std::wcscmp(argv[1], L"--still-only") == 0;
    const bool path_security =
        argc == 5 &&
        std::wcscmp(argv[1], L"--path-security") == 0;
    if (argc != 2 && argc != 4 && !still_only && !path_security) {
        std::fwprintf(
            stderr,
            L"usage: media_fixture_probe <video-file> "
            L"[<gif-or-disguised-gif> "
            L"<animated-wic-or-disguised-wic>]\n"
            L"       media_fixture_probe --images-only "
            L"<gif> <animated-or-static-wic>\n"
            L"       media_fixture_probe --still-only "
            L"<jpeg-or-bmp>\n"
            L"       media_fixture_probe --path-security "
            L"<temp-root> <still-fixture> <reparse-fixture>\n");
        return 2;
    }

    Gdiplus::GdiplusStartupInput gdiplus_input;
    ULONG_PTR gdiplus_token = 0;
    if (Gdiplus::GdiplusStartup(
            &gdiplus_token,
            &gdiplus_input,
            nullptr) != Gdiplus::Ok) {
        std::fprintf(stderr, "GDI+ startup failed\n");
        return 3;
    }

    const auto frame_pool_self_test =
        LoopingVideoBackground::run_frame_pool_self_test();
    std::printf(
        "frame_pool_self_test slots=%llu reuses=%llu "
        "bitmaps=%llu exhaustion=%llu dynamic=%d "
        "oom_recovery=%d status=%s\n",
        static_cast<unsigned long long>(
            frame_pool_self_test.diagnostics.slot_allocations),
        static_cast<unsigned long long>(
            frame_pool_self_test.diagnostics.slot_reuses),
        static_cast<unsigned long long>(
            frame_pool_self_test.diagnostics.bitmap_allocations),
        static_cast<unsigned long long>(
            frame_pool_self_test.diagnostics.exhaustion_drops),
        frame_pool_self_test.dynamic_resolution_reused ? 1 : 0,
        frame_pool_self_test.allocation_failure_recovered ? 1 : 0,
        frame_pool_self_test.passed ? "PASS" : "FAIL");
    if (!frame_pool_self_test.passed) {
        Gdiplus::GdiplusShutdown(gdiplus_token);
        return 5;
    }

    const bool pending_admission_deadline_self_test =
        LoopingVideoBackground::
            run_pending_admission_deadline_self_test();
    std::printf(
        "pending_admission_deadline_self_test "
        "two_live=1 lone_pending_terminal=%d status=%s\n",
        pending_admission_deadline_self_test ? 1 : 0,
        pending_admission_deadline_self_test ? "PASS" : "FAIL");
    if (!pending_admission_deadline_self_test) {
        Gdiplus::GdiplusShutdown(gdiplus_token);
        return 6;
    }

    if (path_security) {
        const bool passed = run_path_authority_self_test(
            argv[2], argv[3], argv[4]);
        std::printf(
            "path_authority_self_test unc_device=1 reparse=1 "
            "swap_lock=1 status=%s\n",
            passed ? "PASS" : "FAIL");
        Gdiplus::GdiplusShutdown(gdiplus_token);
        return passed ? 0 : 1;
    }

    if (still_only) {
        bool passed = false;
        {
            // The decoder owns GDI+ objects, so destroy it before shutting
            // GDI+ down. This keeps probe teardown as strict as production
            // element teardown.
            const auto still_type =
                samuel::library_visualizer::
                    probe_background_media_file(argv[2]);
            StillImageBackground still;
            const bool loaded = still.load(argv[2]);
            const bool draws =
                loaded &&
                image_fixture_draws(still, 512U, 128U) &&
                image_fixture_draws(still, 128U, 512U);
            passed =
                still_type ==
                    samuel::library_visualizer::
                        BackgroundMediaType::still_image &&
                loaded &&
                still.valid() &&
                draws;
            std::printf(
                "still_fixture_probe type=%d loaded=%d "
                "valid=%d draws=%d status=%s\n",
                static_cast<int>(still_type),
                loaded ? 1 : 0,
                still.valid() ? 1 : 0,
                draws ? 1 : 0,
                passed ? "PASS" : "FAIL");
        }
        Gdiplus::GdiplusShutdown(gdiplus_token);
        return passed ? 0 : 1;
    }

    bool image_fixtures_passed = true;
    if (argc == 4) {
        const auto gif_type =
            samuel::library_visualizer::
                probe_background_media_file(
                argv[2]);
        const auto wic_type =
            samuel::library_visualizer::
                probe_background_media_file(
                argv[3]);

        AnimatedGif gif;
        const bool gif_loaded = gif.load(argv[2]);
        const UINT gif_initial = gif.current_frame();
        const bool gif_sequence =
            gif_loaded &&
            (gif.frame_count() == 1U ||
             image_sequence_changes_and_loops(gif));
        const bool gif_draws =
            image_sequence_draws(gif, 512U, 128U) &&
            image_sequence_draws(gif, 128U, 512U);

        AnimatedWicBackground wic;
        const bool wic_loaded = wic.load(argv[3]);
        const UINT wic_initial = wic.current_frame();
        const bool wic_sequence =
            wic_loaded &&
            (wic.frame_count() == 1U ||
             image_sequence_changes_and_loops(wic));
        const bool wic_draws =
            image_sequence_draws(wic, 512U, 128U) &&
            image_sequence_draws(wic, 128U, 512U);

        image_fixtures_passed =
            gif_type ==
                samuel::library_visualizer::
                    BackgroundMediaType::
                    animated_gif &&
            wic_type ==
                samuel::library_visualizer::
                    BackgroundMediaType::
                    wic_image &&
            gif_loaded &&
            gif.frame_count() >= 1U &&
            gif_sequence &&
            gif.current_frame() == gif_initial &&
            gif_draws &&
            wic_loaded &&
            wic.frame_count() >= 1U &&
            wic_sequence &&
            wic.current_frame() == wic_initial &&
            wic.current_delay_ms() >= 20U &&
            wic.current_delay_ms() <= 10000U &&
            wic_draws;
        std::printf(
            "image_fixture_probe gif_type=%d gif_frames=%u "
            "gif_loaded=%d gif_sequence=%d gif_draws=%d "
            "wic_type=%d wic_frames=%u wic_delay_ms=%u "
            "wic_loaded=%d wic_sequence=%d wic_draws=%d "
            "status=%s\n",
            static_cast<int>(gif_type),
            gif.frame_count(),
            gif_loaded ? 1 : 0,
            gif_sequence ? 1 : 0,
            gif_draws ? 1 : 0,
            static_cast<int>(wic_type),
            wic.frame_count(),
            wic.current_delay_ms(),
            wic_loaded ? 1 : 0,
            wic_sequence ? 1 : 0,
            wic_draws ? 1 : 0,
            image_fixtures_passed ? "PASS" : "FAIL");
    }

    if (images_only) {
        Gdiplus::GdiplusShutdown(gdiplus_token);
        std::printf(
            "production_animated_image_probe=%s\n",
            image_fixtures_passed ? "PASS" : "FAIL");
        return image_fixtures_passed ? 0 : 1;
    }

    WNDCLASSW window_class{};
    window_class.lpfnWndProc = probe_window_proc;
    window_class.hInstance = GetModuleHandleW(nullptr);
    window_class.lpszClassName =
        L"SamuelLibraryVisualizerMediaLoopProbe";
    RegisterClassW(&window_class);
    HWND window = CreateWindowExW(
        0,
        window_class.lpszClassName,
        L"",
        WS_OVERLAPPED,
        0,
        0,
        16,
        16,
        nullptr,
        nullptr,
        window_class.hInstance,
        nullptr);
    if (!window) {
        Gdiplus::GdiplusShutdown(gdiplus_token);
        std::fprintf(stderr, "hidden window creation failed\n");
        return 4;
    }

    bool cache_transaction_passed = true;
    if (argc == 4) {
        BackgroundRasterCache cache;
        const bool raster_loaded = cache.load(argv[2]);
        const auto raster_type = cache.media_type();
        const bool raster_draws =
            cache_fixture_draws(cache, 160U, 90U);

        g_cache = &cache;
        g_cache_notifications = 0U;
        g_probe_start_ms = GetTickCount64();
        const bool video_started = cache.load(
            argv[1], window, k_cache_frame_message);
        const bool retained_while_pending =
            cache.valid() &&
            cache.media_type() == raster_type &&
            // The current raster remains timer-driven while its video
            // replacement opens. Pending video notifications must not freeze
            // an existing animated GIF/APNG before the first poster commits.
            !cache.uses_frame_notifications();

        const ULONGLONG cache_deadline =
            GetTickCount64() + 3000U;
        while (GetTickCount64() < cache_deadline &&
               cache.media_type() !=
                   samuel::library_visualizer::
                       BackgroundMediaType::video &&
               !cache.failed()) {
            MSG pending_message{};
            while (PeekMessageW(
                &pending_message,
                nullptr,
                0,
                0,
                PM_REMOVE)) {
                TranslateMessage(&pending_message);
                DispatchMessageW(&pending_message);
            }
            Sleep(1);
        }

        const bool promoted =
            cache.media_type() ==
                samuel::library_visualizer::
                    BackgroundMediaType::video &&
            cache.valid() &&
            cache_fixture_draws(cache, 160U, 90U);
        const std::wstring missing =
            std::wstring(argv[1]) + L".missing";
        const bool rejected_missing =
            !cache.load(
                missing, window, k_cache_frame_message);
        const bool retained_after_failure =
            cache.failed() &&
            cache.valid() &&
            cache.media_type() ==
                samuel::library_visualizer::
                    BackgroundMediaType::video;

        cache_transaction_passed =
            raster_loaded &&
            raster_type ==
                samuel::library_visualizer::
                    BackgroundMediaType::animated_gif &&
            raster_draws &&
            video_started &&
            retained_while_pending &&
            promoted &&
            g_cache_notifications > 0U &&
            rejected_missing &&
            retained_after_failure;
        std::printf(
            "transactional_cache_probe raster=%d pending_retained=%d "
            "video_started=%d promoted=%d notifications=%zu "
            "failed_replacement_retained=%d status=%s\n",
            raster_loaded ? 1 : 0,
            retained_while_pending ? 1 : 0,
            video_started ? 1 : 0,
            promoted ? 1 : 0,
            g_cache_notifications,
            retained_after_failure ? 1 : 0,
            cache_transaction_passed ? "PASS" : "FAIL");
        g_cache = nullptr;
        cache.clear();

        // The direct decoder loop proof below owns a fresh observation epoch.
        std::lock_guard<std::mutex> lock(g_observation_mutex);
        g_observations.clear();
    }

    const auto retirement_baseline =
        g_state_retirements.load();
    bool poster_suppressed_wake_retired = false;
    bool reduced_motion_poster_passed = false;
    {
        LoopingVideoBackground poster;
        g_video = &poster;
        g_notifications = 0U;
        g_probe_start_ms = GetTickCount64();
        const bool poster_started =
            poster.start(argv[1], window, k_frame_message);
        poster.set_active(false);
        const ULONGLONG poster_deadline =
            GetTickCount64() + 3000U;
        while (GetTickCount64() < poster_deadline &&
               poster.running() && !poster.has_frame() &&
               !poster.failed()) {
            MSG pending_message{};
            while (PeekMessageW(
                &pending_message,
                nullptr,
                0,
                0,
                PM_REMOVE)) {
                TranslateMessage(&pending_message);
                DispatchMessageW(&pending_message);
            }
            Sleep(1);
        }
        const auto poster_frame_time = GetTickCount64();
        while (GetTickCount64() - poster_frame_time < 300U) {
            MSG pending_message{};
            while (PeekMessageW(
                &pending_message,
                nullptr,
                0,
                0,
                PM_REMOVE)) {
                TranslateMessage(&pending_message);
                DispatchMessageW(&pending_message);
            }
            Sleep(1);
        }
        std::size_t poster_samples = 0U;
        {
            std::lock_guard<std::mutex> lock(
                g_observation_mutex);
            poster_samples = g_observations.size();
        }
        const bool poster_has_frame = poster.has_frame();
        const bool poster_failed = poster.failed();
        const ULONGLONG poster_stop_started =
            GetTickCount64();
        g_fail_next_retirement_wake.store(true);
        poster.stop();
        const auto poster_stop_elapsed =
            GetTickCount64() - poster_stop_started;
        const auto poster_retirement_deadline =
            GetTickCount64() + 2000U;
        while (GetTickCount64() <
                   poster_retirement_deadline &&
               g_state_retirements.load() <
                   retirement_baseline + 1U) {
            Sleep(1);
        }
        poster_suppressed_wake_retired =
            g_state_retirements.load() >=
                retirement_baseline + 1U &&
            g_retirement_thread_id.load() != 0U &&
            g_retirement_thread_id.load() !=
                GetCurrentThreadId() &&
            retirement_observations_are_valid(
                retirement_baseline + 1U,
                GetCurrentThreadId());
        reduced_motion_poster_passed =
            poster_started &&
            poster_has_frame &&
            !poster_failed &&
            poster_samples == 1U &&
            poster_suppressed_wake_retired &&
            poster_stop_elapsed <= k_max_video_stop_ms;
        std::printf(
            "reduced_motion_poster started=%d has_frame=%d "
            "samples=%zu stop_ms=%llu "
            "suppressed_wake_retired=%d status=%s\n",
            poster_started ? 1 : 0,
            poster_has_frame ? 1 : 0,
            poster_samples,
            static_cast<unsigned long long>(
                poster_stop_elapsed),
            poster_suppressed_wake_retired ? 1 : 0,
            reduced_motion_poster_passed ? "PASS" : "FAIL");
        g_video = nullptr;
        std::lock_guard<std::mutex> lock(
            g_observation_mutex);
        g_observations.clear();
    }

    LoopingVideoBackground video;
    g_last_video_revision = 0U;
    g_video_revision_changes = 0U;
    g_video_revisions_ordered = true;
    g_recycled_pointer_has_new_revision = false;
    g_pointer_revisions.clear();
    g_video = &video;
    g_probe_start_ms = GetTickCount64();
    const bool started =
        video.start(argv[1], window, k_frame_message);
    video.set_active(true);

    const ULONGLONG deadline =
        GetTickCount64() + k_probe_duration_ms;
    while (GetTickCount64() < deadline &&
           video.running() && !video.failed()) {
        MSG message{};
        while (PeekMessageW(
            &message,
            nullptr,
            0,
            0,
            PM_REMOVE)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        Sleep(1);
    }

    MSG message{};
    while (PeekMessageW(
        &message,
        nullptr,
        0,
        0,
        PM_REMOVE)) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }

    const bool still_running = video.running();
    const bool has_frame = video.has_frame();
    const bool failed = video.failed();
    std::printf(
        "probe_loop_complete running=%d has_frame=%d failed=%d\n",
        still_running,
        has_frame,
        failed);

    Gdiplus::Status center_status =
        Gdiplus::GenericError;
    Gdiplus::ARGB center_value = 0;
    {
        // Destroy every local GDI+ object before leaving this render scope.
        // The video task can retain prepared bitmaps until cancellation
        // drains, so the video-mode fixture keeps its startup token alive
        // through process exit just like the production SDK Once() policy.
        Gdiplus::Bitmap rendered(
            160,
            90,
            PixelFormat32bppPARGB);
        Gdiplus::Graphics graphics(&rendered);
        graphics.Clear(Gdiplus::Color(255, 1, 2, 3));
        video.draw(
            graphics,
            Gdiplus::RectF(0, 0, 160, 90));
        Gdiplus::Color center;
        center_status =
            rendered.GetPixel(80, 45, &center);
        center_value = center.GetValue();
    }
    std::printf(
        "draw_complete status=%d center=0x%08X\n",
        static_cast<int>(center_status),
        static_cast<unsigned int>(center_value));

    const auto frame_pool = video.frame_pool_diagnostics();
    const ULONGLONG stop_started_ms = GetTickCount64();
    video.stop();
    const ULONGLONG stop_elapsed_ms =
        GetTickCount64() - stop_started_ms;
    const bool stop_was_nonblocking =
        stop_elapsed_ms <= k_max_video_stop_ms;
    g_video = nullptr;
    std::printf(
        "video_stop_complete elapsed_ms=%llu status=%s\n",
        static_cast<unsigned long long>(stop_elapsed_ms),
        stop_was_nonblocking ? "PASS" : "FAIL");

    const auto retirement_deadline = GetTickCount64() + 2000U;
    while (GetTickCount64() < retirement_deadline &&
           g_state_retirements.load() <
               retirement_baseline + 2U) {
        Sleep(1);
    }
    const auto state_retirements =
        g_state_retirements.load() - retirement_baseline;
    const auto retirement_thread_id =
        g_retirement_thread_id.load();
    const bool off_ui_retirement =
        state_retirements >= 2U &&
        retirement_thread_id != 0U &&
        retirement_thread_id != GetCurrentThreadId() &&
        retirement_observations_are_valid(
            retirement_baseline + 2U,
            GetCurrentThreadId());

    std::vector<SampleObservation> observations;
    {
        std::lock_guard<std::mutex> lock(
            g_observation_mutex);
        observations = g_observations;
    }
    const auto epochs = summarize_epochs(observations);

    bool passed =
        image_fixtures_passed &&
        cache_transaction_passed &&
        reduced_motion_poster_passed &&
        started &&
        stop_was_nonblocking &&
        still_running &&
        has_frame &&
        !failed &&
        observations.size() >= 20U &&
        g_video_revisions_ordered &&
        g_video_revision_changes >= 20U &&
        g_recycled_pointer_has_new_revision &&
        frame_pool.slot_allocations > 0U &&
        frame_pool.slot_allocations <= 3U &&
        frame_pool.slot_reuses > 0U &&
        frame_pool.buffer_allocations > 0U &&
        frame_pool.buffer_allocations <= 3U &&
        frame_pool.buffer_reuses > 0U &&
        frame_pool.bitmap_allocations > 0U &&
        frame_pool.bitmap_allocations <= 3U &&
        frame_pool.bitmap_reuses > 0U &&
        frame_pool.live_slots <= 3U &&
        frame_pool.live_high_water <= 3U &&
        frame_pool.exhaustion_drops == 0U &&
        off_ui_retirement &&
        // Two complete loops plus the currently advancing epoch prove that
        // end-of-stream rewind works. Requiring four epochs in a fixed
        // 10.2-second window incorrectly rejects valid clips longer than
        // roughly three seconds.
        epochs.size() >= 3U &&
        center_status == Gdiplus::Ok &&
        center_value != 0xFF010203U;

    std::printf(
        "started=%d running_after_%llums=%d has_frame=%d "
        "failed=%d notifications=%zu decoded_samples=%zu "
        "video_revisions=%zu revision_ordered=%d "
        "recycled_pointer_new_revision=%d "
        "timestamp_epochs=%zu center=0x%08X\n",
        started,
        k_probe_duration_ms,
        still_running,
        has_frame,
        failed,
        g_notifications,
        observations.size(),
        g_video_revision_changes,
        g_video_revisions_ordered ? 1 : 0,
        g_recycled_pointer_has_new_revision ? 1 : 0,
        epochs.size(),
        static_cast<unsigned int>(center_value));
    std::printf(
        "frame_pool slot_allocations=%llu slot_reuses=%llu "
        "buffer_allocations=%llu buffer_reuses=%llu "
        "bitmap_allocations=%llu bitmap_reuses=%llu "
        "live=%u high_water=%u exhaustion_drops=%llu\n",
        static_cast<unsigned long long>(
            frame_pool.slot_allocations),
        static_cast<unsigned long long>(
            frame_pool.slot_reuses),
        static_cast<unsigned long long>(
            frame_pool.buffer_allocations),
        static_cast<unsigned long long>(
            frame_pool.buffer_reuses),
        static_cast<unsigned long long>(
            frame_pool.bitmap_allocations),
        static_cast<unsigned long long>(
            frame_pool.bitmap_reuses),
        frame_pool.live_slots,
        frame_pool.live_high_water,
        static_cast<unsigned long long>(
            frame_pool.exhaustion_drops));
    std::printf(
        "state_retirement count=%u off_ui=%d "
        "retirement_thread=%lu ui_thread=%lu\n",
        state_retirements,
        off_ui_retirement ? 1 : 0,
        static_cast<unsigned long>(retirement_thread_id),
        static_cast<unsigned long>(GetCurrentThreadId()));

    for (std::size_t index = 0;
         index < epochs.size();
         ++index) {
        const auto& epoch = epochs[index];
        const bool completed =
            index + 1U < epochs.size();
        const bool epoch_passed =
            !completed ||
            (epoch.sample_count >= 10U &&
             epoch.first_timestamp == 0 &&
             epoch.maximum_timestamp >=
                 k_completed_loop_min_timestamp &&
             epoch.unique_hashes.size() >= 10U);
        // Do not require byte-identical RGB output after a seek. Media
        // Foundation may choose a different decoder path or rounding state
        // for a new epoch. Advancing timestamps and many unique frame hashes
        // within every completed loop prove that playback is not frozen.
        passed = passed && epoch_passed;
        std::printf(
            "epoch[%zu] completed=%d samples=%zu "
            "first_ts=%lld last_ts=%lld max_ts=%lld "
            "unique_frames=%zu first_hash=%016llX "
            "status=%s\n",
            index,
            completed,
            epoch.sample_count,
            epoch.first_timestamp,
            epoch.last_timestamp,
            epoch.maximum_timestamp,
            epoch.unique_hashes.size(),
            static_cast<unsigned long long>(
                epoch.first_hash),
            epoch_passed ? "PASS" : "FAIL");
    }

    if (!observations.empty()) {
        std::printf(
            "wall_time_first=%llums wall_time_last=%llums\n",
            observations.front().wall_ms,
            observations.back().wall_ms);
    }
    std::printf(
        "production_media_loop_probe=%s\n",
        passed ? "PASS" : "FAIL");

    DestroyWindow(window);
    // Do not call GdiplusShutdown in video mode: stop() is intentionally
    // nonblocking and its detached fixture task may still be retiring the
    // final prepared frame. Process exit owns this test-only token.
    return passed ? 0 : 1;
}
