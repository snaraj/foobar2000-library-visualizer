// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#include "pch.h"

#include "../shared/library_stage_policy.h"
#include "../shared/library_menu_policy.h"
#include "../shared/library_configuration_effect_policy.h"
#include "../shared/library_interaction_performance_policy.h"
#include "../shared/library_table_interaction_policy.h"
#include "../shared/library_stage_artwork_policy.h"
#include "../shared/artwork_frame_style.h"
#include "../shared/library_artwork_size_policy.h"
#include "../shared/library_mosaic_policy.h"
#include "../shared/library_projection_model.h"
#include "../shared/library_runtime_policy.h"
#include "../shared/raster_animation_pacing_policy.h"
#include "../shared/library_ui_text.h"
#include "../shared/library_visual_style.h"
#include "../shared/selection_handoff_policy.h"
#include "../shared/async_delivery_policy.h"
#include "../shared/console_diagnostics_policy.h"
#include "../shared/gpu_artwork_frame_index.h"
#include "../shared/gpu_render_bridge.h"
#include "../shared/gpu_scene_resources.h"

#include <helpers/BumpableElem.h>
#include <libPPUI/gdiplus_helpers.h>

#include <array>
#include <cwchar>
#include <cwctype>
#include <deque>
#include <new>
#include <optional>
#include <string_view>
#include <thread>

namespace {

namespace lv = samuel::library_visualizer;
namespace mode_state = samuel::library_visualizer::render_mode_state;
namespace layout_policy = samuel::library_visualizer::layout_policy;
namespace drilldown = samuel::library_visualizer::drilldown_policy;
namespace visual_style = samuel::library_visualizer::visual_style;
namespace menu_policy = samuel::library_visualizer::menu_policy;
namespace interaction =
    samuel::library_visualizer::interaction_performance_policy;
namespace table_interaction =
    samuel::library_visualizer::table_interaction_policy;
namespace stage_artwork =
    samuel::library_visualizer::stage_artwork_policy;
namespace frame_style =
    samuel::library_visualizer::artwork_frame_style;
namespace paint_policy = samuel::library_visualizer::paint_policy;
namespace artwork_size =
    samuel::library_visualizer::artwork_size_policy;
namespace mosaic_policy =
    samuel::library_visualizer::mosaic_policy;
namespace background_policy =
    samuel::library_visualizer::background_policy;
namespace album_backdrop =
    samuel::library_visualizer::album_art_backdrop_policy;
namespace cache_policy = samuel::fb2kui::artwork_cache_policy;
namespace delivery_policy = samuel::fb2kui::async_delivery_policy;
namespace raster_pacing =
    samuel::library_visualizer::raster_animation_pacing;
namespace diagnostics = samuel::fb2kui::diagnostics;
using samuel::fb2kui::ArtworkCacheRuntime;
using samuel::fb2kui::AlbumArtBackdropRuntime;
using samuel::fb2kui::AlbumArtBackdropPixelOwner;
using samuel::fb2kui::AlbumArtBackdropSourceKind;
using samuel::fb2kui::PreparedAlbumArtBackdrop;
using samuel::fb2kui::capture_album_art_backdrop_pixels;
using samuel::fb2kui::GpuRenderBackend;
using samuel::fb2kui::GpuRenderBridge;
using samuel::fb2kui::GpuFrameWorkingSet;
using samuel::fb2kui::GpuSceneResources;
using samuel::fb2kui::GpuTextAlignment;
using GpuArtworkFrameIndex =
    samuel::library_visualizer::gpu_artwork_frame_index::
        GpuArtworkFrameIndex<
            GpuFrameWorkingSet::max_bitmap_count>;

constexpr GUID k_element_guid =
    SAMUEL_LIBRARY_VISUALIZER_UI_ELEMENT_GUID;
constexpr UINT_PTR k_library_debounce_timer = 0x4C5601U;
constexpr UINT_PTR k_search_debounce_timer = 0x4C5602U;
constexpr UINT_PTR k_animation_timer = 0x4C5603U;
constexpr UINT_PTR k_artwork_refresh_timer = 0x4C5604U;
constexpr UINT_PTR k_interaction_commit_timer = 0x4C5605U;
constexpr UINT_PTR k_back_buffer_resize_timer = 0x4C5606U;
constexpr UINT_PTR k_navigation_settle_timer = 0x4C5607U;
constexpr UINT_PTR k_library_startup_debounce_timer = 0x4C5608U;
constexpr UINT_PTR k_selection_handoff_timer = 0x4C5609U;
constexpr UINT k_background_frame_message = WM_APP + 0x51AU;
constexpr UINT k_async_delivery_message = WM_APP + 0x51BU;
constexpr UINT k_animation_timer_retry_message = WM_APP + 0x51CU;
constexpr UINT k_library_debounce_ms = 280U;
constexpr UINT k_library_startup_debounce_ms = 1100U;
constexpr UINT k_artwork_refresh_ms = 16U;
constexpr UINT k_back_buffer_resize_ms = 80U;
constexpr UINT k_interaction_commit_ms =
    interaction::frame_interval_ms;
constexpr UINT k_navigation_settle_ms =
    interaction::navigation_settle_ms;
constexpr UINT k_selection_handoff_ms =
    interaction::selection_handoff_interval_ms;
static_assert(
    k_library_debounce_ms ==
    interaction::library_mutation_debounce_ms);
static_assert(
    k_library_startup_debounce_ms ==
    interaction::library_startup_debounce_ms);
constexpr wchar_t k_playlist_name[] = L"Library Visualizer";

class FontCache final {
public:
    Gdiplus::Font* get(
        float size,
        INT style,
        bool semibold = false) noexcept {
        try {
            const auto quantized = static_cast<std::uint32_t>(
                std::clamp<long>(
                    std::lround(std::max(1.0f, size) * 16.0f),
                    16L,
                    1048576L));
            const auto key =
                (static_cast<std::uint64_t>(quantized) << 32U) |
                (static_cast<std::uint64_t>(semibold ? 1U : 0U)
                 << 31U) |
                static_cast<std::uint32_t>(style);
            const auto found = fonts_.find(key);
            if (found != fonts_.end()) {
                return found->second.get();
            }
            if (fonts_.size() >= 64U) {
                fonts_.clear();
            }
            std::unique_ptr<Gdiplus::Font> font;
            const std::array<const wchar_t*, 5> families{
                semibold ? L"Segoe UI Semibold" : L"Segoe UI",
                L"Segoe UI",
                L"Microsoft YaHei UI",
                L"Arial",
                L"Segoe UI Symbol"};
            for (const auto* family : families) {
                auto candidate = std::make_unique<Gdiplus::Font>(
                    family,
                    static_cast<float>(quantized) / 16.0f,
                    semibold && family == families.front()
                        ? Gdiplus::FontStyleRegular
                        : style,
                    Gdiplus::UnitPixel);
                if (candidate &&
                    candidate->GetLastStatus() == Gdiplus::Ok) {
                    font = std::move(candidate);
                    break;
                }
            }
            if (!font) {
                return nullptr;
            }
            auto* pointer = font.get();
            fonts_.emplace(key, std::move(font));
            return pointer;
        } catch (...) {
            return nullptr;
        }
    }

    void clear() noexcept {
        try {
            fonts_.clear();
        } catch (...) {
        }
    }

private:
    std::unordered_map<
        std::uint64_t,
        std::unique_ptr<Gdiplus::Font>>
        fonts_;
};

thread_local FontCache* g_active_font_cache = nullptr;

class FontCacheScope final {
public:
    explicit FontCacheScope(FontCache& cache) noexcept
        : previous_(g_active_font_cache) {
        g_active_font_cache = &cache;
    }

    ~FontCacheScope() {
        g_active_font_cache = previous_;
    }

    FontCacheScope(const FontCacheScope&) = delete;
    FontCacheScope& operator=(const FontCacheScope&) = delete;

private:
    FontCache* previous_ = nullptr;
};

struct StagePalette {
    Gdiplus::Color primary{255, 36, 42, 52};
    Gdiplus::Color secondary{255, 13, 16, 22};
    Gdiplus::Color accent{255, 199, 210, 224};
    Gdiplus::Color mean{255, 24, 29, 37};
    bool valid = false;
    bool mean_valid = false;
};

BYTE byte_lerp(BYTE left, BYTE right, float amount) noexcept {
    amount = std::clamp(amount, 0.0f, 1.0f);
    return static_cast<BYTE>(std::lround(
        static_cast<float>(left) +
        (static_cast<float>(right) - static_cast<float>(left)) * amount));
}

Gdiplus::Color blend(
    Gdiplus::Color left,
    Gdiplus::Color right,
    float amount,
    BYTE alpha = 255) noexcept {
    return Gdiplus::Color(
        alpha,
        byte_lerp(left.GetR(), right.GetR(), amount),
        byte_lerp(left.GetG(), right.GetG(), amount),
        byte_lerp(left.GetB(), right.GetB(), amount));
}

Gdiplus::Color shade(
    Gdiplus::Color color,
    float amount,
    BYTE alpha = 255) noexcept {
    return blend(
        color,
        amount >= 0.0f
            ? Gdiplus::Color(255, 255, 255, 255)
            : Gdiplus::Color(255, 0, 0, 0),
        std::abs(amount),
        alpha);
}

Gdiplus::Color alpha(Gdiplus::Color color, BYTE value) noexcept {
    return Gdiplus::Color(value, color.GetR(), color.GetG(), color.GetB());
}

Gdiplus::Color style_color(visual_style::Color value) noexcept {
    return Gdiplus::Color(
        value.alpha,
        value.red,
        value.green,
        value.blue);
}

double luminance(Gdiplus::Color color) noexcept {
    const auto channel = [](BYTE value) noexcept {
        const double normalized = static_cast<double>(value) / 255.0;
        return normalized <= 0.04045
                   ? normalized / 12.92
                   : std::pow((normalized + 0.055) / 1.055, 2.4);
    };
    return channel(color.GetR()) * 0.2126 +
           channel(color.GetG()) * 0.7152 +
           channel(color.GetB()) * 0.0722;
}

BYTE scaled_alpha(
    std::uint8_t value,
    float opacity) noexcept {
    return static_cast<BYTE>(std::clamp(
        static_cast<int>(std::lround(
            static_cast<float>(value) *
            std::clamp(opacity, 0.0F, 1.0F))),
        0,
        255));
}

Gdiplus::Color artwork_frame_tone(
    frame_style::BorderTone tone,
    bool selected,
    Gdiplus::Color primary,
    Gdiplus::Color accent) noexcept {
    switch (frame_style::normalize_border_tone(
        static_cast<std::int32_t>(tone))) {
    case frame_style::BorderTone::adaptive_contrast:
        return luminance(primary) < 0.42
                   ? Gdiplus::Color(255, 248, 250, 253)
                   : Gdiplus::Color(255, 9, 11, 15);
    case frame_style::BorderTone::bright_neutral:
        return Gdiplus::Color(255, 248, 250, 253);
    case frame_style::BorderTone::dark_neutral:
        return Gdiplus::Color(255, 9, 11, 15);
    case frame_style::BorderTone::album_accent:
    default:
        // Preserve the existing frame exactly at the default: the selected
        // cover uses the album accent and other Mosaic cells use a light edge.
        return selected
                   ? accent
                   : Gdiplus::Color(255, 245, 248, 252);
    }
}

StagePalette palette_from_image(Gdiplus::Image* source) noexcept {
    StagePalette output;
    if (!source || source->GetWidth() == 0 || source->GetHeight() == 0) {
        return output;
    }

    try {
        constexpr UINT sample_size = 32U;
        Gdiplus::Bitmap sample(
            sample_size, sample_size, PixelFormat32bppPARGB);
        if (sample.GetLastStatus() != Gdiplus::Ok) {
            return output;
        }
        Gdiplus::Graphics graphics(&sample);
        graphics.SetInterpolationMode(
            Gdiplus::InterpolationModeHighQualityBicubic);
        graphics.DrawImage(
            source,
            Gdiplus::Rect(0, 0, sample_size, sample_size),
            0,
            0,
            static_cast<INT>(source->GetWidth()),
            static_cast<INT>(source->GetHeight()),
            Gdiplus::UnitPixel);

        struct Bucket {
            std::uint32_t count = 0;
            std::uint64_t red = 0;
            std::uint64_t green = 0;
            std::uint64_t blue = 0;
            double chroma_weight = 0.0;
        };
        std::array<Bucket, 512> buckets{};
        Gdiplus::BitmapData pixels{};
        Gdiplus::Rect pixel_bounds(
            0, 0, sample_size, sample_size);
        if (sample.LockBits(
                &pixel_bounds,
                Gdiplus::ImageLockModeRead,
                PixelFormat32bppPARGB,
                &pixels) != Gdiplus::Ok ||
            !pixels.Scan0 ||
            std::abs(pixels.Stride) <
                static_cast<INT>(sample_size * 4U)) {
            if (pixels.Scan0) {
                sample.UnlockBits(&pixels);
            }
            return output;
        }
        std::uint64_t alpha_weight = 0U;
        std::uint64_t mean_red = 0U;
        std::uint64_t mean_green = 0U;
        std::uint64_t mean_blue = 0U;
        for (UINT y = 0; y < sample_size; ++y) {
            const auto* row =
                static_cast<const BYTE*>(pixels.Scan0) +
                static_cast<std::ptrdiff_t>(y) * pixels.Stride;
            for (UINT x = 0; x < sample_size; ++x) {
                const auto* pixel = row + x * 4U;
                const BYTE blue = pixel[0];
                const BYTE green = pixel[1];
                const BYTE red = pixel[2];
                const BYTE alpha = pixel[3];
                if (alpha > 0U) {
                    alpha_weight += alpha;
                    mean_red +=
                        static_cast<std::uint64_t>(red) * alpha;
                    mean_green +=
                        static_cast<std::uint64_t>(green) * alpha;
                    mean_blue +=
                        static_cast<std::uint64_t>(blue) * alpha;
                }
                if (alpha < 80) {
                    continue;
                }
                const BYTE maximum =
                    std::max({red, green, blue});
                const BYTE minimum =
                    std::min({red, green, blue});
                const double saturation =
                    maximum == 0
                        ? 0.0
                        : static_cast<double>(maximum - minimum) /
                              static_cast<double>(maximum);
                const auto index =
                    static_cast<std::size_t>(red >> 5U) * 64U +
                    static_cast<std::size_t>(green >> 5U) * 8U +
                    static_cast<std::size_t>(blue >> 5U);
                auto& bucket = buckets[index];
                ++bucket.count;
                bucket.red += red;
                bucket.green += green;
                bucket.blue += blue;
                bucket.chroma_weight +=
                    0.35 + saturation * 1.65;
            }
        }
        sample.UnlockBits(&pixels);
        if (alpha_weight > 0U) {
            output.mean = Gdiplus::Color(
                255,
                static_cast<BYTE>(mean_red / alpha_weight),
                static_cast<BYTE>(mean_green / alpha_weight),
                static_cast<BYTE>(mean_blue / alpha_weight));
            output.mean_valid = true;
        }

        const auto color_of = [](const Bucket& bucket) noexcept {
            const auto divisor = std::max<std::uint32_t>(1, bucket.count);
            return Gdiplus::Color(
                255,
                static_cast<BYTE>(bucket.red / divisor),
                static_cast<BYTE>(bucket.green / divisor),
                static_cast<BYTE>(bucket.blue / divisor));
        };
        std::size_t primary = 0;
        std::size_t accent_index = 0;
        double primary_score = -1.0;
        double accent_score = -1.0;
        for (std::size_t index = 0; index < buckets.size(); ++index) {
            const auto& bucket = buckets[index];
            if (bucket.count == 0) {
                continue;
            }
            const auto color = color_of(bucket);
            const double light = luminance(color);
            const double population =
                static_cast<double>(bucket.count);
            const double score =
                population * (0.6 + bucket.chroma_weight /
                                         std::max(1.0, population));
            if (score > primary_score && light > 0.012 && light < 0.92) {
                primary_score = score;
                primary = index;
            }
            const BYTE max_channel =
                std::max({color.GetR(), color.GetG(), color.GetB()});
            const BYTE min_channel =
                std::min({color.GetR(), color.GetG(), color.GetB()});
            const double chroma =
                static_cast<double>(max_channel - min_channel);
            const double bright_preference =
                1.0 - std::abs(light - 0.42);
            const double vivid_score =
                chroma * bright_preference *
                std::sqrt(population);
            if (vivid_score > accent_score) {
                accent_score = vivid_score;
                accent_index = index;
            }
        }
        if (primary_score < 0.0) {
            return output;
        }

        output.primary = color_of(buckets[primary]);
        output.accent = shade(
            color_of(buckets[accent_index]), 0.18f);

        std::size_t secondary = primary;
        double secondary_score = -1.0;
        for (std::size_t index = 0; index < buckets.size(); ++index) {
            if (index == primary || buckets[index].count == 0) {
                continue;
            }
            const auto candidate = color_of(buckets[index]);
            const auto base = output.primary;
            const double dr =
                static_cast<double>(candidate.GetR()) - base.GetR();
            const double dg =
                static_cast<double>(candidate.GetG()) - base.GetG();
            const double db =
                static_cast<double>(candidate.GetB()) - base.GetB();
            const double distance = std::sqrt(dr * dr + dg * dg + db * db);
            const double score =
                distance * std::sqrt(
                               static_cast<double>(buckets[index].count));
            if (score > secondary_score) {
                secondary_score = score;
                secondary = index;
            }
        }
        output.secondary =
            secondary == primary
                ? shade(output.primary, -0.38f)
                : color_of(buckets[secondary]);
        output.valid = true;
    } catch (...) {
        output = {};
    }
    return output;
}

float dpi_scale(HWND window) noexcept {
    if (!window) {
        return 1.0f;
    }
    const UINT dpi = GetDpiForWindow(window);
    return std::clamp(
        static_cast<float>(dpi == 0 ? 96U : dpi) / 96.0f,
        0.5f,
        4.0f);
}

int dpi_percent(HWND window) noexcept {
    return visual_style::normalize_dpi_percent(
        static_cast<int>(std::lround(dpi_scale(window) * 100.0f)));
}

std::wstring_view compact_duration(
    double seconds,
    wchar_t (&buffer)[64]) noexcept {
    if (!std::isfinite(seconds) || seconds <= 0.0) {
        return std::wstring_view(L"0 MIN");
    }
    const auto minutes =
        static_cast<std::uint64_t>(std::llround(seconds / 60.0));
    int written = -1;
    if (minutes < 60U) {
        written = swprintf_s(
            buffer,
            L"%llu MIN",
            static_cast<unsigned long long>(
                std::max<std::uint64_t>(1U, minutes)));
    } else {
        const auto hours = minutes / 60U;
        const auto remainder = minutes % 60U;
        if (remainder == 0U) {
            written = swprintf_s(
                buffer,
                L"%llu %ls",
                static_cast<unsigned long long>(hours),
                hours == 1U ? L"HR" : L"HRS");
        } else {
            written = swprintf_s(
                buffer,
                L"%llu %ls %llu MIN",
                static_cast<unsigned long long>(hours),
                hours == 1U ? L"HR" : L"HRS",
                static_cast<unsigned long long>(remainder));
        }
    }
    return written > 0
               ? std::wstring_view(
                     buffer, static_cast<std::size_t>(written))
               : std::wstring_view(L"0 MIN");
}

std::wstring bounded_utf8_to_wide(const std::string& value) noexcept {
    if (value.empty() ||
        value.size() >
            lv::configuration_policy::max_background_path_bytes ||
        value.size() > static_cast<std::size_t>(INT_MAX)) {
        return {};
    }
    try {
        const int length = static_cast<int>(value.size());
        const int count = MultiByteToWideChar(
            CP_UTF8,
            MB_ERR_INVALID_CHARS,
            value.data(),
            length,
            nullptr,
            0);
        if (count <= 0 || count > 32767) {
            return {};
        }
        std::wstring result(static_cast<std::size_t>(count), L'\0');
        if (MultiByteToWideChar(
                CP_UTF8,
                MB_ERR_INVALID_CHARS,
                value.data(),
                length,
                result.data(),
                count) != count) {
            return {};
        }
        return result;
    } catch (...) {
        return {};
    }
}

std::string bounded_wide_to_utf8(const std::wstring& value) noexcept {
    if (value.empty() || value.size() > 1024U ||
        value.size() > static_cast<std::size_t>(INT_MAX)) {
        return {};
    }
    try {
        const int length = static_cast<int>(value.size());
        const int count = WideCharToMultiByte(
            CP_UTF8,
            WC_ERR_INVALID_CHARS,
            value.data(),
            length,
            nullptr,
            0,
            nullptr,
            nullptr);
        if (count <= 0 ||
            static_cast<std::size_t>(count) >
                lv::configuration_policy::max_background_path_bytes) {
            return {};
        }
        std::string result(static_cast<std::size_t>(count), '\0');
        if (WideCharToMultiByte(
                CP_UTF8,
                WC_ERR_INVALID_CHARS,
                value.data(),
                length,
                result.data(),
                count,
                nullptr,
                nullptr) != count) {
            return {};
        }
        return result;
    } catch (...) {
        return {};
    }
}

std::wstring_view track_duration(
    double seconds,
    wchar_t (&buffer)[32]) noexcept {
    if (!std::isfinite(seconds) || seconds < 0.0) {
        return std::wstring_view(L"--:--");
    }
    const auto whole = static_cast<std::uint64_t>(
        std::llround(seconds));
    const auto minutes = whole / 60U;
    const auto remainder = whole % 60U;
    const int written = swprintf_s(
        buffer,
        L"%llu:%02llu",
        static_cast<unsigned long long>(minutes),
        static_cast<unsigned long long>(remainder));
    return written > 0
               ? std::wstring_view(
                     buffer, static_cast<std::size_t>(written))
               : std::wstring_view(L"--:--");
}

std::wstring view_mode_name(lv::LibraryViewMode value) {
    switch (value) {
    case lv::LibraryViewMode::artist_album_year:
        return L"Artist / Album / Year";
    case lv::LibraryViewMode::folder_structure:
        return L"Folder Structure";
    case lv::LibraryViewMode::album:
        return L"Album";
    case lv::LibraryViewMode::artist:
        return L"Artist";
    case lv::LibraryViewMode::genre:
        return L"Genre";
    case lv::LibraryViewMode::year:
        return L"Year";
    }
    return L"Artist / Album / Year";
}

void build_rounded_path(
    Gdiplus::GraphicsPath& path,
    const Gdiplus::RectF& bounds,
    float radius) {
    radius = std::clamp(
        radius,
        0.0f,
        std::min(bounds.Width, bounds.Height) * 0.5f);
    const float diameter = radius * 2.0f;
    if (diameter <= 0.5f) {
        path.AddRectangle(bounds);
        path.CloseFigure();
        return;
    }
    path.AddArc(bounds.X, bounds.Y, diameter, diameter, 180.0f, 90.0f);
    path.AddArc(
        bounds.GetRight() - diameter,
        bounds.Y,
        diameter,
        diameter,
        270.0f,
        90.0f);
    path.AddArc(
        bounds.GetRight() - diameter,
        bounds.GetBottom() - diameter,
        diameter,
        diameter,
        0.0f,
        90.0f);
    path.AddArc(
        bounds.X,
        bounds.GetBottom() - diameter,
        diameter,
        diameter,
        90.0f,
        90.0f);
    path.CloseFigure();
}

void fill_round(
    Gdiplus::Graphics& graphics,
    const Gdiplus::RectF& bounds,
    float radius,
    Gdiplus::Color color) {
    Gdiplus::GraphicsPath path;
    build_rounded_path(path, bounds, radius);
    Gdiplus::SolidBrush brush(color);
    graphics.FillPath(&brush, &path);
}

void stroke_round(
    Gdiplus::Graphics& graphics,
    const Gdiplus::RectF& bounds,
    float radius,
    Gdiplus::Color color,
    float width) {
    Gdiplus::GraphicsPath path;
    build_rounded_path(path, bounds, radius);
    Gdiplus::Pen pen(color, width);
    graphics.DrawPath(&pen, &path);
}

// Cover frames reuse one path, one brush, and two pens for the panel lifetime.
// Updating native colors and widths is allocation-free; the hardware path
// uses GpuSceneResources' retained target-domain brush in the same way.
struct CpuArtworkFrameResources final {
    Gdiplus::GraphicsPath path;
    Gdiplus::SolidBrush fill{
        Gdiplus::Color(255, 7, 9, 13)};
    Gdiplus::Pen edge{
        Gdiplus::Color(230, 5, 7, 11), 1.0F};
    Gdiplus::Pen halo{
        Gdiplus::Color(170, 230, 234, 242), 1.0F};

    void rebuild_path(
        const Gdiplus::RectF& bounds,
        float radius) {
        path.Reset();
        build_rounded_path(path, bounds, radius);
    }

    void fill_round_cached(
        Gdiplus::Graphics& graphics,
        const Gdiplus::RectF& bounds,
        float radius,
        Gdiplus::Color color) {
        fill.SetColor(color);
        rebuild_path(bounds, radius);
        graphics.FillPath(&fill, &path);
    }

    void fill_rectangle_cached(
        Gdiplus::Graphics& graphics,
        const Gdiplus::RectF& bounds,
        Gdiplus::Color color) {
        fill.SetColor(color);
        graphics.FillRectangle(&fill, bounds);
    }

    void stroke_round_cached(
        Gdiplus::Graphics& graphics,
        const Gdiplus::RectF& bounds,
        float radius,
        Gdiplus::Pen& pen,
        Gdiplus::Color color,
        float width) {
        pen.SetColor(color);
        pen.SetWidth(width);
        rebuild_path(bounds, radius);
        graphics.DrawPath(&pen, &path);
    }
};

void draw_text(
    Gdiplus::Graphics& graphics,
    std::wstring_view text,
    const Gdiplus::RectF& bounds,
    float size,
    Gdiplus::Color color,
    INT style = Gdiplus::FontStyleRegular,
    Gdiplus::StringAlignment horizontal =
        Gdiplus::StringAlignmentNear,
    Gdiplus::StringAlignment vertical =
        Gdiplus::StringAlignmentCenter,
    bool shadow = false,
    bool semibold = false) {
    if (text.empty() || bounds.Width <= 0.0f || bounds.Height <= 0.0f) {
        return;
    }
    std::unique_ptr<Gdiplus::Font> temporary;
    Gdiplus::Font* font = g_active_font_cache
                              ? g_active_font_cache->get(
                                    size, style, semibold)
                              : nullptr;
    if (!font) {
        temporary = std::make_unique<Gdiplus::Font>(
            semibold ? L"Segoe UI Semibold" : L"Segoe UI",
            std::max(1.0f, size),
            semibold ? Gdiplus::FontStyleRegular : style,
            Gdiplus::UnitPixel);
        font = temporary.get();
    }
    if (!font || font->GetLastStatus() != Gdiplus::Ok) {
        return;
    }
    Gdiplus::StringFormat format;
    format.SetAlignment(horizontal);
    format.SetLineAlignment(vertical);
    format.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    format.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    if (shadow) {
        Gdiplus::RectF shifted = bounds;
        shifted.X += 1.0f;
        shifted.Y += 2.0f;
        Gdiplus::SolidBrush shadow_brush(
            Gdiplus::Color(165, 0, 0, 0));
        graphics.DrawString(
            text.data(),
            static_cast<INT>(text.size()),
            font,
            shifted,
            &format,
            &shadow_brush);
    }
    Gdiplus::SolidBrush brush(color);
    graphics.DrawString(
        text.data(),
        static_cast<INT>(text.size()),
        font,
        bounds,
        &format,
        &brush);
}

void draw_image_contained(
    Gdiplus::Graphics& graphics,
    Gdiplus::Image* image,
    const Gdiplus::RectF& bounds,
    float opacity = 1.0f) {
    if (!image || image->GetWidth() == 0 || image->GetHeight() == 0 ||
        bounds.Width <= 0.0f || bounds.Height <= 0.0f) {
        return;
    }
    const float source_ratio =
        static_cast<float>(image->GetWidth()) /
        static_cast<float>(image->GetHeight());
    const float target_ratio = bounds.Width / bounds.Height;
    Gdiplus::RectF target = bounds;
    if (source_ratio > target_ratio) {
        target.Height = bounds.Width / source_ratio;
        target.Y += (bounds.Height - target.Height) * 0.5f;
    } else {
        target.Width = bounds.Height * source_ratio;
        target.X += (bounds.Width - target.Width) * 0.5f;
    }
    Gdiplus::ImageAttributes attributes;
    Gdiplus::ColorMatrix matrix = {
        1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 0.0f, std::clamp(opacity, 0.0f, 1.0f), 0.0f,
        0.0f, 0.0f, 0.0f, 0.0f, 1.0f};
    attributes.SetColorMatrix(&matrix);
    graphics.DrawImage(
        image,
        target,
        0,
        0,
        static_cast<float>(image->GetWidth()),
        static_cast<float>(image->GetHeight()),
        Gdiplus::UnitPixel,
        &attributes);
}

struct Layout {
    layout_policy::Layout policy;
    Gdiplus::RectF client;
    Gdiplus::RectF stage;
    Gdiplus::RectF browser;
    Gdiplus::RectF toolbar;
    Gdiplus::RectF column_header;
    Gdiplus::RectF rows;
    Gdiplus::RectF search;
    float row_height = 28.0f;
    float thumbnail = 42.0f;
    bool show_thumbnail = false;
    bool show_artist = true;
    bool show_year = false;
    bool show_tracks = false;
};

bool contains(const Gdiplus::RectF& bounds, POINT point) noexcept {
    return static_cast<float>(point.x) >= bounds.X &&
           static_cast<float>(point.x) < bounds.GetRight() &&
           static_cast<float>(point.y) >= bounds.Y &&
           static_cast<float>(point.y) < bounds.GetBottom();
}

paint_policy::Rect paint_rect(const Gdiplus::RectF& value) noexcept {
    return {
        value.X,
        value.Y,
        value.GetRight(),
        value.GetBottom()};
}

Gdiplus::RectF graphics_rect(
    const paint_policy::Rect& value) noexcept {
    return {
        static_cast<float>(value.left),
        static_cast<float>(value.top),
        static_cast<float>(value.right - value.left),
        static_cast<float>(value.bottom - value.top)};
}

D2D1_RECT_F d2d_rect(const Gdiplus::RectF& value) noexcept {
    return D2D1::RectF(
        value.X,
        value.Y,
        value.GetRight(),
        value.GetBottom());
}

D2D1_COLOR_F d2d_color(Gdiplus::Color value) noexcept {
    constexpr float reciprocal = 1.0F / 255.0F;
    return D2D1::ColorF(
        static_cast<float>(value.GetR()) * reciprocal,
        static_cast<float>(value.GetG()) * reciprocal,
        static_cast<float>(value.GetB()) * reciprocal,
        static_cast<float>(value.GetA()) * reciprocal);
}

struct ProjectionCompletion {
    std::uint64_t generation = 0U;
    std::shared_ptr<const lv::RuntimeLibrary> runtime;
    std::shared_ptr<const lv::ProjectionBundle> bundle;
    bool preserve_selection = false;
};

struct BackgroundLoadRequest {
    std::uint64_t generation = 0U;
    std::uint64_t window_epoch = 0U;
    std::wstring path;
    std::string path_utf8;
    bool preserve_previous_on_failure = false;
    bool commit_selection_on_success = false;
};

struct BackgroundLoadCompletion {
    BackgroundLoadRequest request;
    lv::BackgroundRasterCache::Preparation preparation;
};

using BackgroundLoadCompletionPtr =
    std::shared_ptr<BackgroundLoadCompletion>;

struct AsyncFallbackBatch {
    std::uint32_t failures = 0U;
    std::shared_ptr<const lv::RuntimeLibrary> library;
    std::optional<ProjectionCompletion> projection;
    BackgroundLoadCompletionPtr background;
};

std::atomic<UINT_PTR> g_next_async_bridge_token{1U};

UINT_PTR next_async_bridge_token() noexcept {
    auto token = g_next_async_bridge_token.fetch_add(
        1U, std::memory_order_relaxed);
    if (token == 0U) {
        token = g_next_async_bridge_token.fetch_add(
            1U, std::memory_order_relaxed);
    }
    return token;
}

struct AsyncBridge {
    AsyncBridge() noexcept
        : token(next_async_bridge_token()) {}

    std::function<void(
        std::shared_ptr<const samuel::library_visualizer::RuntimeLibrary>)>
        commit_library;
    std::function<void(ProjectionCompletion)>
        commit_projection;

    void bind_window(HWND value) noexcept {
        try {
            std::lock_guard<std::mutex> lock(mutex);
            window_epoch =
                delivery_policy::next_window_epoch(window_epoch);
            window = value;
        } catch (...) {
        }
    }

    AsyncFallbackBatch unbind_and_take() noexcept {
        AsyncFallbackBatch output;
        output.failures = failures.consume();
        try {
            std::lock_guard<std::mutex> lock(mutex);
            window = nullptr;
            window_epoch =
                delivery_policy::next_window_epoch(window_epoch);
            output.library = std::move(fallback_library);
            output.projection = std::move(fallback_projection);
            fallback_projection.reset();
            output.background = std::move(fallback_background);
            background_pending.store(false);
        } catch (...) {
        }
        return output;
    }

    bool matches(HWND value, UINT_PTR value_token) const noexcept {
        try {
            std::lock_guard<std::mutex> lock(mutex);
            return window == value && token == value_token;
        } catch (...) {
            return false;
        }
    }

    std::uint64_t bound_epoch() const noexcept {
        try {
            std::lock_guard<std::mutex> lock(mutex);
            return window ? window_epoch : 0U;
        } catch (...) {
            return 0U;
        }
    }

    bool accepts_epoch(std::uint64_t value) const noexcept {
        try {
            std::lock_guard<std::mutex> lock(mutex);
            return delivery_policy::accepts_window_epoch(
                window_epoch, value, window != nullptr);
        } catch (...) {
            return false;
        }
    }

    bool park_library(
        std::shared_ptr<const lv::RuntimeLibrary> value,
        std::uint64_t expected_epoch) noexcept {
        if (!value) {
            return false;
        }
        try {
            {
                std::lock_guard<std::mutex> lock(mutex);
                if (!window || expected_epoch == 0U ||
                    expected_epoch != window_epoch) {
                    return false;
                }
                fallback_library = std::move(value);
            }
            failures.note(delivery_policy::Failure::library);
            wake_window();
            return true;
        } catch (...) {
            return false;
        }
    }

    bool park_projection(
        ProjectionCompletion value,
        std::uint64_t expected_epoch) noexcept {
        if (!value.runtime && !value.bundle) {
            return false;
        }
        try {
            {
                std::lock_guard<std::mutex> lock(mutex);
                if (!window || expected_epoch == 0U ||
                    expected_epoch != window_epoch) {
                    return false;
                }
                fallback_projection = std::move(value);
            }
            failures.note(delivery_policy::Failure::projection);
            wake_window();
            return true;
        } catch (...) {
            return false;
        }
    }

    bool park_background(
        BackgroundLoadCompletionPtr value,
        std::uint64_t expected_epoch) noexcept {
        if (!value) {
            return false;
        }
        BackgroundLoadCompletionPtr retired;
        try {
            {
                std::lock_guard<std::mutex> lock(mutex);
                if (!window || expected_epoch == 0U ||
                    expected_epoch != window_epoch) {
                    return false;
                }
                if (fallback_background &&
                    fallback_background->request.generation >
                        value->request.generation) {
                    retired = std::move(value);
                } else {
                    retired = std::move(fallback_background);
                    fallback_background = std::move(value);
                    background_pending.store(true);
                }
            }
            // A replaced preparation can own a full animated raster. Its last
            // release occurs on the raw preparation worker, never under the
            // bridge mutex or on the panel thread.
            retired.reset();
            wake_window();
            return true;
        } catch (...) {
            return false;
        }
    }

    void signal_artwork_failure() noexcept {
        failures.note(delivery_policy::Failure::artwork);
        wake_window();
    }

    bool recovery_pending() const noexcept {
        return failures.pending() ||
               background_pending.load();
    }

    AsyncFallbackBatch take() noexcept {
        AsyncFallbackBatch output;
        output.failures = failures.consume();
        try {
            std::lock_guard<std::mutex> lock(mutex);
            output.library = std::move(fallback_library);
            output.projection = std::move(fallback_projection);
            fallback_projection.reset();
            output.background = std::move(fallback_background);
            background_pending.store(false);
        } catch (...) {
        }
        return output;
    }

    UINT_PTR bridge_token() const noexcept {
        return token;
    }

private:
    void wake_window() noexcept {
        HWND target = nullptr;
        try {
            std::lock_guard<std::mutex> lock(mutex);
            target = window;
        } catch (...) {
            return;
        }
        if (!target) {
            return;
        }
        if (!PostMessageW(
                target,
                k_async_delivery_message,
                static_cast<WPARAM>(token),
                0)) {
            // A saturated message queue must not strand a parked completion.
            // Invalidating is allocation-free and makes on_paint() drain the
            // same exact-once mailbox on the window thread.
            InvalidateRect(target, nullptr, FALSE);
        }
    }

    mutable std::mutex mutex;
    delivery_policy::FailureMailbox failures;
    HWND window = nullptr;
    std::uint64_t window_epoch = 0U;
    const UINT_PTR token;
    std::shared_ptr<const lv::RuntimeLibrary> fallback_library;
    std::optional<ProjectionCompletion> fallback_projection;
    BackgroundLoadCompletionPtr fallback_background;
    std::atomic<bool> background_pending{false};
};

constexpr std::size_t k_max_background_prepare_sessions = 2U;
constexpr std::size_t k_max_pending_background_preparations = 8U;

struct BackgroundPreparationScheduler {
    struct Job {
        std::weak_ptr<AsyncBridge> bridge;
        std::uint64_t window_epoch = 0U;
        BackgroundLoadRequest request;
    };

    std::mutex mutex;
    std::deque<Job> pending;
    std::size_t live_sessions = 0U;
};

bool pin_panel_module_for_process() noexcept {
    static std::once_flag once;
    static bool pinned = false;
    std::call_once(once, [] {
        HMODULE module = nullptr;
        pinned = GetModuleHandleExW(
                     GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                         GET_MODULE_HANDLE_EX_FLAG_PIN,
                     reinterpret_cast<LPCWSTR>(
                         &g_next_async_bridge_token),
                     &module) != FALSE;
    });
    return pinned;
}

BackgroundPreparationScheduler&
background_preparation_scheduler() noexcept {
    alignas(BackgroundPreparationScheduler)
        static unsigned char storage[
            sizeof(BackgroundPreparationScheduler)];
    static auto* value = ::new (
        static_cast<void*>(storage))
        BackgroundPreparationScheduler();
    return *value;
}

bool same_bridge_owner(
    const std::weak_ptr<AsyncBridge>& left,
    const std::weak_ptr<AsyncBridge>& right) noexcept {
    return !left.owner_before(right) &&
           !right.owner_before(left);
}

void background_prepare_worker_finished() noexcept;

bool deliver_background_prepare_failure(
    BackgroundPreparationScheduler::Job job) noexcept {
    try {
        auto completion =
            std::make_shared<BackgroundLoadCompletion>();
        completion->request = std::move(job.request);
        const auto bridge = job.bridge.lock();
        return bridge &&
               bridge->park_background(
                   std::move(completion), job.window_epoch);
    } catch (...) {
        return false;
    }
}

bool launch_background_prepare_worker(
    BackgroundPreparationScheduler::Job job) noexcept {
    try {
        std::thread(
            [job = std::move(job)]() mutable {
                try {
                    auto completion =
                        std::make_shared<BackgroundLoadCompletion>();
                    completion->request = std::move(job.request);
                    completion->preparation =
                        lv::BackgroundRasterCache::prepare_file(
                            completion->request.path);
                    const auto bridge = job.bridge.lock();
                    if (bridge) {
                        bridge->park_background(
                            std::move(completion),
                            job.window_epoch);
                    }
                } catch (...) {
                    deliver_background_prepare_failure(
                        std::move(job));
                }
                background_prepare_worker_finished();
            })
            .detach();
        return true;
    } catch (...) {
        return false;
    }
}

void background_prepare_worker_finished() noexcept {
    for (;;) {
        BackgroundPreparationScheduler::Job next;
        bool have_next = false;
        try {
            auto& scheduler =
                background_preparation_scheduler();
            {
                std::lock_guard<std::mutex> lock(
                    scheduler.mutex);
                if (scheduler.live_sessions > 0U) {
                    --scheduler.live_sessions;
                }
                while (!scheduler.pending.empty()) {
                    next = std::move(
                        scheduler.pending.back());
                    scheduler.pending.pop_back();
                    const auto bridge = next.bridge.lock();
                    if (bridge &&
                        bridge->accepts_epoch(
                            next.window_epoch)) {
                        ++scheduler.live_sessions;
                        have_next = true;
                        break;
                    }
                    next = {};
                }
            }
        } catch (...) {
            return;
        }
        if (!have_next) {
            return;
        }
        if (launch_background_prepare_worker(
                std::move(next))) {
            return;
        }
        // The failed launch created no thread. Loop once more to release its
        // reserved slot and attempt the next newest bounded request.
    }
}

bool schedule_background_preparation(
    const std::shared_ptr<AsyncBridge>& bridge,
    BackgroundLoadRequest request) noexcept {
    if (!bridge || request.window_epoch == 0U ||
        request.generation == 0U ||
        request.path.empty() ||
        !pin_panel_module_for_process()) {
        return false;
    }

    BackgroundPreparationScheduler::Job job{
        bridge,
        request.window_epoch,
        std::move(request)};
    bool launch_now = false;
    try {
        auto& scheduler =
            background_preparation_scheduler();
        {
            std::lock_guard<std::mutex> lock(
                scheduler.mutex);
            for (auto current = scheduler.pending.begin();
                 current != scheduler.pending.end();) {
                if (current->bridge.expired() ||
                    same_bridge_owner(
                        current->bridge, job.bridge)) {
                    current = scheduler.pending.erase(current);
                } else {
                    ++current;
                }
            }
            if (scheduler.live_sessions <
                k_max_background_prepare_sessions) {
                ++scheduler.live_sessions;
                launch_now = true;
            } else {
                if (scheduler.pending.size() >=
                    k_max_pending_background_preparations) {
                    return false;
                }
                scheduler.pending.push_back(std::move(job));
                return true;
            }
        }
        if (launch_background_prepare_worker(
                std::move(job))) {
            return true;
        }
    } catch (...) {
    }

    if (launch_now) {
        background_prepare_worker_finished();
    }
    return false;
}

class LibraryVisualizerPanel;

} // namespace

namespace {

class LibraryVisualizerPanel
    : public ui_element_instance,
      public CWindowImpl<LibraryVisualizerPanel>,
      private play_callback_impl_base,
      private library_callback_v2_dynamic_impl_base,
      private ui_selection_callback_impl_base_ex<
          ui_selection_manager_v2::flag_no_now_playing> {
public:
    DECLARE_WND_CLASS_EX(
        TEXT("{EEE2FF25-BD0D-4DC3-B037-C874F2FB9898}"),
        CS_DBLCLKS,
        -1);

    LibraryVisualizerPanel(
        ui_element_config::ptr configuration,
        ui_element_instance_callback::ptr callback)
        : play_callback_impl_base(
              play_callback::flag_on_playback_new_track |
              play_callback::flag_on_playback_stop |
              play_callback::flag_on_playback_pause |
              play_callback::flag_on_playback_edited),
          ui_selection_callback_impl_base_ex<
              ui_selection_manager_v2::flag_no_now_playing>(false),
          m_callback(std::move(callback)),
          async_bridge_(std::make_shared<AsyncBridge>()),
          artwork_cache_(
              [this](const ArtworkCacheRuntime::Key& key) {
                  on_artwork_ready(key);
              },
              [bridge = std::weak_ptr<AsyncBridge>(async_bridge_)] {
                  const auto owner = bridge.lock();
                  if (owner) {
                      owner->signal_artwork_failure();
                  }
              }) {
        // The SDK's process-lifetime initializer deliberately outlives every
        // panel and fb2k::splitTask. A panel-scoped GdiplusShutdown can race
        // a cancelled video task that is publishing or retiring its final
        // prepared bitmap.
        GdiplusScope::Once();
        try {
            album_art_backdrop_runtime_.set_completion(
                [this](
                    std::shared_ptr<PreparedAlbumArtBackdrop> result) {
                    commit_album_art_backdrop(std::move(result));
                });
            cpu_artwork_frame_resources_ =
                std::make_unique<CpuArtworkFrameResources>();
            gpu_artwork_frame_.reserve(
                GpuFrameWorkingSet::max_bitmap_count);
            bind_async_bridge();
            set_configuration(configuration);
            ui_selection_callback_activate(true);
            refresh_shared_selection();
            refresh_playback_track();
            apply_artwork_budget();
        } catch (...) {
            configuration_ = {};
            configuration_.normalize();
        }
    }

    ~LibraryVisualizerPanel() noexcept override {
        cancel_library_worker();
        cancel_projection_worker();
        album_art_backdrop_runtime_.set_completion({});
        album_art_backdrop_runtime_.cancel();
        album_art_backdrop_runtime_.retire(
            album_art_backdrop_,
            album_art_backdrop_identity_);
        try {
            ui_selection_callback_activate(false);
        } catch (...) {
        }
        detach_async_bridge();
        artwork_cache_.cancel_all();
        selection_holder_.release();
        stop_all_timers();
    }

    BEGIN_MSG_MAP_EX(LibraryVisualizerPanel)
        MSG_WM_CREATE(on_create)
        MSG_WM_DESTROY(on_destroy)
        MSG_WM_ERASEBKGND(on_erase_background)
        MSG_WM_PAINT(on_paint)
        MSG_WM_SIZE(on_size)
        MESSAGE_HANDLER(WM_DPICHANGED, on_dpi_changed)
        MESSAGE_HANDLER(0x02E3, on_dpi_changed)
        MESSAGE_HANDLER(
            k_background_frame_message,
            on_background_frame)
        MESSAGE_HANDLER(
            k_async_delivery_message,
            on_async_delivery)
        MESSAGE_HANDLER(
            k_animation_timer_retry_message,
            on_animation_timer_retry)
        MESSAGE_HANDLER(WM_GETDLGCODE, on_get_dialog_code)
        MSG_WM_KEYDOWN(on_key_down)
        MESSAGE_HANDLER(WM_SYSKEYDOWN, on_system_key_down)
        MSG_WM_CHAR(on_char)
        MSG_WM_TIMER(on_timer)
        MSG_WM_SHOWWINDOW(on_show_window)
        MSG_WM_MOUSEWHEEL(on_mouse_wheel)
        MSG_WM_MOUSEMOVE(on_mouse_move)
        MSG_WM_MOUSELEAVE(on_mouse_leave)
        MSG_WM_LBUTTONDOWN(on_left_button_down)
        MSG_WM_LBUTTONUP(on_left_button_up)
        MSG_WM_LBUTTONDBLCLK(on_left_button_double_click)
        MSG_WM_CAPTURECHANGED(on_capture_changed)
        MSG_WM_SETCURSOR(on_set_cursor)
        MSG_WM_CONTEXTMENU(on_context_menu)
        MSG_WM_SETFOCUS(on_set_focus)
        MSG_WM_KILLFOCUS(on_kill_focus)
    END_MSG_MAP()

    static GUID g_get_guid() { return k_element_guid; }

    static GUID g_get_subclass() {
        return ui_element_subclass_media_library_viewers;
    }

    static void g_get_name(pfc::string_base& output) noexcept {
        try {
            output = "Library Visualizer";
        } catch (...) {
            output.reset();
        }
    }

    static const char* g_get_description() {
        return "An artwork-led, virtualized, searchable Media Library "
               "browser with Single Cover and Mosaic Wall presentations.";
    }

    static ui_element_config::ptr
    g_get_default_configuration() noexcept {
        try {
            lv::LibraryConfiguration defaults;
            defaults.normalize();
            const auto bytes =
                lv::configuration_codec::encode(defaults);
            ui_element_config_builder builder;
            if (!bytes.empty()) {
                builder.m_stream.write_object(
                    bytes.data(), bytes.size(), fb2k::noAbort);
            }
            return builder.finish(g_get_guid());
        } catch (...) {
            return {};
        }
    }

    void initialize_window(HWND parent) noexcept {
        try {
            WIN32_OP(
                Create(
                    parent,
                    nullptr,
                    nullptr,
                    WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_TABSTOP,
                    0) != nullptr);
        } catch (...) {
        }
    }

    HWND get_wnd() { return *this; }

    void set_configuration(ui_element_config::ptr value) noexcept {
        try {
            lv::LibraryConfiguration next;
            if (value.is_valid()) {
                ui_element_config_parser parser(value);
                const auto remaining = parser.get_remaining();
                if (remaining > 0 &&
                    remaining <=
                        lv::configuration_policy::max_serialized_bytes) {
                    std::vector<std::uint8_t> bytes(remaining);
                    parser.m_stream.read_object(
                        bytes.data(), bytes.size(), fb2k::noAbort);
                    lv::configuration_codec::decode(
                        bytes.data(), bytes.size(), next);
                }
            }
            next.normalize();
            const auto work =
                lv::configuration_effect_policy::classify(
                    configuration_, next);
            if (lv::configuration_effect_policy::empty(work)) {
                return;
            }
            const bool album_source_revoked =
                configuration_.background_source ==
                    background_policy::SourceMode::album_art_backdrop &&
                next.background_source !=
                    background_policy::SourceMode::album_art_backdrop;
            cancel_splitter_drag_for_external_state();
            configuration_ = std::move(next);
            column_drag_preview_profile_ =
                configuration_.table_column_width_profile;
            column_drag_start_profile_ =
                configuration_.table_column_width_profile;
            if (work.reset_marquee) {
                reset_marquee();
                schedule_interaction_commit(
                    interaction::DeferredEffect::
                        refresh_marquee_owner);
            }
            if (configuration_.render_mode !=
                lv::RenderMode::single_cover) {
                clear_coherent_single_cover();
            }
            if (album_source_revoked) {
                revoke_album_art_backdrop_source_authority();
            }
            if (work.reset_diagnostics) {
                console_diagnostics_policy_.reset();
            }
            if (work.sync_render_mode) {
                render_state_.mode = configuration_.render_mode;
                render_state_ = mode_state::normalize(
                    render_state_, projection_count());
                mosaic_window_first_ = lv::no_album;
                synchronize_mosaic_window(current_layout());
                if (configuration_.render_mode ==
                    lv::RenderMode::single_cover) {
                    (void)adopt_selected_cover_if_resident(
                        current_layout());
                }
            }
            if (work.refresh_follow_target) {
                apply_external_follow_target();
            }
            if (work.reload_background_media) {
                load_configured_background(false);
            }
            if (work.update_artwork_budget) {
                apply_artwork_budget();
            }
            if (work.rebuild_projection) {
                request_current_projection_rebuild(true);
            }
            if (work.prepare_album_art) {
                // Reuse only the accepted selected render-class-0 owner.
                // A blur-only change never starts another host-art request.
                album_art_backdrop_runtime_.cancel();
                album_art_backdrop_request_identity_ = {};
                album_art_backdrop_refresh_deferred_ = false;
                queue_selected_album_art_backdrop(
                    current_layout(),
                    work.request_album_art_owner,
                    true);
            }
            if (work.reveal_selection) {
                reveal_selected(current_layout());
            }
            if (work.advance_artwork_generation) {
                view_generation_ =
                    cache_policy::next_generation(view_generation_);
            }
            if (work.schedule_artwork) {
                schedule_artwork_request_update();
            }
            if (work.update_timer) {
                update_animation_timer();
            }
            if (work.invalidate_full) {
                splitter_artwork_fallback_active_ = false;
                synchronize_mosaic_window(current_layout());
                safe_invalidate();
            } else {
                const auto layout = current_layout();
                if (work.invalidate_stage) {
                    safe_invalidate_rect(layout.stage);
                }
                if (work.invalidate_browser) {
                    safe_invalidate_rect(layout.browser);
                } else if (work.invalidate_table) {
                    safe_invalidate_rect(layout.column_header);
                    safe_invalidate_rect(layout.rows);
                }
            }
        } catch (...) {
            configuration_ = {};
            configuration_.normalize();
            clear_coherent_single_cover();
            console_diagnostics_policy_.reset();
            invalidate_background_requests();
            clear_background_media_async();
            render_state_.mode = configuration_.render_mode;
            apply_artwork_budget();
            request_current_projection_rebuild(true);
            update_animation_timer();
            safe_invalidate();
        }
    }

    ui_element_config::ptr get_configuration() noexcept {
        try {
            auto normalized = configuration_;
            normalized.normalize();
            const auto bytes =
                lv::configuration_codec::encode(normalized);
            ui_element_config_builder builder;
            if (!bytes.empty()) {
                builder.m_stream.write_object(
                    bytes.data(), bytes.size(), fb2k::noAbort);
            }
            return builder.finish(g_get_guid());
        } catch (...) {
            return {};
        }
    }

    void notify(
        const GUID& what,
        size_t,
        const void*,
        size_t) override {
        if (what == ui_element_notify_colors_changed ||
            what == ui_element_notify_font_changed) {
            if (what == ui_element_notify_font_changed) {
                font_cache_.clear();
                reset_marquee();
                schedule_interaction_commit(
                    interaction::DeferredEffect::
                        refresh_marquee_owner);
            }
            safe_invalidate();
        }
    }

private:
    void bind_async_bridge() noexcept {
        if (!async_bridge_) {
            try {
                async_bridge_ = std::make_shared<AsyncBridge>();
            } catch (...) {
                return;
            }
        }
        async_bridge_->commit_library =
            [this](
                std::shared_ptr<const lv::RuntimeLibrary> value) {
                commit_runtime_library(std::move(value));
            };
        async_bridge_->commit_projection =
            [this](ProjectionCompletion value) {
                commit_projection_bundle(std::move(value));
            };
        if (m_hWnd) {
            async_bridge_->bind_window(m_hWnd);
        }
    }

    void revoke_async_bridge_window() noexcept {
        if (!async_bridge_) {
            return;
        }
        async_bridge_->commit_library = {};
        async_bridge_->commit_projection = {};
        auto orphaned = async_bridge_->unbind_and_take();
        retire_async_fallbacks(std::move(orphaned));
    }

    void detach_async_bridge() noexcept {
        revoke_async_bridge_window();
        async_bridge_.reset();
    }

    int on_create(LPCREATESTRUCT) noexcept {
        try {
            bind_async_bridge();
            SetWindowLongPtr(
                GWL_EXSTYLE,
                GetWindowLongPtr(GWL_EXSTYLE) | WS_EX_CONTROLPARENT);
            RECT client{};
            if (GetClientRect(&client)) {
                prepare_back_buffer(
                    std::max<LONG>(0, client.right - client.left),
                    std::max<LONG>(0, client.bottom - client.top));
            }
            (void)gpu_renderer_.initialize(m_hWnd);
            load_configured_background(false);
            // Stagger this component's potentially large SDK snapshot behind
            // the other visual panels' cold-start work. Normal library
            // mutations retain their shorter independent debounce.
            schedule_startup_library_rebuild();
            update_animation_timer();
            log_console_diagnostic(
                diagnostics::Event::panel_lifecycle,
                "created");
            return 0;
        } catch (...) {
            return -1;
        }
    }

    void on_destroy() noexcept {
        log_console_diagnostic(
            diagnostics::Event::panel_lifecycle,
            "destroying");
        // Keep the bridge object itself alive across a possible HWND
        // recreation: ArtworkCacheRuntime's worker-safe failure callback owns
        // only a weak reference to this process-unique bridge.
        if (splitter_dragging_) {
            configuration_.artwork_region_percent =
                splitter_preview_percent_;
            splitter_dragging_ = false;
        }
        if (toolbar_splitter_dragging_) {
            configuration_.search_toolbar_height_dip =
                toolbar_splitter_preview_height_dip_;
            toolbar_splitter_dragging_ = false;
        }
        column_dragging_ = false;
        column_drag_preview_profile_ =
            configuration_.table_column_width_profile;
        column_drag_start_profile_ =
            configuration_.table_column_width_profile;
        column_separator_hover_ = {};
        reset_marquee(false, false);
        marquee_pointer_inside_ = false;
        if (GetCapture() == m_hWnd) {
            ReleaseCapture();
        }
        splitter_hovered_ = false;
        splitter_tracking_leave_ = false;
        revoke_async_bridge_window();
        rebuild_after_job_ = false;
        library_rebuild_deferred_ = false;
        library_startup_rebuild_deferred_ = false;
        projection_restart_pending_ = false;
        projection_rebuild_deferred_ = false;
        search_debounce_deferred_ = false;
        artwork_refresh_deferred_ = false;
        library_job_running_ = false;
        projection_job_running_ = false;
        pending_projection_library_commit_ = false;
        pending_projection_runtime_.reset();
        requested_library_generation_ =
            cache_policy::next_generation(
                requested_library_generation_);
        requested_projection_generation_ =
            cache_policy::next_generation(
                requested_projection_generation_);
        requested_background_generation_ =
            cache_policy::next_generation(
                requested_background_generation_);
        cancel_library_worker();
        cancel_projection_worker();
        library_cancel_.reset();
        projection_cancel_.reset();
        stop_all_timers();
        selection_holder_.release();
        revoke_album_art_backdrop_source_authority();
        clear_coherent_single_cover();
        artwork_cache_.cancel_all();
        gpu_scene_resources_.discard();
        gpu_renderer_.discard();
        retire_back_buffer(std::move(back_buffer_));
        back_buffer_coherent_ = false;
        legacy_back_buffer_needed_ = false;
        back_buffer_resize_scheduled_ = false;
        pending_back_buffer_width_ = 0;
        pending_back_buffer_height_ = 0;
        retire_background_replacement();
        clear_background_media_async();
    }

    void cancel_library_worker() noexcept {
        if (library_cancel_) {
            library_cancel_->store(true, std::memory_order_relaxed);
        }
    }

    void cancel_projection_worker() noexcept {
        if (projection_cancel_) {
            projection_cancel_->store(
                true, std::memory_order_relaxed);
        }
    }

    bool panel_is_visible() const noexcept {
        return m_hWnd && IsWindowVisible() != FALSE;
    }

    static bool media_library_initialized() noexcept {
        try {
            return library_manager_v6::get()->is_initialized();
        } catch (...) {
            // A failed readiness query cannot make a partial get_all_items()
            // snapshot authoritative. on_library_initialized() retries.
            return false;
        }
    }

    void stop_all_timers() noexcept {
        if (!m_hWnd) {
            return;
        }
        KillTimer(k_library_debounce_timer);
        KillTimer(k_library_startup_debounce_timer);
        KillTimer(k_search_debounce_timer);
        KillTimer(k_animation_timer);
        KillTimer(k_artwork_refresh_timer);
        KillTimer(k_interaction_commit_timer);
        KillTimer(k_back_buffer_resize_timer);
        back_buffer_resize_scheduled_ = false;
        KillTimer(k_selection_handoff_timer);
        KillTimer(k_navigation_settle_timer);
        library_debounce_armed_ = false;
        library_startup_debounce_armed_ = false;
        search_debounce_armed_ = false;
        animation_timer_running_ = false;
        animation_timer_interval_ms_ = 0U;
        animation_timer_retry_posted_ = false;
        raster_pacing::reset(raster_animation_cadence_);
        pending_interaction_effects_.cancel();
        pending_selection_handoff_effects_.cancel();
        pending_navigation_settled_effects_.cancel();
    }

    int measure_title_extent(
        std::wstring_view title) noexcept {
        if (!m_hWnd || title.empty() ||
            title.size() >
                static_cast<std::size_t>(
                    std::numeric_limits<INT>::max())) {
            return 0;
        }
        const float font_size =
            visual_style::row_font_size_dip *
            dpi_scale(m_hWnd);
        int extent = gpu_scene_resources_.measure_text_width(
            title, font_size);
        HDC dc = GetDC();
        if (!dc) {
            return extent;
        }
        {
            Gdiplus::Graphics graphics(dc);
            auto* font = font_cache_.get(
                font_size,
                Gdiplus::FontStyleRegular,
                true);
            if (font && font->GetLastStatus() == Gdiplus::Ok) {
                Gdiplus::StringFormat format(
                    Gdiplus::StringFormat::GenericTypographic());
                format.SetFormatFlags(
                    Gdiplus::StringFormatFlagsNoWrap |
                    Gdiplus::StringFormatFlagsMeasureTrailingSpaces);
                Gdiplus::RectF measured{};
                const auto status = graphics.MeasureString(
                    title.data(),
                    static_cast<INT>(title.size()),
                    font,
                    Gdiplus::PointF(0.0F, 0.0F),
                    &format,
                    &measured);
                if (status == Gdiplus::Ok &&
                    std::isfinite(measured.Width)) {
                    extent = std::max(
                        extent,
                        static_cast<int>(std::clamp<long>(
                            std::lround(std::ceil(
                                std::max(0.0F, measured.Width))),
                            0L,
                            static_cast<long>(
                                std::numeric_limits<int>::max()))));
                }
            }
        }
        ReleaseDC(dc);
        return extent;
    }

    struct Columns {
        float left = 0.0f;
        float thumbnail_x = 0.0f;
        float thumbnail_width = 0.0f;
        float artist_x = 0.0f;
        float artist_width = 0.0f;
        float album_x = 0.0f;
        float album_width = 0.0f;
        float year_x = 0.0f;
        float year_width = 0.0f;
        float tracks_x = 0.0f;
        float tracks_width = 0.0f;
    };

    struct MarqueeCandidate {
        table_interaction::MarqueeTarget target{};
        std::wstring_view title{};

        bool valid() const noexcept {
            return target.valid() && !title.empty();
        }
    };

    static int marquee_viewport_extent(float width) noexcept {
        return static_cast<int>(std::clamp<long>(
            std::lround(std::floor(std::max(0.0F, width))),
            0L,
            static_cast<long>(
                std::numeric_limits<int>::max())));
    }

    Gdiplus::RectF visual_row_bounds(
        const Layout& layout,
        std::size_t visual_row) const noexcept {
        if (layout.row_height <= 0.0F ||
            visual_row < first_visible_row_) {
            return {};
        }
        const auto relative = visual_row - first_visible_row_;
        if (relative >= painted_rows(layout)) {
            return {};
        }
        const auto bounds = layout_policy::visible_row_rect(
            layout.policy, relative);
        return {
            static_cast<float>(bounds.x),
            static_cast<float>(bounds.y),
            static_cast<float>(bounds.width),
            static_cast<float>(bounds.height)};
    }

    Gdiplus::RectF track_title_cell(
        const Layout& layout,
        const Columns& columns,
        const Gdiplus::RectF& row_bounds) const noexcept {
        const float scale = dpi_scale(m_hWnd);
        const float number_x =
            row_bounds.X + 20.0F * scale;
        const float title_x = std::max(
            number_x + 30.0F * scale,
            layout.show_artist
                ? columns.artist_x
                : columns.album_x);
        const float duration_x =
            row_bounds.GetRight() -
            58.0F * scale - 13.0F * scale;
        return {
            title_x,
            row_bounds.Y,
            std::max(
                0.0F,
                duration_x - title_x - 12.0F * scale),
            row_bounds.Height};
    }

    MarqueeCandidate marquee_candidate_for_visual_row(
        table_interaction::MarqueeSource source,
        std::size_t visual_row,
        const Layout& layout,
        const Columns& columns) const noexcept {
        MarqueeCandidate candidate;
        if (source ==
                table_interaction::MarqueeSource::none ||
            visual_row == drilldown::no_index ||
            visual_row < first_visible_row_ ||
            visual_row - first_visible_row_ >=
                painted_rows(layout)) {
            return candidate;
        }
        const auto mapped = visual_row_at(visual_row);
        if (!mapped.valid()) {
            return candidate;
        }
        const auto* album =
            album_for_projection(mapped.album);
        if (!album || album->stable_id == 0U) {
            return candidate;
        }

        candidate.target.source = source;
        candidate.target.stable_album_token =
            album->stable_id;
        candidate.target.row = visual_row;
        if (mapped.kind == drilldown::RowKind::album) {
            candidate.target.item =
                table_interaction::MarqueeItem::album;
            candidate.target.viewport_extent_px =
                marquee_viewport_extent(columns.album_width);
            candidate.title = album->album;
            return candidate;
        }

        const auto* runtime =
            runtime_album_for_projection(mapped.album);
        if (!runtime ||
            mapped.track >= runtime->track_rows.size()) {
            return {};
        }
        const auto& track = runtime->track_rows[mapped.track];
        candidate.target.item =
            table_interaction::MarqueeItem::track;
        candidate.target.track_index = mapped.track;
        candidate.target.viewport_extent_px =
            marquee_viewport_extent(
                track_title_cell(
                    layout,
                    columns,
                    visual_row_bounds(layout, visual_row))
                    .Width);
        candidate.title = track.title.empty()
                              ? std::wstring_view(L"Unknown title")
                              : std::wstring_view(track.title);
        return candidate;
    }

    MarqueeCandidate hovered_marquee_candidate(
        const Layout& layout,
        const Columns& columns) const noexcept {
        if (!marquee_pointer_inside_) {
            return {};
        }
        const auto hit = layout_policy::hit_test(
            layout.policy,
            marquee_pointer_position_.x,
            marquee_pointer_position_.y,
            first_visible_row_,
            visual_row_count());
        if (hit.region != layout_policy::HitRegion::row) {
            return {};
        }
        const auto mapped = visual_row_at(hit.row);
        if (!mapped.valid()) {
            return {};
        }
        if (mapped.kind == drilldown::RowKind::album) {
            if (hit.column !=
                layout_policy::ColumnId::album) {
                return {};
            }
        } else if (!contains(
                       track_title_cell(
                           layout,
                           columns,
                           visual_row_bounds(layout, hit.row)),
                       marquee_pointer_position_)) {
            return {};
        }
        return marquee_candidate_for_visual_row(
            table_interaction::MarqueeSource::hovered,
            hit.row,
            layout,
            columns);
    }

    bool same_marquee_candidate(
        const table_interaction::MarqueeTarget& target) const noexcept {
        const auto& current = marquee_state_.target();
        return marquee_state_.active() &&
               current.source == target.source &&
               current.item == target.item &&
               current.stable_album_token ==
                   target.stable_album_token &&
               current.track_index == target.track_index &&
               current.row == target.row &&
               current.viewport_extent_px ==
                   target.viewport_extent_px;
    }

    void refresh_marquee_owner(
        const Layout& layout) noexcept {
        if (!panel_is_visible() || column_dragging_) {
            reset_marquee();
            return;
        }
        const auto columns = calculate_columns(layout);
        const auto hovered =
            hovered_marquee_candidate(layout, columns);
        const auto highlighted =
            marquee_candidate_for_visual_row(
                table_interaction::MarqueeSource::highlighted,
                selected_visual_row(),
                layout,
                columns);
        const auto chosen_target =
            table_interaction::choose_marquee_target(
                hovered.target, highlighted.target);
        const auto* chosen =
            hovered.target.valid()
                ? &hovered
                : highlighted.target.valid()
                      ? &highlighted
                      : nullptr;
        if (chosen && same_marquee_candidate(chosen_target)) {
            return;
        }

        auto resolved = chosen_target;
        if (chosen && chosen->valid()) {
            resolved.text_extent_px =
                measure_title_extent(chosen->title);
        }
        const auto previous_row = marquee_state_.row();
        const bool previous_visual =
            marquee_plan_.animating;
        if (!marquee_state_.resolve(
                resolved, GetTickCount64())) {
            return;
        }
        marquee_plan_ = {};
        if (previous_visual) {
            safe_invalidate_visual_row(
                previous_row, layout);
        }
        update_animation_timer();
    }

    void reset_marquee(
        bool invalidate_previous = true,
        bool reschedule_timer = true) noexcept {
        if (!marquee_state_.active() &&
            !marquee_plan_.eligible) {
            return;
        }
        const auto previous_row = marquee_state_.row();
        const bool had_visual = marquee_plan_.animating;
        marquee_state_.reset();
        marquee_plan_ = {};
        if (invalidate_previous && had_visual) {
            safe_invalidate_visual_row(
                previous_row, current_layout());
        }
        if (reschedule_timer) {
            update_animation_timer();
        }
    }

    void refresh_marquee_plan(
        ULONGLONG now) noexcept {
        const auto previous = marquee_plan_;
        marquee_plan_ = marquee_state_.sample(
            now,
            configuration_.marquee_hover_delay_ms,
            dpi_percent(m_hWnd));
        const bool visual_changed =
            previous.animating != marquee_plan_.animating ||
            std::fabs(
                previous.offset_px -
                marquee_plan_.offset_px) >= 0.01F;
        if (visual_changed) {
            safe_invalidate_visual_row(
                marquee_state_.row(), current_layout());
        }
    }

    bool marquee_animates_row(
        std::size_t visual_row,
        std::uint64_t stable_album_token,
        table_interaction::MarqueeItem item,
        std::size_t track_index =
            table_interaction::no_row) const noexcept {
        return marquee_plan_.animating &&
               marquee_state_.row() == visual_row &&
               marquee_state_.stable_album_token() ==
                   stable_album_token &&
               marquee_state_.item() == item &&
               marquee_state_.track_index() == track_index &&
               marquee_state_.overflow_px() > 0;
    }

    float marquee_text_extent_px(
        float viewport_width) const noexcept {
        return std::max(
            viewport_width,
            viewport_width +
                static_cast<float>(
                    marquee_state_.overflow_px()));
    }

    bool background_animation_active() const noexcept {
        if (background_media_.uses_frame_notifications()) {
            return false;
        }
        return background_policy::should_animate(
            static_cast<std::int32_t>(
                configuration_.background_source),
            background_media_.valid(),
            background_media_.frame_count(),
            configuration_.background_reduced_motion,
            m_hWnd && IsWindowVisible());
    }

    bool start_raster_animation_cadence(
        ULONGLONG now) noexcept {
        const auto frame_count = background_media_.frame_count();
        if (frame_count <= 1U ||
            frame_count > raster_pacing::maximum_frame_count) {
            raster_pacing::reset(raster_animation_cadence_);
            return false;
        }
        return raster_pacing::start(
            raster_animation_cadence_,
            now,
            static_cast<std::uint32_t>(frame_count),
            background_media_.current_frame(),
            [this](std::uint32_t frame) noexcept {
                return background_media_.frame_delay_ms(frame);
            });
    }

    void request_animation_timer_retry_wake() noexcept {
        if (!m_hWnd || animation_timer_retry_posted_) {
            return;
        }
        animation_timer_retry_posted_ = true;
        if (!::PostMessageW(
                m_hWnd,
                k_animation_timer_retry_message,
                0,
                0)) {
            ::InvalidateRect(m_hWnd, nullptr, FALSE);
        }
    }

    void update_animation_timer(
        bool allow_retry_wake = true) noexcept {
        if (!m_hWnd) {
            return;
        }
        const bool temporal_media_active =
            configuration_.background_source ==
                background_policy::SourceMode::custom_raster &&
            !configuration_.background_reduced_motion &&
            IsWindowVisible();
        background_media_.set_active(temporal_media_active);
        if (background_replacement_) {
            background_replacement_->set_active(
                temporal_media_active);
        }
        const bool media_active = background_animation_active();
        const ULONGLONG now = GetTickCount64();
        if (!media_active) {
            raster_pacing::reset(raster_animation_cadence_);
        } else if (!raster_animation_cadence_.active) {
            (void)start_raster_animation_cadence(now);
        }
        UINT desired_interval =
            raster_pacing::timer_interval(
                false,
                media_active,
                now,
                raster_animation_cadence_);
        refresh_marquee_plan(now);
        if (marquee_plan_.next_wake_ms != 0U &&
            IsWindowVisible()) {
            desired_interval =
                desired_interval == 0U
                    ? marquee_plan_.next_wake_ms
                    : std::min<UINT>(
                          desired_interval,
                          marquee_plan_.next_wake_ms);
        }
        if (desired_interval == 0U) {
            if (animation_timer_running_) {
                KillTimer(k_animation_timer);
            }
            animation_timer_running_ = false;
            animation_timer_interval_ms_ = 0U;
            animation_timer_retry_posted_ = false;
            return;
        }
        if (!animation_timer_running_ ||
            animation_timer_interval_ms_ != desired_interval) {
            if (animation_timer_running_) {
                KillTimer(k_animation_timer);
            }
            animation_timer_running_ =
                SetTimer(
                    k_animation_timer,
                    desired_interval,
                    nullptr) != 0U;
            animation_timer_interval_ms_ =
                animation_timer_running_
                    ? desired_interval
                    : 0U;
            if (animation_timer_running_) {
                animation_timer_retry_posted_ = false;
            } else if (allow_retry_wake) {
                request_animation_timer_retry_wake();
            }
        }
    }

    static void retire_background_cache(
        std::unique_ptr<lv::BackgroundRasterCache> value) noexcept {
        if (!value) {
            return;
        }
        try {
            auto retired =
                std::shared_ptr<lv::BackgroundRasterCache>(
                    std::move(value));
            const auto task_guard =
                async_task_manager::g_acquire();
            fb2k::inCpuWorkerThread(
                [retired = std::move(retired),
                 task_guard]() mutable {
                    retired.reset();
                    (void)task_guard;
                });
        } catch (...) {
            // Only worker-launch failure during host teardown can force this
            // bounded cache to retire synchronously.
        }
    }

    static void retire_background_completion(
        BackgroundLoadCompletionPtr completion) noexcept {
        if (!completion) {
            return;
        }
        auto raster =
            std::move(completion->preparation.raster);
        completion.reset();
        retire_background_cache(std::move(raster));
    }

    void retire_background_replacement() noexcept {
        background_replacement_request_.reset();
        retire_background_cache(
            std::move(background_replacement_));
    }

    void clear_background_media_async() noexcept {
        try {
            auto retired =
                std::make_unique<lv::BackgroundRasterCache>();
            background_media_.swap(*retired);
            retire_background_cache(std::move(retired));
        } catch (...) {
            // Allocation failure is already an exceptional low-memory path.
            // Preserve noexcept and release synchronously rather than
            // terminating the foobar2000 process.
            background_media_.clear();
        }
        raster_pacing::reset(raster_animation_cadence_);
    }

    void invalidate_background_requests() noexcept {
        requested_background_generation_ =
            cache_policy::next_generation(
                requested_background_generation_);
        retire_background_replacement();
    }

    bool request_background_load(
        std::wstring path,
        std::string path_utf8,
        bool preserve_previous_on_failure,
        bool commit_selection_on_success) noexcept {
        const auto bridge = async_bridge_;
        if (!m_hWnd || !bridge || path.empty()) {
            return false;
        }
        invalidate_background_requests();
        BackgroundLoadRequest request;
        request.generation =
            requested_background_generation_;
        request.window_epoch = bridge->bound_epoch();
        request.path = std::move(path);
        request.path_utf8 = std::move(path_utf8);
        request.preserve_previous_on_failure =
            preserve_previous_on_failure;
        request.commit_selection_on_success =
            commit_selection_on_success;
        if (schedule_background_preparation(
                bridge, std::move(request))) {
            log_console_diagnostic(
                diagnostics::Event::background_request,
                "scheduled",
                requested_background_generation_);
            return true;
        }
        log_console_diagnostic(
            diagnostics::Event::scheduler_saturated,
            "background-prepare-rejected");
        if (!preserve_previous_on_failure) {
            clear_background_media_async();
        }
        return false;
    }

    bool background_temporal_active() const noexcept {
        return !configuration_.background_reduced_motion &&
               m_hWnd && IsWindowVisible();
    }

    bool background_motion_available() const noexcept {
        return configuration_.background_source ==
                   background_policy::SourceMode::custom_raster &&
               background_media_.valid() &&
               (background_media_.uses_frame_notifications() ||
                background_media_.frame_count() > 1U);
    }

    void commit_background_load(
        BackgroundLoadCompletionPtr completion) noexcept {
        if (!completion) {
            return;
        }
        const auto& request = completion->request;
        const bool latest =
            m_hWnd &&
            request.generation ==
                requested_background_generation_ &&
            async_bridge_ &&
            async_bridge_->accepts_epoch(
                request.window_epoch);
        const bool configuration_matches =
            request.commit_selection_on_success ||
            (configuration_.background_source ==
                 background_policy::SourceMode::custom_raster &&
             configuration_.background_path_utf8 ==
                 request.path_utf8);
        if (!latest || !configuration_matches) {
            retire_background_completion(
                std::move(completion));
            return;
        }

        auto& preparation = completion->preparation;
        if (!preparation.ready()) {
            log_console_diagnostic(
                diagnostics::Event::background_failure,
                "prepare-failed");
            if (!request.preserve_previous_on_failure) {
                clear_background_media_async();
            }
            retire_background_completion(
                std::move(completion));
            update_animation_timer();
            safe_invalidate_rect(current_layout().stage);
            return;
        }

        if (preparation.type ==
                lv::BackgroundMediaType::video) {
            try {
                auto candidate =
                    std::make_unique<
                        lv::BackgroundRasterCache>();
                candidate->set_active(
                    background_temporal_active());
                if (!candidate->start_prepared_video(
                        preparation,
                        m_hWnd,
                        k_background_frame_message)) {
                    log_console_diagnostic(
                        diagnostics::Event::background_failure,
                        "video-start-failed");
                    if (!request.preserve_previous_on_failure) {
                        clear_background_media_async();
                    }
                    retire_background_cache(
                        std::move(candidate));
                    retire_background_completion(
                        std::move(completion));
                    return;
                }
                retire_background_replacement();
                background_replacement_ =
                    std::move(candidate);
                background_replacement_request_ = request;
                log_console_diagnostic(
                    diagnostics::Event::background_commit,
                    "video-poster-pending");
            } catch (...) {
                if (!request.preserve_previous_on_failure) {
                    clear_background_media_async();
                }
            }
            retire_background_completion(
                std::move(completion));
            update_animation_timer();
            safe_invalidate_rect(current_layout().stage);
            return;
        }

        if (!preparation.raster ||
            !preparation.raster->valid()) {
            log_console_diagnostic(
                diagnostics::Event::background_failure,
                "raster-invalid");
            if (!request.preserve_previous_on_failure) {
                clear_background_media_async();
            }
            retire_background_completion(
                std::move(completion));
            return;
        }
        if (request.commit_selection_on_success) {
            try {
                configuration_.background_source =
                    background_policy::SourceMode::custom_raster;
                configuration_.background_path_utf8 =
                    request.path_utf8;
                configuration_.normalize();
                revoke_album_art_backdrop_source_authority();
            } catch (...) {
                log_console_diagnostic(
                    diagnostics::Event::background_failure,
                    "configuration-commit-failed");
                retire_background_completion(
                    std::move(completion));
                return;
            }
        }
        preparation.raster->set_active(
            background_temporal_active());
        background_media_.swap(*preparation.raster);
        auto replaced = std::move(preparation.raster);
        completion.reset();
        retire_background_cache(std::move(replaced));
        raster_pacing::reset(raster_animation_cadence_);
        back_buffer_coherent_ = false;
        update_animation_timer();
        log_console_diagnostic(
            diagnostics::Event::background_commit,
            "raster-published");
        safe_invalidate_rect(current_layout().stage);
    }

    bool settle_background_replacement() noexcept {
        if (!background_replacement_) {
            return false;
        }
        if (background_replacement_->valid()) {
            if (!background_replacement_request_ ||
                background_replacement_request_->generation !=
                    requested_background_generation_) {
                retire_background_replacement();
                return true;
            }
            if (background_replacement_request_
                    ->commit_selection_on_success) {
                try {
                    configuration_.background_source =
                        background_policy::SourceMode::custom_raster;
                configuration_.background_path_utf8 =
                    background_replacement_request_->path_utf8;
                configuration_.normalize();
                revoke_album_art_backdrop_source_authority();
                } catch (...) {
                    log_console_diagnostic(
                        diagnostics::Event::background_failure,
                        "configuration-commit-failed");
                    retire_background_replacement();
                    return true;
                }
            }
            background_media_.swap(
                *background_replacement_);
            background_media_.set_active(
                background_temporal_active());
            retire_background_replacement();
            raster_pacing::reset(raster_animation_cadence_);
            back_buffer_coherent_ = false;
            log_console_diagnostic(
                diagnostics::Event::background_commit,
                "video-poster-published");
            return true;
        }
        if (background_replacement_->failed()) {
            const bool clear_current =
                background_replacement_request_ &&
                !background_replacement_request_
                     ->preserve_previous_on_failure;
            retire_background_replacement();
            if (clear_current) {
                clear_background_media_async();
            }
            log_console_diagnostic(
                diagnostics::Event::background_failure,
                "video-decode-failed");
            return true;
        }
        return false;
    }

    bool consume_background_notification() noexcept {
        if (background_replacement_ &&
            background_replacement_
                ->consume_current_notification()) {
            settle_background_replacement();
            return true;
        }
        return background_media_
            .consume_current_notification();
    }

    void load_configured_background(
        bool preserve_previous_on_failure) noexcept {
        try {
            if (configuration_.background_source !=
                    background_policy::SourceMode::custom_raster ||
                configuration_.background_path_utf8.empty()) {
                invalidate_background_requests();
                clear_background_media_async();
                return;
            }
            if (!m_hWnd) {
                return;
            }
            const auto path = bounded_utf8_to_wide(
                configuration_.background_path_utf8);
            if (!path.empty() &&
                request_background_load(
                    path,
                    configuration_.background_path_utf8,
                    preserve_previous_on_failure,
                    false)) {
                return;
            }
        } catch (...) {
            log_console_diagnostic(
                diagnostics::Event::background_failure,
                "configuration-load-failed");
        }
        if (!preserve_previous_on_failure) {
            invalidate_background_requests();
            clear_background_media_async();
        }
    }

    bool choose_background_media() noexcept {
        try {
            pfc::string8 directory;
            pfc::string8 file;
            const auto configured = bounded_utf8_to_wide(
                configuration_.background_path_utf8);
            const auto separator = configured.find_last_of(L"\\/");
            if (separator != std::wstring::npos) {
                directory = bounded_wide_to_utf8(
                    configured.substr(0U, separator)).c_str();
                file = bounded_wide_to_utf8(
                    configured.substr(separator + 1U)).c_str();
            }

            if (!uGetOpenFileName(
                    *this,
                    "Images, animations, and video|"
                    "*.gif;*.png;*.apng;*.webp;*.jpg;*.jpeg;*.bmp;"
                    "*.tif;*.tiff;*.heic;*.heif;*.hif;*.avif;"
                    "*.mp4;*.m4v;*.mov;*.avi;*.asf;*.wmv;"
                    "*.3g2;*.3gp;*.3gp2;*.3gpp|"
                    "All files (decoded from content)|*.*",
                    0,
                    "",
                    "Choose Library Visualizer background",
                    directory,
                    file,
                    FALSE)) {
                return false;
            }

            const std::string selected(file.c_str());
            const auto path = bounded_utf8_to_wide(selected);
            return !path.empty() &&
                   request_background_load(
                       path,
                       selected,
                       true,
                       true);
        } catch (...) {
            return false;
        }
    }

    bool activate_configured_background() noexcept {
        if (configuration_.background_source ==
                background_policy::SourceMode::custom_raster ||
            configuration_.background_path_utf8.empty()) {
            return false;
        }
        try {
            const auto path = bounded_utf8_to_wide(
                configuration_.background_path_utf8);
            return !path.empty() &&
                   request_background_load(
                       path,
                       configuration_.background_path_utf8,
                       true,
                       true);
        } catch (...) {
            return false;
        }
    }

    BOOL on_erase_background(CDCHandle) noexcept {
        return TRUE;
    }

    LRESULT on_background_frame(
        UINT,
        WPARAM token,
        LPARAM,
        BOOL& handled) noexcept {
        handled = TRUE;
        const auto value = static_cast<UINT_PTR>(token);
        bool handled_notification = false;
        bool stage_composition_changed = false;
        if (background_replacement_ &&
            background_replacement_
                ->acknowledge_notification(value)) {
            handled_notification = true;
            stage_composition_changed = true;
            settle_background_replacement();
        } else if (
            background_media_
                .acknowledge_notification(value)) {
            handled_notification = true;
        }
        if (!handled_notification) {
            return 0;
        }
        raster_pacing::reset(raster_animation_cadence_);
        update_animation_timer();
        if (stage_composition_changed) {
            safe_invalidate_rect(current_layout().stage);
        } else {
            safe_invalidate_media_rect(current_layout().stage);
        }
        return 0;
    }

    void drain_async_recovery() noexcept {
        const auto bridge = async_bridge_;
        if (!bridge) {
            return;
        }
        auto recovered = bridge->take();
        const auto recovery =
            delivery_policy::plan(recovered.failures);

        if (recovered.library) {
            commit_runtime_library(std::move(recovered.library));
        } else if (recovery.library) {
            // Payload parking can only fail during shutdown or exceptional
            // host pressure. Clear the in-flight ownership so a later Media
            // Library callback can retry instead of leaving a permanent
            // "running" sentinel.
            library_job_running_ = false;
            library_cancel_.reset();
            if (m_hWnd) {
                schedule_library_rebuild(false);
            }
        }

        if (recovered.projection) {
            commit_projection_bundle(
                std::move(*recovered.projection));
        } else if (recovery.projection) {
            projection_job_running_ = false;
            projection_cancel_.reset();
            if (m_hWnd) {
                projection_restart_pending_ = true;
                begin_projection_rebuild();
            }
        }

        if (recovered.background) {
            commit_background_load(
                std::move(recovered.background));
        }

        if (recovery.artwork) {
            // The receiver never mutates main-owned cache state. Recovery
            // clears the bounded pending set here, then immediately retries
            // the current visible generation. A full repaint is intentionally
            // reserved for this exceptional path so a resident cache-hit whose
            // notification failed cannot remain visually stranded.
            artwork_cache_.cancel_all();
            schedule_artwork_request_update();
            safe_invalidate();
        }
    }

    LRESULT on_async_delivery(
        UINT,
        WPARAM token,
        LPARAM,
        BOOL& handled) noexcept {
        handled = TRUE;
        const auto bridge = async_bridge_;
        if (!bridge ||
            !bridge->matches(
                m_hWnd, static_cast<UINT_PTR>(token))) {
            return 0;
        }
        drain_async_recovery();
        return 0;
    }

    LRESULT on_animation_timer_retry(
        UINT,
        WPARAM,
        LPARAM,
        BOOL& handled) noexcept {
        handled = TRUE;
        if (!animation_timer_retry_posted_) {
            return 0;
        }
        animation_timer_retry_posted_ = false;
        update_animation_timer(false);
        return 0;
    }

    void log_console_diagnostic(
        diagnostics::Event event,
        const char* state,
        std::uint64_t value =
            std::numeric_limits<std::uint64_t>::max()) noexcept {
        try {
            const auto decision =
                console_diagnostics_policy_.consider(
                    configuration_.console_diagnostics,
                    event,
                    GetTickCount64());
            if (!decision.emit) {
                return;
            }
            pfc::string8 message;
            message
                << "[Library Visualizer] diagnostics event="
                << diagnostics::event_name(event)
                << " state=" << (state ? state : "unknown");
            if (value !=
                std::numeric_limits<std::uint64_t>::max()) {
                message << " value="
                        << static_cast<t_uint64>(value);
            }
            if (decision.suppressed > 0U) {
                message << " suppressed="
                        << decision.suppressed;
            }
            console::print(message);
        } catch (...) {
            // Diagnostics must never affect component behavior.
        }
    }

    void log_console_snapshot() noexcept {
        try {
            const auto gpu_uploads =
                gpu_renderer_.upload_statistics();
            const auto gpu_scene =
                gpu_scene_resources_.statistics();
            const auto frame_pool =
                background_media_.frame_pool_diagnostics();
            pfc::string8 message;
            message
                << "[Library Visualizer] diagnostics snapshot "
                << "automatic="
                << (configuration_.console_diagnostics
                        ? "on"
                        : "off")
                << " library_albums="
                << static_cast<t_uint64>(
                       runtime_library_
                           ? runtime_library_->albums.size()
                           : 0U)
                << " projected_albums="
                << static_cast<t_uint64>(projection_count())
                << " selected="
                << (selected_row_ == lv::no_album
                        ? "none"
                        : "present")
                << " background_type="
                << static_cast<int>(
                       background_media_.media_type())
                << " background_valid="
                << (background_media_.valid() ? 1 : 0)
                << " background_candidate="
                << (background_replacement_ ? 1 : 0)
                << " library_job="
                << (library_job_running_ ? 1 : 0)
                << " projection_job="
                << (projection_job_running_ ? 1 : 0)
                << " renderer="
                << gpu_backend_state()
                << " gpu_cache_count="
                << static_cast<t_uint64>(
                       gpu_renderer_.cached_bitmap_count())
                << " gpu_bitmap_creates="
                << static_cast<t_uint64>(
                       gpu_uploads.bitmap_creates)
                << " gpu_bitmap_updates="
                << static_cast<t_uint64>(
                       gpu_uploads.bitmap_updates)
                << " gpu_uploaded_bytes="
                << static_cast<t_uint64>(
                       gpu_uploads.uploaded_bytes)
                << " gpu_target_resource_creates="
                << static_cast<t_uint64>(
                       gpu_scene.target_resource_creates)
                << " gpu_text_format_creates="
                << static_cast<t_uint64>(
                       gpu_scene.text_format_creates)
                << " gpu_native_primitive_draws="
                << static_cast<t_uint64>(
                       gpu_scene.primitive_draws)
                << " gpu_directwrite_draws="
                << static_cast<t_uint64>(
                       gpu_scene.text_draws)
                << " video_pool_slots_allocated="
                << static_cast<t_uint64>(
                       frame_pool.slot_allocations)
                << " video_pool_slot_reuses="
                << static_cast<t_uint64>(
                       frame_pool.slot_reuses)
                << " video_pool_buffer_allocations="
                << static_cast<t_uint64>(
                       frame_pool.buffer_allocations)
                << " video_pool_buffer_reuses="
                << static_cast<t_uint64>(
                       frame_pool.buffer_reuses)
                << " video_pool_bitmap_allocations="
                << static_cast<t_uint64>(
                       frame_pool.bitmap_allocations)
                << " video_pool_bitmap_reuses="
                << static_cast<t_uint64>(
                       frame_pool.bitmap_reuses)
                << " video_pool_live="
                << static_cast<t_uint64>(
                       frame_pool.live_slots)
                << " video_pool_high_water="
                << static_cast<t_uint64>(
                       frame_pool.live_high_water)
                << " video_pool_exhaustion_drops="
                << static_cast<t_uint64>(
                       frame_pool.exhaustion_drops);
            console::print(message);
        } catch (...) {
        }
    }

    const char* gpu_backend_state() const noexcept {
        switch (gpu_renderer_.backend()) {
        case GpuRenderBackend::hardware:
            return "hardware";
        case GpuRenderBackend::software_fallback:
            return "software-fallback";
        case GpuRenderBackend::unavailable:
        default:
            return "unavailable";
        }
    }

    void safe_invalidate() noexcept {
        if (m_hWnd && IsWindowVisible()) {
            InvalidateRect(nullptr, FALSE);
        }
    }

    void safe_invalidate_rect(
        const Gdiplus::RectF& bounds) noexcept {
        if (!m_hWnd || !IsWindowVisible() ||
            bounds.Width <= 0.0f || bounds.Height <= 0.0f) {
            return;
        }
        RECT dirty{
            static_cast<LONG>(std::floor(bounds.X)),
            static_cast<LONG>(std::floor(bounds.Y)),
            static_cast<LONG>(std::ceil(
                bounds.X + bounds.Width)),
            static_cast<LONG>(std::ceil(
                bounds.Y + bounds.Height))};
        InvalidateRect(&dirty, FALSE);
    }

    void safe_invalidate_media_rect(
        const Gdiplus::RectF& bounds) noexcept {
        // Decoder publication changes only the Direct2D media layer. Stable
        // stage/chrome pixels keep their GPU upload and are not redrawn.
        if (!m_hWnd || !IsWindowVisible() ||
            bounds.Width <= 0.0F ||
            bounds.Height <= 0.0F) {
            return;
        }
        RECT dirty{
            static_cast<LONG>(std::floor(bounds.X)),
            static_cast<LONG>(std::floor(bounds.Y)),
            static_cast<LONG>(std::ceil(bounds.GetRight())),
            static_cast<LONG>(std::ceil(bounds.GetBottom()))};
        InvalidateRect(&dirty, FALSE);
    }

    void safe_invalidate_visual_row(
        std::size_t visual_row,
        const Layout& layout) noexcept {
        if (visual_row == interaction::no_row ||
            visual_row < first_visible_row_ ||
            layout.row_height <= 0.0f) {
            return;
        }
        const auto relative = visual_row - first_visible_row_;
        if (relative >= painted_rows(layout)) {
            return;
        }
        safe_invalidate_rect(visual_row_bounds(layout, visual_row));
    }

    void apply_menu_effects(
        menu_policy::Effects effects) noexcept {
        if (menu_policy::empty(effects)) {
            return;
        }
        if (effects.reset_marquee ||
            effects.invalidation ==
                menu_policy::Invalidation::table ||
            effects.invalidation ==
                menu_policy::Invalidation::full) {
            reset_marquee();
        }
        if (effects.reveal_selection) {
            reveal_selected(current_layout());
        }
        if (effects.advance_artwork_generation) {
            view_generation_ =
                cache_policy::next_generation(view_generation_);
        }
        if (effects.schedule_artwork) {
            schedule_artwork_request_update();
        }
        if (effects.update_animation_timer) {
            update_animation_timer();
        }
        if (effects.invalidation ==
            menu_policy::Invalidation::full) {
            splitter_artwork_fallback_active_ = false;
            synchronize_mosaic_window(current_layout());
        }
        switch (effects.invalidation) {
        case menu_policy::Invalidation::stage:
            safe_invalidate_rect(current_layout().stage);
            break;
        case menu_policy::Invalidation::table: {
            const auto layout = current_layout();
            safe_invalidate_rect(layout.column_header);
            safe_invalidate_rect(layout.rows);
            break;
        }
        case menu_policy::Invalidation::full:
            safe_invalidate();
            break;
        case menu_policy::Invalidation::none:
        default:
            break;
        }
        if (effects.reset_marquee ||
            effects.invalidation ==
                menu_policy::Invalidation::table ||
            effects.invalidation ==
                menu_policy::Invalidation::full) {
            schedule_interaction_commit(
                interaction::DeferredEffect::
                    refresh_marquee_owner);
        }
    }

    void invalidate_interaction_rows(
        const interaction::DirtyRows& dirty) noexcept {
        if (dirty.empty()) {
            return;
        }
        const auto layout = current_layout();
        safe_invalidate_visual_row(dirty.begin, layout);
        if (dirty.end != dirty.begin) {
            safe_invalidate_visual_row(dirty.end, layout);
        }
    }

    void apply_interaction_batch(
        const interaction::EffectBatch& batch) noexcept {
        if (batch.empty()) {
            return;
        }
        const bool repaint_full_layout =
            interaction::has_effect(
                batch.effects,
                interaction::DeferredEffect::
                    repaint_full_layout);
        if (interaction::has_effect(
                batch.effects,
                interaction::DeferredEffect::
                    refresh_marquee_owner)) {
            refresh_marquee_owner(current_layout());
        }
        if (interaction::has_effect(
                batch.effects,
                interaction::DeferredEffect::refresh_palette)) {
            recompute_selected_palette();
        }
        if (interaction::has_effect(
                batch.effects,
                interaction::DeferredEffect::
                    refresh_artwork_requests)) {
            schedule_artwork_request_update();
        }
        if (repaint_full_layout) {
            safe_invalidate();
            return;
        }
        if (interaction::has_effect(
                batch.effects,
                interaction::DeferredEffect::repaint_stage)) {
            safe_invalidate_rect(current_layout().stage);
        }
        if (interaction::has_effect(
                batch.effects,
                interaction::DeferredEffect::repaint_table)) {
            const auto layout = current_layout();
            safe_invalidate_rect(layout.column_header);
            safe_invalidate_rect(layout.rows);
        }
        if (interaction::has_effect(
                batch.effects,
                interaction::DeferredEffect::repaint_toolbar)) {
            safe_invalidate_rect(current_layout().toolbar);
        }
        if (interaction::has_effect(
                batch.effects,
                interaction::DeferredEffect::repaint_row_viewport)) {
            safe_invalidate_rect(current_layout().rows);
        } else if (interaction::has_effect(
                batch.effects,
                interaction::DeferredEffect::repaint_rows)) {
            invalidate_interaction_rows(batch.dirty_rows);
        }
    }

    void apply_settled_navigation_batch(
        const interaction::EffectBatch& batch) noexcept {
        if (batch.empty()) {
            return;
        }
        if (interaction::has_effect(
                batch.effects,
                interaction::DeferredEffect::refresh_palette)) {
            recompute_selected_palette();
        }
        if (interaction::has_effect(
                batch.effects,
                interaction::DeferredEffect::
                    refresh_artwork_requests)) {
            // The trailing debounce already bounded this work to the final
            // target, so execute the one request batch directly instead of
            // adding another frame timer.
            update_artwork_requests();
        }
    }

    void apply_selection_handoff_batch(
        const interaction::EffectBatch& batch) noexcept {
        if (interaction::has_effect(
                batch.effects,
                interaction::DeferredEffect::
                    request_selected_artwork)) {
            request_selected_stage_artwork();
        }
        if (interaction::has_effect(
                batch.effects,
                interaction::DeferredEffect::publish_selection)) {
            publish_selected_album();
        }
    }

    void schedule_interaction_commit(
        interaction::DeferredEffect effects,
        std::size_t previous_visual_row = interaction::no_row,
        std::size_t current_visual_row = interaction::no_row) noexcept {
        if (!m_hWnd) {
            return;
        }
        if (!pending_interaction_effects_.note(
                effects,
                previous_visual_row,
                current_visual_row)) {
            return;
        }
        const bool timer_armed =
            SetTimer(
                k_interaction_commit_timer,
                k_interaction_commit_ms,
                nullptr) != 0;
        if (!timer_armed) {
            // Failing to arm a timer may cost one synchronous commit, but it
            // must never leave selection hand-off or artwork permanently stale.
            apply_interaction_batch(
                pending_interaction_effects_.consume());
        }
    }

    void schedule_navigation_settled_commit(
        interaction::DeferredEffect effects) noexcept {
        if (!m_hWnd) {
            return;
        }
        const auto handoff_effects =
            interaction::fixed_handoff_effects(effects);
        if (handoff_effects != interaction::DeferredEffect::none &&
            pending_selection_handoff_effects_.note(
                handoff_effects)) {
            // Unlike SetTimer calls for the trailing heavy-work debounce, this
            // call occurs only on the empty-to-pending edge. Further input
            // updates the latest target without moving the 64 ms deadline.
            const bool timer_armed =
                SetTimer(
                    k_selection_handoff_timer,
                    k_selection_handoff_ms,
                    nullptr) != 0;
            if (!timer_armed) {
                apply_selection_handoff_batch(
                    pending_selection_handoff_effects_.consume());
            }
        }
        effects = interaction::without_effect(
            effects,
            handoff_effects);
        if (!pending_navigation_settled_effects_.note(effects)) {
            return;
        }
        // Reusing this timer ID intentionally moves the deadline. Heavy work
        // runs once only after the newest authoritative selection has been
        // quiet for the policy interval.
        const bool timer_armed =
            SetTimer(
                k_navigation_settle_timer,
                k_navigation_settle_ms,
                nullptr) != 0;
        if (!timer_armed) {
            apply_settled_navigation_batch(
                pending_navigation_settled_effects_.consume());
        }
    }

    bool in_layout_edit_mode() const noexcept {
        try {
            return m_callback.is_valid() &&
                   m_callback->is_edit_mode_enabled();
        } catch (...) {
            return false;
        }
    }

    bool request_focus() noexcept {
        if (in_layout_edit_mode()) {
            if (m_callback.is_valid()) {
                m_callback->request_replace(this);
            }
            return false;
        }
        try {
            if (!m_callback.is_valid() ||
                m_callback->request_activation(this)) {
                SetFocus();
            }
        } catch (...) {
            SetFocus();
        }
        return GetFocus() == m_hWnd;
    }

    void on_set_focus(CWindow) noexcept {
        try {
            selection_holder_ =
                ui_selection_manager::get()->acquire();
        } catch (...) {
            selection_holder_.release();
        }
        if (lv::selection_handoff_policy::should_republish_on_focus(
                selection_holder_.is_valid(),
                selected_row_ != lv::no_album)) {
            publish_selected_album();
        }
        safe_invalidate();
    }

    void on_kill_focus(CWindow) noexcept {
        if (pending_selection_handoff_effects_.pending()) {
            KillTimer(k_selection_handoff_timer);
            // Flush the newest complete album while this viewer still owns
            // the SDK selection holder.
            apply_selection_handoff_batch(
                pending_selection_handoff_effects_.consume());
        }
        selection_holder_.release();
        search_has_focus_ = false;
        safe_invalidate();
    }

    void apply_artwork_budget() noexcept {
        const auto megabytes = static_cast<std::uint64_t>(
            std::clamp(
                configuration_.artwork_cache_megabytes,
                lv::configuration_policy::artwork_cache_megabytes.minimum,
                lv::configuration_policy::artwork_cache_megabytes.maximum));
        artwork_cache_.set_budget(
            megabytes * cache_policy::bytes_per_mebibyte,
            static_cast<std::size_t>(
                std::max(8, configuration_.artwork_cache_entries)));
    }

    void cancel_library_rebuild_timers() noexcept {
        if (m_hWnd) {
            KillTimer(k_library_debounce_timer);
            KillTimer(k_library_startup_debounce_timer);
        }
        library_debounce_armed_ = false;
        library_startup_debounce_armed_ = false;
    }

    void defer_library_rebuild(
        bool preserve_startup_delay) noexcept {
        library_rebuild_deferred_ = true;
        library_startup_rebuild_deferred_ =
            preserve_startup_delay;
        cancel_library_rebuild_timers();
        if (library_job_running_ && !rebuild_after_job_) {
            rebuild_after_job_ = true;
            requested_library_generation_ =
                cache_policy::next_generation(
                    requested_library_generation_);
            cancel_library_worker();
        }
    }

    void schedule_startup_library_rebuild() noexcept {
        if (!m_hWnd) {
            return;
        }
        const auto admission =
            interaction::plan_library_rebuild(
                media_library_initialized(),
                interaction::LibraryRebuildCause::startup);
        if (!admission.may_snapshot()) {
            defer_library_rebuild(true);
            return;
        }
        if (!panel_is_visible()) {
            defer_library_rebuild(true);
            return;
        }
        library_rebuild_deferred_ = false;
        library_startup_rebuild_deferred_ = false;
        // A real mutation already owns an earlier 280 ms deadline. Do not
        // replace it with the deliberately slower cold-start deadline.
        if (library_debounce_armed_ ||
            library_startup_debounce_armed_) {
            return;
        }
        library_startup_debounce_armed_ =
            SetTimer(
                k_library_startup_debounce_timer,
                admission.delay_ms,
                nullptr) != 0U;
        if (!library_startup_debounce_armed_) {
            begin_library_rebuild();
        }
    }

    void schedule_library_rebuild(bool immediate = false) noexcept {
        if (!m_hWnd) {
            return;
        }
        const auto admission =
            interaction::plan_library_rebuild(
                media_library_initialized(),
                interaction::LibraryRebuildCause::mutation);
        if (!admission.may_snapshot()) {
            // Startup item batches are not an authoritative library. Keep
            // the last coherent projection/artwork until initialization
            // finishes, then let its dedicated callback schedule one scan.
            defer_library_rebuild(true);
            return;
        }
        if (!panel_is_visible()) {
            defer_library_rebuild(false);
            return;
        }
        library_rebuild_deferred_ = false;
        library_startup_rebuild_deferred_ = false;
        // A concrete library mutation must not inherit the cold-start delay.
        cancel_library_rebuild_timers();
        if (immediate) {
            begin_library_rebuild();
            return;
        }
        library_debounce_armed_ =
            SetTimer(
                k_library_debounce_timer,
                admission.delay_ms,
                nullptr) != 0U;
        if (!library_debounce_armed_) {
            begin_library_rebuild();
        }
    }

    void begin_library_rebuild(
        bool preserve_startup_delay = false) noexcept {
        if (!m_hWnd) {
            rebuild_after_job_ = false;
            return;
        }
        cancel_library_rebuild_timers();
        if (!media_library_initialized()) {
            defer_library_rebuild(true);
            return;
        }
        if (!panel_is_visible()) {
            library_rebuild_deferred_ = true;
            library_startup_rebuild_deferred_ =
                preserve_startup_delay;
            return;
        }
        library_rebuild_deferred_ = false;
        library_startup_rebuild_deferred_ = false;
        if (library_job_running_) {
            rebuild_after_job_ = true;
            requested_library_generation_ =
                cache_policy::next_generation(
                    requested_library_generation_);
            cancel_library_worker();
            return;
        }

        try {
            metadb_handle_list all_items;
            library_manager_v6::get()->get_all_items(all_items);

            requested_library_generation_ =
                cache_policy::next_generation(
                    requested_library_generation_);
             const auto generation = requested_library_generation_;
             const std::weak_ptr<AsyncBridge> bridge = async_bridge_;
             const auto bridge_epoch =
                 async_bridge_
                     ? async_bridge_->bound_epoch()
                     : 0U;
            const auto cancel =
                std::make_shared<std::atomic_bool>(false);
            const auto task_guard =
                async_task_manager::g_acquire();
            cancel_library_worker();
            library_cancel_ = cancel;
            library_job_running_ = true;
            log_console_diagnostic(
                diagnostics::Event::library_rebuild,
                "started",
                all_items.get_count());
            safe_invalidate();

            fb2k::inCpuWorkerThread(
                [bridge,
                 bridge_epoch,
                 generation,
                  handles = std::move(all_items),
                  cancel,
                  task_guard]() mutable {
                     auto result =
                        lv::build_runtime_library(
                             handles, generation, cancel.get());
                     try {
                         fb2k::inMainThread(
                            [bridge, bridge_epoch, result]() mutable {
                                 const auto owner = bridge.lock();
                                 if (owner &&
                                     owner->accepts_epoch(
                                         bridge_epoch) &&
                                     owner->commit_library) {
                                     owner->commit_library(
                                         std::move(result));
                                 } else {
                                     retire_library_state(
                                         std::move(result), {});
                                 }
                             });
                     } catch (...) {
                         const auto owner = bridge.lock();
                         if (owner) {
                             owner->park_library(
                                 std::move(result),
                                 bridge_epoch);
                         }
                     }
                     (void)task_guard;
                 });
        } catch (...) {
            library_job_running_ = false;
            safe_invalidate();
        }
    }

    static void retire_library_state(
        std::shared_ptr<const lv::RuntimeLibrary> runtime,
        std::shared_ptr<const lv::ProjectionBundle>
            projection) noexcept {
        if (!runtime && !projection) {
            return;
        }
        try {
            const auto task_guard =
                async_task_manager::g_acquire();
            fb2k::inCpuWorkerThread(
                [runtime = std::move(runtime),
                  projection = std::move(projection),
                  task_guard]() mutable {
                    runtime.reset();
                    projection.reset();
                    (void)task_guard;
                });
        } catch (...) {
            // Allocation or shutdown can force bounded retirement to happen
            // synchronously as the captured values leave this function.
        }
    }

    static void retire_async_fallbacks(
        AsyncFallbackBatch values) noexcept {
        if (!values.library && !values.projection &&
            !values.background) {
            return;
        }
        try {
            const auto task_guard =
                async_task_manager::g_acquire();
            fb2k::inCpuWorkerThread(
                [values = std::move(values),
                 task_guard]() mutable {
                    values.library.reset();
                    if (values.projection) {
                        values.projection->runtime.reset();
                        values.projection->bundle.reset();
                        values.projection.reset();
                    }
                    values.background.reset();
                    (void)task_guard;
                });
        } catch (...) {
            // Only worker-launch failure during host shutdown can force these
            // bounded shared owners to retire on the current thread.
        }
    }

    void commit_runtime_library(
        std::shared_ptr<const lv::RuntimeLibrary> value) noexcept {
        library_job_running_ = false;
        library_cancel_.reset();
        if (!m_hWnd) {
            rebuild_after_job_ = false;
            retire_library_state(std::move(value), {});
            return;
        }
        if (!value ||
            value->generation != requested_library_generation_) {
            retire_library_state(std::move(value), {});
            if (rebuild_after_job_) {
                rebuild_after_job_ = false;
                begin_library_rebuild();
            }
            return;
        }

        if (!value->snapshot || value->report.failed ||
            !value->track_to_runtime.current_for(value->generation)) {
            library_refresh_unavailable_ =
                lv::runtime_policy::refresh_unavailable_after_build(
                    library_refresh_unavailable_, true);
            log_console_diagnostic(
                diagnostics::Event::library_commit,
                value->report.truncated ? "capacity-rejected" : "failed",
                value->report.input_count);
            // Keep the last coherent snapshot on allocation/metadata failure.
            // A transient refresh must never blank or corrupt a working panel.
            safe_invalidate();
            if (rebuild_after_job_) {
                rebuild_after_job_ = false;
                schedule_library_rebuild(false);
            }
            retire_library_state(std::move(value), {});
            return;
        }

        log_console_diagnostic(
            diagnostics::Event::library_commit,
            "accepted",
            value->albums.size());
        // The new-library projection consumes the latest view and search
        // state, so any hidden debounce/projection marker is subsumed by
        // this one authoritative request.
        search_debounce_deferred_ = false;
        projection_rebuild_deferred_ = false;
        request_projection_rebuild(
            std::move(value), false, true);

        if (rebuild_after_job_) {
            rebuild_after_job_ = false;
            schedule_library_rebuild(false);
        }
    }

    void invalidate_projection_worker_for_debounce() noexcept {
        requested_projection_generation_ =
            cache_policy::next_generation(
                requested_projection_generation_);
        projection_restart_pending_ = false;
        cancel_projection_worker();
    }

    void request_current_projection_rebuild(
        bool preserve_selection) noexcept {
        auto target = pending_projection_runtime_
                          ? pending_projection_runtime_
                          : runtime_library_;
        const bool library_commit =
            pending_projection_runtime_ &&
            pending_projection_library_commit_;
        request_projection_rebuild(
            std::move(target),
            preserve_selection,
            library_commit);
    }

    void request_projection_rebuild(
        std::shared_ptr<const lv::RuntimeLibrary> runtime,
        bool preserve_selection,
        bool library_commit) noexcept {
        if (!m_hWnd || !runtime || !runtime->snapshot ||
            runtime->report.failed) {
            return;
        }

        pending_projection_runtime_ = std::move(runtime);
        pending_projection_preserve_selection_ =
            library_commit ? false : preserve_selection;
        pending_projection_library_commit_ = library_commit;
        const auto schedule = lv::plan_projection_request(
            requested_projection_generation_,
            projection_job_running_);
        requested_projection_generation_ = schedule.generation;
        projection_restart_pending_ =
            schedule.restart_after_completion;
        if (schedule.cancel_running) {
            cancel_projection_worker();
            return;
        }
        if (schedule.start_now) {
            const auto cached_full =
                projection_bundle_
                    ? projection_bundle_->full_state
                    : std::shared_ptr<const lv::FullProjectionState>{};
            const bool can_publish_cached_full =
                panel_is_visible() &&
                !library_commit &&
                lv::interaction_performance_policy::
                    normalized_query_empty(search_text_) &&
                cached_full &&
                cached_full->snapshot ==
                    pending_projection_runtime_->snapshot &&
                cached_full->view_mode ==
                    configuration_.view_mode &&
                cached_full->direction ==
                    configuration_.sort_direction;
            if (can_publish_cached_full) {
                auto bundle = lv::build_projection_bundle(
                    cached_full,
                    requested_projection_generation_,
                    search_text_);
                if (bundle) {
                    ProjectionCompletion completion{
                        requested_projection_generation_,
                        pending_projection_runtime_,
                        std::move(bundle),
                        pending_projection_preserve_selection_};
                    commit_projection_bundle(
                        std::move(completion));
                    return;
                }
            }
            if (panel_is_visible()) {
                projection_rebuild_deferred_ = false;
                begin_projection_rebuild();
            } else {
                projection_rebuild_deferred_ = true;
            }
        }
    }

    void begin_projection_rebuild() noexcept {
        if (!m_hWnd || projection_job_running_) {
            return;
        }
        if (!panel_is_visible()) {
            projection_rebuild_deferred_ = true;
            return;
        }
        projection_rebuild_deferred_ = false;
        const auto runtime = pending_projection_runtime_
                                 ? pending_projection_runtime_
                                 : runtime_library_;
        if (!runtime || !runtime->snapshot) {
            return;
        }

        try {
            const auto generation =
                requested_projection_generation_;
            const auto view_mode = configuration_.view_mode;
            const auto direction = configuration_.sort_direction;
            auto search_text = search_text_;
            const bool preserve_selection =
                pending_projection_preserve_selection_;
            const auto reusable_full_state =
                !pending_projection_library_commit_ &&
                        projection_bundle_ &&
                        projection_bundle_->full_state &&
                        projection_bundle_->full_state->snapshot ==
                            runtime->snapshot &&
                        projection_bundle_->full_state->view_mode ==
                            view_mode &&
                        projection_bundle_->full_state->direction ==
                            direction
                    ? projection_bundle_->full_state
                    : std::shared_ptr<const
                          lv::FullProjectionState>{};
            const auto cancel =
                std::make_shared<std::atomic_bool>(false);
            const std::weak_ptr<AsyncBridge> bridge = async_bridge_;
            const auto bridge_epoch =
                async_bridge_
                    ? async_bridge_->bound_epoch()
                    : 0U;
            const auto task_guard =
                async_task_manager::g_acquire();
            cancel_projection_worker();
            projection_cancel_ = cancel;
            projection_job_running_ = true;
            projection_restart_pending_ = false;

            fb2k::inCpuWorkerThread(
                [bridge,
                 bridge_epoch,
                 generation,
                 runtime,
                 view_mode,
                 direction,
                 reusable_full_state,
                 search_text = std::move(search_text),
                 preserve_selection,
                 cancel,
                 task_guard]() mutable {
                    auto full_state = reusable_full_state;
                    if (!full_state) {
                        full_state =
                            lv::build_full_projection_state(
                                runtime->snapshot,
                                view_mode,
                                direction,
                                cancel.get());
                    }
                    auto bundle = lv::build_projection_bundle(
                        std::move(full_state),
                        generation,
                        std::move(search_text),
                        cancel.get());
                    ProjectionCompletion completion{
                        generation,
                        runtime,
                        std::move(bundle),
                        preserve_selection};
                    try {
                        fb2k::inMainThread(
                            [bridge,
                             bridge_epoch,
                             completion]() mutable {
                                const auto owner = bridge.lock();
                                if (owner &&
                                    owner->accepts_epoch(
                                        bridge_epoch) &&
                                    owner->commit_projection) {
                                    owner->commit_projection(
                                        std::move(completion));
                                } else {
                                    retire_library_state(
                                        std::move(
                                            completion.runtime),
                                        std::move(
                                            completion.bundle));
                                }
                            });
                    } catch (...) {
                        const auto owner = bridge.lock();
                        if (owner) {
                            owner->park_projection(
                                std::move(completion),
                                bridge_epoch);
                        }
                    }
                    (void)task_guard;
                });
        } catch (...) {
            projection_job_running_ = false;
            projection_cancel_.reset();
            projection_restart_pending_ = false;
        }
    }

    void commit_projection_bundle(
        ProjectionCompletion completion) noexcept {
        projection_job_running_ = false;
        projection_cancel_.reset();
        if (!m_hWnd) {
            projection_restart_pending_ = false;
            pending_projection_runtime_.reset();
            retire_library_state(
                std::move(completion.runtime),
                std::move(completion.bundle));
            return;
        }

        const bool current =
            lv::can_publish_projection(
                completion.generation,
                requested_projection_generation_,
                m_hWnd != nullptr,
                completion.bundle != nullptr) &&
            completion.bundle->generation ==
                completion.generation &&
            completion.runtime &&
            completion.runtime->snapshot ==
                completion.bundle->snapshot() &&
            completion.bundle->view_mode() ==
                configuration_.view_mode &&
            completion.bundle->direction() ==
                configuration_.sort_direction &&
            completion.bundle->search_text == search_text_;

        if (current) {
            reset_marquee();
            const auto old_library_generation =
                runtime_library_ ? runtime_library_->generation : 0U;
            const auto incoming_library_generation =
                completion.runtime
                    ? completion.runtime->generation
                    : 0U;
            if (old_library_generation != incoming_library_generation) {
                clear_coherent_single_cover();
            }
            const auto old_token =
                completion.preserve_selection
                    ? selected_token()
                    : 0U;
            auto retired_runtime = std::move(runtime_library_);
            auto retired_projection = std::move(projection_bundle_);

            runtime_library_ = std::move(completion.runtime);
            projection_bundle_ = std::move(completion.bundle);
            library_refresh_unavailable_ =
                lv::runtime_policy::refresh_unavailable_after_publish(
                    library_refresh_unavailable_,
                    runtime_library_->generation,
                    requested_library_generation_);
            log_console_diagnostic(
                diagnostics::Event::projection_commit,
                "accepted",
                projection_bundle_->active_projection()
                    .album_indices.size());
            pending_projection_runtime_.reset();
            pending_projection_library_commit_ = false;
            pending_projection_preserve_selection_ = true;

            const auto& token_index =
                active_projection_token_index();
            const auto indexed = token_index.find(old_token);
            selected_row_ =
                indexed == token_index.end()
                    ? lv::no_album
                    : indexed->second;
            first_visible_row_ = 0U;
            collapse_drilldown();

            if (!projection_bundle_->filtered &&
                search_anchor_active_) {
                const auto anchor_match =
                    search_anchor_.album_token == 0U
                        ? lv::no_album
                        : find_projection_by_token(
                              search_anchor_.album_token);
                const auto layout = current_layout();
                const auto restored =
                    interaction::restore_full_projection(
                        search_anchor_,
                        anchor_match,
                        projection_count(),
                        visible_rows(layout));
                selected_row_ = restored.selected_row;
                first_visible_row_ =
                    restored.first_visible_row;
                if (restored.restore_expanded &&
                    selected_row_ != lv::no_album) {
                    const auto* runtime =
                        runtime_album_for_projection(selected_row_);
                    const auto track_count =
                        runtime ? runtime->track_rows.size() : 0U;
                    drilldown_state_ = drilldown::expand(
                        selected_row_,
                        projection_count(),
                        track_count);
                    if (drilldown::is_expanded(
                            drilldown_state_,
                            projection_count()) &&
                        restored.focused_track < track_count) {
                        drilldown_state_.focused_track =
                            restored.focused_track;
                    }
                }
                reveal_selected(layout);
                search_anchor_ = {};
                search_anchor_active_ = false;
            }

            render_state_.mode = configuration_.render_mode;
            render_state_.focused_album = selected_row_;
            render_state_ = mode_state::normalize(
                render_state_, projection_count());
            selected_row_ = render_state_.focused_album;
            mosaic_window_first_ = lv::no_album;
            synchronize_mosaic_window(current_layout());
            reveal_selected(current_layout());
            view_generation_ =
                cache_policy::next_generation(view_generation_);
            // Preserve useful pending decodes across search, sort and
            // view-only projections. The cache policy cancels them only when
            // the immutable library generation actually changes.
            artwork_cache_.advance_generation(
                runtime_library_
                    ? runtime_library_->generation
                    : 0U,
                view_generation_);
            recompute_selected_palette();
            apply_external_follow_target();
            synchronize_album_art_backdrop_target();
            schedule_interaction_commit(
                interaction::DeferredEffect::
                    refresh_marquee_owner);
            schedule_artwork_request_update();
            safe_invalidate();
            retire_library_state(
                std::move(retired_runtime),
                std::move(retired_projection));
        } else if (
            completion.generation ==
            requested_projection_generation_) {
            // Failed QueryResult objects and incomplete token maps are never
            // published. Restore the visible bundle's query text after a
            // failed asynchronous clear so field and rows stay coherent.
            if (projection_bundle_ &&
                projection_bundle_->search_text != search_text_) {
                search_text_ = projection_bundle_->search_text;
            }
            pending_projection_runtime_.reset();
            pending_projection_library_commit_ = false;
            safe_invalidate();
        }

        if (!current) {
            retire_library_state(
                std::move(completion.runtime),
                std::move(completion.bundle));
        }
        if (projection_restart_pending_) {
            if (panel_is_visible()) {
                begin_projection_rebuild();
            } else {
                projection_rebuild_deferred_ = true;
            }
        }
    }

    std::size_t runtime_index_for_track(
        const metadb_handle_ptr& track) const noexcept {
        if (!track.is_valid() || !runtime_library_ ||
            !runtime_library_->track_to_runtime.current_for(
                runtime_library_->generation)) {
            return lv::no_album;
        }
        return runtime_library_->track_to_runtime.find(
            reinterpret_cast<std::uintptr_t>(track.get_ptr()));
    }

    const lv::RuntimeAlbum* runtime_album_for_snapshot(
        std::size_t snapshot_index) const noexcept {
        if (!runtime_library_ || !runtime_library_->snapshot) {
            return nullptr;
        }
        const auto* record =
            runtime_library_->snapshot->album(snapshot_index);
        if (!record) {
            return nullptr;
        }
        const auto found =
            runtime_library_->token_to_runtime.find(record->stable_id);
        return found == runtime_library_->token_to_runtime.end() ||
                       found->second >= runtime_library_->albums.size()
                   ? nullptr
                   : &runtime_library_->albums[found->second];
    }

    const lv::AlbumRecord* album_for_projection(
        std::size_t row) const noexcept {
        const auto& projection = active_projection();
        if (!runtime_library_ || !runtime_library_->snapshot ||
            row >= projection.album_indices.size()) {
            return nullptr;
        }
        return runtime_library_->snapshot->album(
            projection.album_indices[row]);
    }

    const lv::RuntimeAlbum* runtime_album_for_projection(
        std::size_t row) const noexcept {
        const auto& projection = active_projection();
        if (row >= projection.album_indices.size()) {
            return nullptr;
        }
        return runtime_album_for_snapshot(
            projection.album_indices[row]);
    }

    std::size_t projection_count() const noexcept {
        return active_projection().album_indices.size();
    }

    std::size_t expanded_track_count() const noexcept {
        if (drilldown_state_.expanded_album >= projection_count()) {
            return 0U;
        }
        const auto* runtime = runtime_album_for_projection(
            drilldown_state_.expanded_album);
        return runtime ? runtime->track_rows.size() : 0U;
    }

    std::size_t visual_row_count() const noexcept {
        return drilldown::visual_row_count(
            projection_count(),
            drilldown_state_,
            expanded_track_count());
    }

    drilldown::VisualRow visual_row_at(
        std::size_t row) const noexcept {
        return drilldown::visual_row_at(
            row,
            projection_count(),
            drilldown_state_,
            expanded_track_count());
    }

    std::size_t selected_visual_row() const noexcept {
        return drilldown::focused_visual_row(
            selected_row_,
            projection_count(),
            drilldown_state_,
            expanded_track_count());
    }

    void collapse_drilldown() noexcept {
        drilldown_state_ = drilldown::collapsed();
    }

    bool expand_selected_album() noexcept {
        const auto* runtime =
            runtime_album_for_projection(selected_row_);
        const auto track_count =
            runtime ? runtime->track_rows.size() : 0U;
        const auto next = drilldown::expand(
            selected_row_, projection_count(), track_count);
        if (!drilldown::is_expanded(
                next, projection_count())) {
            return false;
        }
        const auto layout = current_layout();
        const auto previous_first = first_visible_row_;
        drilldown_state_ = next;
        first_visible_row_ = drilldown::expanded_group_first_row(
            projection_count(),
            drilldown_state_,
            expanded_track_count(),
            visible_rows(layout));
        clamp_first_visible(layout);
        if (first_visible_row_ != previous_first) {
            view_generation_ =
                cache_policy::next_generation(view_generation_);
        }
        schedule_artwork_request_update();
        schedule_interaction_commit(
            interaction::DeferredEffect::
                refresh_marquee_owner);
        safe_invalidate();
        return true;
    }

    bool collapse_selected_album() noexcept {
        if (!drilldown::is_expanded(
                drilldown_state_, projection_count())) {
            return false;
        }
        collapse_drilldown();
        reveal_selected(current_layout());
        schedule_artwork_request_update();
        schedule_interaction_commit(
            interaction::DeferredEffect::
                refresh_marquee_owner);
        safe_invalidate();
        return true;
    }

    bool navigate_right() noexcept {
        const auto before_selected = selected_row_;
        const auto before_expanded = drilldown::is_expanded(
            drilldown_state_, projection_count());
        const auto transition = drilldown::navigate_right(
            drilldown_state_,
            selected_row_,
            projection_count(),
            expanded_track_count(),
            configuration_.wrap_cover_navigation);
        if (transition.selected_album == drilldown::no_index) {
            return false;
        }
        if (before_selected == lv::no_album) {
            select_row(
                transition.selected_album, false, true);
            return expand_selected_album();
        }
        if (before_expanded) {
            if (transition.selected_album != before_selected) {
                // Collapse is folded into the selection update so rapid
                // traversal schedules one coherent artwork generation rather
                // than an intermediate collapsed repaint.
                collapse_drilldown();
                select_row(
                    transition.selected_album, true, true);
                return true;
            }
            return collapse_selected_album();
        }
        return expand_selected_album();
    }

    bool navigate_left() noexcept {
        const auto before_selected = selected_row_;
        const auto before_expanded = drilldown::is_expanded(
            drilldown_state_, projection_count());
        const auto transition = drilldown::navigate_left(
            drilldown_state_,
            selected_row_,
            projection_count(),
            configuration_.wrap_cover_navigation);
        if (transition.selected_album == drilldown::no_index) {
            return false;
        }
        if (before_expanded) {
            return collapse_selected_album();
        }
        if (before_selected == lv::no_album) {
            select_row(
                transition.selected_album, false, true);
            return true;
        }
        if (transition.selected_album != before_selected) {
            select_row(
                transition.selected_album, true, true);
        } else {
            reveal_selected(current_layout());
            safe_invalidate();
        }
        return true;
    }

    bool move_expanded_track(std::int64_t delta) noexcept {
        if (!drilldown::is_expanded(
                drilldown_state_, projection_count())) {
            return false;
        }
        const auto before = drilldown_state_;
        const auto previous_visual = selected_visual_row();
        const auto previous_first = first_visible_row_;
        drilldown_state_ = drilldown::move_track(
            drilldown_state_,
            delta,
            projection_count(),
            expanded_track_count());
        const auto layout = current_layout();
        reveal_selected(layout);
        if (before.focused_track !=
            drilldown_state_.focused_track) {
            const auto current_visual = selected_visual_row();
            const auto repaint_effect =
                first_visible_row_ != previous_first
                    ? interaction::DeferredEffect::
                          repaint_row_viewport
                    : interaction::DeferredEffect::repaint_rows;
            schedule_interaction_commit(
                repaint_effect |
                    interaction::DeferredEffect::
                        refresh_marquee_owner,
                previous_visual,
                current_visual);
            if (first_visible_row_ != previous_first) {
                schedule_navigation_settled_commit(
                    interaction::DeferredEffect::
                        refresh_artwork_requests);
            }
        }
        return true;
    }

    bool focus_expanded_track(
        std::size_t album,
        std::size_t track) noexcept {
        if (album != selected_row_ ||
            !drilldown::is_expanded(
                drilldown_state_, projection_count())) {
            return false;
        }
        const auto count = expanded_track_count();
        if (track >= count) {
            return false;
        }
        const auto previous_first = first_visible_row_;
        const auto previous_visual = selected_visual_row();
        drilldown_state_.focused_track = track;
        const auto layout = current_layout();
        reveal_selected(layout);
        const auto current_visual = selected_visual_row();
        const auto repaint_effect =
            first_visible_row_ != previous_first
                ? interaction::DeferredEffect::repaint_row_viewport
                : interaction::DeferredEffect::repaint_rows;
        schedule_interaction_commit(
            repaint_effect |
                interaction::DeferredEffect::
                    refresh_marquee_owner,
            previous_visual,
            current_visual);
        if (first_visible_row_ != previous_first) {
            schedule_navigation_settled_commit(
                interaction::DeferredEffect::
                    refresh_artwork_requests);
        }
        return true;
    }

    std::uint64_t selected_token() const noexcept {
        const auto* album = album_for_projection(selected_row_);
        return album ? album->stable_id : 0U;
    }

    const lv::QueryResult& active_projection() const noexcept {
        static const lv::QueryResult empty;
        return projection_bundle_
                   ? projection_bundle_->active_projection()
                   : empty;
    }

    const std::unordered_map<std::uint64_t, std::size_t>&
    active_projection_token_index() const noexcept {
        static const std::unordered_map<
            std::uint64_t, std::size_t>
            empty;
        return projection_bundle_
                   ? projection_bundle_->active_token_to_row()
                   : empty;
    }

    std::size_t find_projection_by_token(
        std::uint64_t token) const noexcept {
        if (token == 0U || !runtime_library_ ||
            !runtime_library_->snapshot) {
            return lv::no_album;
        }
        const auto& projection = active_projection();
        const auto& token_index = active_projection_token_index();
        const auto indexed = token_index.find(token);
        if (indexed != token_index.end() &&
            indexed->second < projection.album_indices.size()) {
            return indexed->second;
        }
        return lv::no_album;
    }

    void refresh_shared_selection() noexcept {
        try {
            metadb_handle_list selection;
            ui_selection_manager_v2::get()->get_selection(
                selection,
                ui_selection_manager_v2::flag_no_now_playing);
            shared_selection_track_ =
                selection.get_count() > 0 ? selection[0]
                                          : metadb_handle_ptr{};
        } catch (...) {
            shared_selection_track_.release();
        }
    }

    void refresh_playback_track() noexcept {
        try {
            playback_track_.release();
            if (playback_control::get()->is_playing()) {
                playback_control::get()->get_now_playing(
                    playback_track_);
            }
        } catch (...) {
            playback_track_.release();
        }
        playing_runtime_index_ =
            runtime_index_for_track(playback_track_);
    }

    void apply_external_follow_target() noexcept {
        const auto& target =
            configuration_.follow_mode ==
                    lv::SelectionFollowMode::now_playing
                ? playback_track_
                : shared_selection_track_;
        const auto runtime_index = runtime_index_for_track(target);
        if (runtime_index == lv::no_album || !runtime_library_ ||
            runtime_index >= runtime_library_->albums.size()) {
            return;
        }
        const auto token =
            runtime_library_->albums[runtime_index].stable_token;
        const auto row = find_projection_by_token(token);
        if (row != lv::no_album) {
            select_row(row, false, false);
        }
    }

    void on_selection_changed(
        metadb_handle_list_cref selection) noexcept override {
        try {
            shared_selection_track_ =
                selection.get_count() > 0 ? selection[0]
                                          : metadb_handle_ptr{};
            if (publishing_selection_) {
                return;
            }
            if (configuration_.follow_mode ==
                lv::SelectionFollowMode::library_selection) {
                apply_external_follow_target();
            }
        } catch (...) {
            shared_selection_track_.release();
        }
    }

    void on_items_added(metadb_handle_list_cref) noexcept override {
        schedule_library_rebuild(false);
    }

    void on_items_removed(metadb_handle_list_cref) noexcept override {
        schedule_library_rebuild(false);
    }

    void on_items_modified_v2(
        metadb_handle_list_cref,
        metadb_io_callback_v2_data&) noexcept override {
        schedule_library_rebuild(false);
    }

    void on_library_initialized() noexcept override {
        // The host can deliver this during cold-start window creation.
        // Coalesce it with on_create's distinct 1.1-second startup deadline;
        // do not restart an already armed deadline. Later item mutations keep
        // the normal 280 ms response.
        schedule_startup_library_rebuild();
    }

    void on_playback_new_track(
        metadb_handle_ptr track) noexcept override {
        playback_track_ = std::move(track);
        playing_runtime_index_ =
            runtime_index_for_track(playback_track_);
        if (configuration_.follow_mode ==
            lv::SelectionFollowMode::now_playing) {
            apply_external_follow_target();
        }
        safe_invalidate();
    }

    void on_playback_stop(
        playback_control::t_stop_reason) noexcept override {
        playback_track_.release();
        playing_runtime_index_ = lv::no_album;
        safe_invalidate();
    }

    void on_playback_pause(bool) noexcept override {
        safe_invalidate();
    }

    void on_playback_edited(metadb_handle_ptr track) noexcept override {
        on_playback_new_track(std::move(track));
    }

    void on_playback_starting(
        playback_control::t_track_command,
        bool) noexcept override {}
    void on_playback_seek(double) noexcept override {}
    void on_playback_dynamic_info(const file_info&) noexcept override {}
    void on_playback_dynamic_info_track(
        const file_info&) noexcept override {}
    void on_playback_time(double) noexcept override {}
    void on_volume_change(float) noexcept override {}

    Layout calculate_layout(int width, int height) const noexcept {
        Layout layout;
        const float scale = dpi_scale(m_hWnd);
        layout_policy::Options options;
        options.artwork_percent =
            splitter_dragging_
                ? splitter_preview_percent_
                : configuration_.artwork_region_percent;
        options.artwork_table_gap_dip =
            configuration_.artwork_table_gap_dip;
        options.toolbar_height_dip =
            toolbar_splitter_dragging_
                ? toolbar_splitter_preview_height_dip_
                : configuration_.search_toolbar_height_dip;
        options.column_header_height_dip = 30;
        options.row_height_dip =
            visual_style::comfortable_row_height_dip(
                configuration_.row_height_dip);
        options.thumbnail_width_dip =
            configuration_.thumbnail_size_dip + 8;
        options.horizontal_padding_dip = 12;
        options.column_gap_dip = 12;
        options.show_thumbnail = configuration_.show_thumbnails;
        options.show_year = configuration_.show_year;
        options.show_tracks = configuration_.show_track_count;
        options.column_width_profile =
            column_dragging_
                ? column_drag_preview_profile_
                : configuration_.table_column_width_profile;
        const int dpi_percent = std::clamp(
            static_cast<int>(std::lround(scale * 100.0f)),
            50,
            400);
        layout.policy = layout_policy::calculate(
            width, height, dpi_percent, options);
        const auto to_rect = [](const layout_policy::Rect& value) {
            return Gdiplus::RectF(
                static_cast<float>(value.x),
                static_cast<float>(value.y),
                static_cast<float>(value.width),
                static_cast<float>(value.height));
        };
        layout.client = to_rect(layout.policy.client);
        layout.stage = to_rect(layout.policy.artwork);
        layout.browser = to_rect(layout.policy.browser);
        layout.toolbar = to_rect(layout.policy.toolbar);
        layout.column_header =
            to_rect(layout.policy.column_header);
        layout.rows = to_rect(layout.policy.rows_viewport);
        layout.search = to_rect(layout.policy.search_field);
        layout.row_height =
            static_cast<float>(layout.policy.row_height_px);
        layout.thumbnail = std::clamp(
            static_cast<float>(configuration_.thumbnail_size_dip) * scale,
            18.0f * scale,
            std::max(18.0f * scale, layout.row_height - 4.0f * scale));

        layout.show_thumbnail =
            configuration_.show_thumbnails &&
            layout.policy.columns.show_thumbnail &&
            layout.thumbnail >= 18.0f * scale;
        layout.show_artist =
            layout.policy.columns.show_artist;
        layout.show_year =
            configuration_.show_year &&
            layout.policy.columns.show_year;
        layout.show_tracks =
            configuration_.show_track_count &&
            layout.policy.columns.show_tracks;
        return layout;
    }

    Layout current_layout() const noexcept {
        RECT rect{};
        if (!m_hWnd || !GetClientRect(&rect)) {
            return {};
        }
        return calculate_layout(
            std::max(0L, rect.right - rect.left),
            std::max(0L, rect.bottom - rect.top));
    }

    mosaic_policy::Plan mosaic_plan(
        const Layout& layout) const noexcept {
        return mosaic_policy::calculate(
            layout.stage.X,
            layout.stage.Y,
            layout.stage.Width,
            layout.stage.Height,
            dpi_percent(m_hWnd),
            projection_count(),
            selected_row_,
            mosaic_window_first_);
    }

    Gdiplus::RectF single_cover_bounds(
        const Layout& layout) const noexcept {
        const float maximum = static_cast<float>(
            artwork_size::stage_metrics(
                lv::RenderMode::single_cover,
                layout.stage.Width,
                layout.stage.Height,
                dpi_scale(m_hWnd))
                .cover_extent_px);
        const float size = static_cast<float>(
            artwork_size::single_cover_display_extent(
                maximum,
                configuration_.single_cover_size_percent));
        return Gdiplus::RectF(
            layout.stage.X +
                (layout.stage.Width - size) * 0.5F,
            visual_style::artwork_content_y(
                lv::RenderMode::single_cover,
                layout.stage.Y,
                layout.stage.Height,
                size,
                dpi_percent(m_hWnd)),
            size,
            size);
    }

    void synchronize_mosaic_window(
        const Layout& layout) noexcept {
        if (configuration_.render_mode !=
                lv::RenderMode::mosaic_wall ||
            selected_row_ == lv::no_album ||
            projection_count() == 0U) {
            mosaic_window_first_ = lv::no_album;
            return;
        }
        mosaic_window_first_ = mosaic_plan(layout).first;
    }

    std::size_t visible_rows(const Layout& layout) const noexcept {
        return layout_policy::visible_row_capacity(layout.policy);
    }

    std::size_t painted_rows(const Layout& layout) const noexcept {
        return layout_policy::painted_row_capacity(layout.policy);
    }

    lv::virtualization_policy::VirtualWindow table_row_window(
        const Layout& layout) const noexcept {
        return lv::virtualization_policy::calculate_preserving_first(
            visual_row_count(),
            first_visible_row_,
            painted_rows(layout),
            static_cast<std::size_t>(configuration_.overscan_rows));
    }


    void clamp_first_visible(const Layout& layout) noexcept {
        const auto previous = first_visible_row_;
        const auto rows = visible_rows(layout);
        first_visible_row_ = std::min(
            first_visible_row_,
            layout_policy::maximum_first_row(
                visual_row_count(), rows));
        if (first_visible_row_ != previous) {
            reset_marquee(false);
        }
    }

    void reveal_selected(const Layout& layout) noexcept {
        const auto previous = first_visible_row_;
        if (selected_row_ == lv::no_album ||
            projection_count() == 0U) {
            first_visible_row_ = 0U;
            if (first_visible_row_ != previous) {
                reset_marquee(false);
            }
            return;
        }
        const auto rows = visible_rows(layout);
        if (rows == 0U) {
            return;
        }
        const auto visual = selected_visual_row();
        if (visual == drilldown::no_index) {
            return;
        }
        first_visible_row_ =
            layout_policy::reveal_selection(
                first_visible_row_,
                visual_row_count(),
                rows,
                visual);
        if (first_visible_row_ != previous) {
            reset_marquee(false);
        }
    }

    std::size_t projection_row_for_runtime(
        std::size_t runtime_index) const noexcept {
        if (!runtime_library_ ||
            runtime_index >= runtime_library_->albums.size()) {
            return lv::no_album;
        }
        return find_projection_by_token(
            runtime_library_->albums[runtime_index].stable_token);
    }

    void select_row(
        std::size_t row,
        bool animate,
        bool publish) noexcept {
        (void)animate;
        if (row >= projection_count()) {
            return;
        }
        if (row == selected_row_) {
            const auto layout = current_layout();
            adopt_selected_cover_if_resident(layout);
            const auto previous_first = first_visible_row_;
            reveal_selected(layout);
            const auto visual = selected_visual_row();
            const auto repaint_effect =
                first_visible_row_ != previous_first
                    ? interaction::DeferredEffect::
                          repaint_row_viewport
                    : interaction::DeferredEffect::repaint_rows;
            schedule_interaction_commit(
                repaint_effect |
                    interaction::DeferredEffect::
                        refresh_marquee_owner,
                visual,
                visual);
            auto settled_effects =
                interaction::DeferredEffect::request_selected_artwork;
            if (publish) {
                settled_effects = settled_effects |
                    interaction::DeferredEffect::publish_selection;
            }
            if (first_visible_row_ != previous_first) {
                settled_effects = settled_effects |
                    interaction::DeferredEffect::
                        refresh_artwork_requests;
            }
            schedule_navigation_settled_commit(settled_effects);
            return;
        }
        const auto layout = current_layout();
        const auto previous_first = first_visible_row_;
        const auto previous_visual = selected_visual_row();
        collapse_drilldown();
        if (selected_row_ == lv::no_album) {
            selected_row_ = row;
            render_state_.focused_album = row;
            render_state_ =
                mode_state::normalize(
                    render_state_, projection_count());
        } else {
            const std::int64_t delta =
                row >= selected_row_
                    ? static_cast<std::int64_t>(row - selected_row_)
                    : -static_cast<std::int64_t>(
                          selected_row_ - row);
            render_state_.mode = configuration_.render_mode;
            render_state_ = mode_state::navigate(
                render_state_,
                projection_count(),
                delta,
                configuration_.wrap_cover_navigation);
            selected_row_ = render_state_.focused_album;
        }
        synchronize_mosaic_window(layout);
        reveal_selected(layout);
        view_generation_ =
            cache_policy::next_generation(view_generation_);
        synchronize_album_art_backdrop_target();
        adopt_selected_cover_if_resident(layout);
        // Selection identity is authoritative now. Clear the previous
        // album's palette immediately; the frame commit repaints its bounded
        // consumers with neutral colors while the settled commit extracts
        // the final target's palette.
        palette_ = {};
        const auto row_repaint_effect =
            first_visible_row_ != previous_first
                ? interaction::DeferredEffect::repaint_row_viewport
                : interaction::DeferredEffect::repaint_rows;
        const auto frame_effects =
            interaction::DeferredEffect::repaint_stage |
            interaction::DeferredEffect::repaint_toolbar |
            row_repaint_effect;
        auto settled_effects =
            interaction::DeferredEffect::request_selected_artwork |
            interaction::DeferredEffect::refresh_palette |
            interaction::DeferredEffect::refresh_artwork_requests;
        if (publish) {
            settled_effects = settled_effects |
                interaction::DeferredEffect::publish_selection;
        }
        const auto current_visual = selected_visual_row();
        schedule_interaction_commit(
            frame_effects |
                interaction::DeferredEffect::refresh_marquee_owner,
            previous_visual, current_visual);
        schedule_navigation_settled_commit(settled_effects);
    }

    void move_selection(std::int64_t delta) noexcept {
        if (projection_count() == 0U) {
            return;
        }
        if (selected_row_ == lv::no_album) {
            select_row(0U, false, true);
            return;
        }
        const auto current =
            selected_row_;
        const auto next = mode_state::move_index(
            current,
            projection_count(),
            delta,
            configuration_.wrap_cover_navigation);
        select_row(next, true, true);
    }

    void publish_selected_album() noexcept {
        const auto* runtime =
            selected_row_ == lv::no_album
                ? nullptr
                : runtime_album_for_projection(selected_row_);
        const auto selection_plan =
            runtime
                ? lv::selection_handoff_policy::
                      make_album_selection_plan(
                          runtime->tracks.size(),
                          [&](std::size_t index) noexcept {
                              return runtime->tracks[index]
                                  .is_valid();
                          },
                          [&](std::size_t left,
                              std::size_t right) noexcept {
                              return runtime->tracks[left]
                                         .get_ptr() ==
                                     runtime->tracks[right]
                                         .get_ptr();
                          })
                : lv::selection_handoff_policy::
                      AlbumSelectionPlan{};
        if (!lv::selection_handoff_policy::can_publish(
                selection_holder_.is_valid(),
                selected_row_ != lv::no_album,
                !selection_plan.empty())) {
            return;
        }
        try {
            metadb_handle_list value;
            for (std::size_t index = 0U;
                 index < selection_plan.count;
                 ++index) {
                value.add_item(
                    runtime->tracks[
                        selection_plan.source_indices[index]]);
            }
            const bool previous = publishing_selection_;
            publishing_selection_ = true;
            selection_holder_->set_selection_ex(
                value,
                contextmenu_item::caller_media_library_viewer);
            publishing_selection_ = previous;
        } catch (...) {
            publishing_selection_ = false;
        }
    }

    bool play_selected_album(
        std::size_t start_track = 0U) noexcept {
        const auto* runtime =
            runtime_album_for_projection(selected_row_);
        if (!runtime || runtime->tracks.empty() ||
            start_track >= runtime->tracks.size()) {
            return false;
        }
        try {
            metadb_handle_list handles;
            for (const auto& track : runtime->tracks) {
                if (track.is_valid()) {
                    handles.add_item(track);
                }
            }
            if (handles.get_count() == 0U) {
                return false;
            }
            auto playlists = playlist_manager::get();
            const size_t playlist =
                playlists->find_or_create_playlist(
                    "Library Visualizer", SIZE_MAX);
            playlists->playlist_clear(playlist);
            playlists->playlist_insert_items(
                playlist,
                0,
                handles,
                pfc::bit_array_true());
            playlists->set_active_playlist(playlist);
            return playlists->playlist_execute_default_action(
                playlist, start_track);
        } catch (...) {
            return false;
        }
    }

    bool play_focused_item() noexcept {
        if (drilldown::is_expanded(
                drilldown_state_, projection_count()) &&
            drilldown_state_.focused_track <
                expanded_track_count()) {
            return play_selected_album(
                drilldown_state_.focused_track);
        }
        return play_selected_album();
    }

    bool enqueue_focused_item(bool album) noexcept {
        const auto* runtime =
            runtime_album_for_projection(selected_row_);
        if (!runtime || runtime->tracks.empty()) {
            return false;
        }
        try {
            auto playlists = playlist_manager::get();
            if (!album &&
                drilldown::is_expanded(
                    drilldown_state_, projection_count()) &&
                drilldown_state_.focused_track <
                    runtime->tracks.size()) {
                const auto& track =
                    runtime->tracks[
                        drilldown_state_.focused_track];
                if (!track.is_valid()) {
                    return false;
                }
                playlists->queue_add_item(track);
                return true;
            }
            bool added = false;
            for (const auto& track : runtime->tracks) {
                if (track.is_valid()) {
                    playlists->queue_add_item(track);
                    added = true;
                }
            }
            return added;
        } catch (...) {
            return false;
        }
    }

    struct ContextActionTarget {
        metadb_handle_list album_items;
        metadb_handle_list native_items;
        std::size_t start_track = 0U;
        bool focused_track = false;
    };

    bool capture_context_target(
        bool focused_track,
        ContextActionTarget& output) const noexcept {
        output.album_items.remove_all();
        output.native_items.remove_all();
        output.start_track = 0U;
        output.focused_track = false;
        const auto* runtime =
            runtime_album_for_projection(selected_row_);
        if (!runtime || runtime->tracks.empty()) {
            return false;
        }
        try {
            const bool can_focus_track =
                focused_track &&
                drilldown::is_expanded(
                    drilldown_state_, projection_count()) &&
                drilldown_state_.focused_track <
                    runtime->tracks.size();
            for (std::size_t index = 0U;
                 index < runtime->tracks.size();
                 ++index) {
                const auto& track = runtime->tracks[index];
                if (!track.is_valid()) {
                    continue;
                }
                const auto captured_index =
                    output.album_items.get_count();
                output.album_items.add_item(track);
                if (can_focus_track &&
                    index == drilldown_state_.focused_track) {
                    output.native_items.add_item(track);
                    output.start_track = captured_index;
                    output.focused_track = true;
                }
            }
            if (output.album_items.get_count() == 0U) {
                return false;
            }
            if (!output.focused_track) {
                output.native_items.add_items(
                    output.album_items);
                output.start_track = 0U;
            }
            return output.native_items.get_count() > 0U;
        } catch (...) {
            output.album_items.remove_all();
            output.native_items.remove_all();
            output.start_track = 0U;
            output.focused_track = false;
            return false;
        }
    }

    bool play_context_target(
        const ContextActionTarget& target) noexcept {
        if (target.album_items.get_count() == 0U ||
            target.start_track >=
                target.album_items.get_count()) {
            return false;
        }
        try {
            auto playlists = playlist_manager::get();
            const size_t playlist =
                playlists->find_or_create_playlist(
                    "Library Visualizer", SIZE_MAX);
            playlists->playlist_clear(playlist);
            playlists->playlist_insert_items(
                playlist,
                0,
                target.album_items,
                pfc::bit_array_true());
            playlists->set_active_playlist(playlist);
            return playlists->playlist_execute_default_action(
                playlist, target.start_track);
        } catch (...) {
            return false;
        }
    }

    bool enqueue_context_target(
        const ContextActionTarget& target) noexcept {
        if (target.native_items.get_count() == 0U) {
            return false;
        }
        try {
            auto playlists = playlist_manager::get();
            for (std::size_t index = 0U;
                 index < target.native_items.get_count();
                 ++index) {
                playlists->queue_add_item(
                    target.native_items[index]);
            }
            return true;
        } catch (...) {
            return false;
        }
    }

    void show_native_context_actions(
        metadb_handle_list_cref items,
        CPoint point) noexcept {
        constexpr UINT command_base = 10000;
        constexpr UINT command_count = 20000;

        if (items.get_count() == 0U) {
            return;
        }

        service_ptr_t<contextmenu_manager> context;
        HMENU menu = nullptr;
        try {
            context = contextmenu_manager::g_create();
            context->init_context_ex(
                items,
                contextmenu_manager::flag_view_full |
                    contextmenu_manager::flag_show_shortcuts,
                contextmenu_item::caller_media_library_viewer);
            if (context->get_root() == nullptr) {
                return;
            }

            menu = CreatePopupMenu();
            if (!menu) {
                return;
            }
            context->win32_build_menu(
                menu, command_base, command_count);
            const UINT command = TrackPopupMenu(
                menu,
                TPM_RETURNCMD | TPM_RIGHTBUTTON,
                point.x,
                point.y,
                0,
                m_hWnd,
                nullptr);
            DestroyMenu(menu);
            menu = nullptr;

            if (command >= command_base &&
                command < command_base + command_count) {
                context->execute_by_id(command - command_base);
            }
        } catch (...) {
            if (menu) {
                DestroyMenu(menu);
            }
        }
    }

    ArtworkCacheRuntime::Key artwork_key_for_row(
        std::size_t row,
        const Layout& layout,
        std::uint8_t render_class) const noexcept {
        ArtworkCacheRuntime::Key key;
        const auto* album = album_for_projection(row);
        if (!album) {
            return key;
        }
        key.album_token = album->stable_id;
        key.render_class = render_class;
        const auto& sizing_layout =
            render_class == 0U && splitter_dragging_
                ? splitter_committed_layout_
                : layout;
        const double target_pixels =
            render_class == 0U
                ? artwork_size::stage_metrics(
                      configuration_.render_mode,
                      static_cast<double>(
                          sizing_layout.stage.Width),
                      static_cast<double>(
                          sizing_layout.stage.Height),
                      static_cast<double>(dpi_scale(m_hWnd)))
                      .cover_extent_px
                : std::max(24.0, static_cast<double>(layout.thumbnail));
        const double scale = std::max(
            0.5, static_cast<double>(dpi_scale(m_hWnd)));
        const double target_dip = target_pixels / scale;
        key.size = cache_policy::make_size_bucket(
            target_dip, target_dip, scale);
        return key;
    }

    bool album_art_backdrop_selected() const noexcept {
        return configuration_.background_source ==
               background_policy::SourceMode::album_art_backdrop;
    }

    album_backdrop::PresentationMode
    album_art_backdrop_presentation_mode() const noexcept {
        return album_backdrop::presentation_mode(
            configuration_.album_art_blur_percent);
    }

    void cancel_album_art_backdrop_preparation() noexcept {
        album_art_backdrop_runtime_.cancel();
        album_art_backdrop_request_identity_ = {};
    }

    void revoke_album_art_backdrop_source_authority() noexcept {
        cancel_album_art_backdrop_preparation();
        album_art_backdrop_owner_identity_ = {};
        album_art_backdrop_source_token_ = 0U;
        album_art_backdrop_encoded_owner_ = {};
        album_art_backdrop_pixel_owner_ = {};
        album_art_backdrop_direct_owner_ = {};
        album_art_backdrop_encoded_failure_identity_ = {};
        album_art_backdrop_pixel_failure_identity_ = {};
        album_art_backdrop_pixel_capture_allowed_ = false;
        album_art_backdrop_refresh_deferred_ = false;
    }

    void synchronize_album_art_backdrop_target() noexcept {
        const auto library_generation =
            runtime_library_
                ? runtime_library_->generation
                : 0U;
        const auto token = selected_token();
        if (library_generation ==
                album_art_backdrop_target_library_generation_ &&
            token == album_art_backdrop_target_token_) {
            return;
        }
        album_art_backdrop_target_library_generation_ =
            library_generation;
        album_art_backdrop_target_token_ = token;
        album_art_backdrop_selection_generation_ =
            cache_policy::next_generation(
                album_art_backdrop_selection_generation_);
        revoke_album_art_backdrop_source_authority();
    }

    album_backdrop::Key
    selected_album_art_backdrop_key() const noexcept {
        return {
            runtime_library_
                ? runtime_library_->generation
                : 0U,
            album_art_backdrop_selection_generation_,
            selected_token(),
            album_art_backdrop_source_token_,
            album_backdrop::normalize_percent(
                configuration_.album_art_blur_percent)};
    }

    bool album_art_backdrop_ready() const noexcept {
        return album_art_backdrop_presentation_mode() ==
                   album_backdrop::PresentationMode::
                       prepared_derivative &&
               album_art_backdrop_ &&
               album_backdrop::valid(
                   album_art_backdrop_identity_) &&
               album_backdrop::same(
                   album_art_backdrop_identity_,
                   selected_album_art_backdrop_key());
    }

    bool album_art_backdrop_presentable() const noexcept {
        if (album_art_backdrop_presentation_mode() !=
            album_backdrop::PresentationMode::
                prepared_derivative) {
            return false;
        }
        const auto replacement_state =
            album_art_backdrop_refresh_deferred_
                ? album_backdrop::ReplacementState::deferred
                : album_backdrop::valid(
                      album_art_backdrop_request_identity_)
                      ? album_backdrop::ReplacementState::pending
                      : album_backdrop::ReplacementState::none;
        return album_art_backdrop_ &&
               album_backdrop::presentable(
                   album_art_backdrop_identity_,
                   selected_album_art_backdrop_key(),
                   album_art_backdrop_request_identity_,
                   replacement_state);
    }

    bool album_art_backdrop_direct_ready() const noexcept {
        return album_art_backdrop_selected() &&
               album_art_backdrop_presentation_mode() ==
                   album_backdrop::PresentationMode::
                       exact_resident &&
               album_art_backdrop_direct_owner_.is_valid() &&
               album_backdrop::same_authority(
                   album_art_backdrop_owner_identity_,
                   selected_album_art_backdrop_key());
    }

    bool album_art_backdrop_uniform_ready() const noexcept {
        return album_art_backdrop_selected() &&
               album_art_backdrop_presentation_mode() ==
                   album_backdrop::PresentationMode::
                       uniform_mean &&
               palette_.mean_valid &&
               album_backdrop::same_authority(
                   album_art_backdrop_owner_identity_,
                   selected_album_art_backdrop_key());
    }

    void queue_selected_album_art_backdrop(
        const Layout& layout,
        bool request_missing_owner = true,
        bool allow_pixel_capture = false) noexcept {
        synchronize_album_art_backdrop_target();
        if (!album_art_backdrop_selected()) {
            revoke_album_art_backdrop_source_authority();
            return;
        }
        album_art_backdrop_pixel_capture_allowed_ =
            album_art_backdrop_pixel_capture_allowed_ ||
            allow_pixel_capture;
        if (!panel_is_visible()) {
            album_art_backdrop_refresh_deferred_ = true;
            return;
        }
        album_art_backdrop_refresh_deferred_ = false;

        const auto artwork_key = artwork_key_for_row(
            selected_row_,
            layout,
            0U);
        const auto resident =
            artwork_cache_.get_resident(artwork_key);
        if (resident.valid()) {
            artwork_cache_.touch(artwork_key);
            if (resident.stable_token !=
                album_art_backdrop_source_token_) {
                const bool capture_allowed =
                    album_art_backdrop_pixel_capture_allowed_;
                revoke_album_art_backdrop_source_authority();
                album_art_backdrop_pixel_capture_allowed_ =
                    capture_allowed;
                album_art_backdrop_source_token_ =
                    resident.stable_token;

                fb2k::memBlockRef encoded_owner;
                try {
                    encoded_owner = resident.image->sourceData();
                } catch (...) {
                }
                if (!encoded_owner.is_empty() &&
                    encoded_owner->size() > 0U &&
                    encoded_owner->size() <=
                        album_backdrop::maximum_encoded_bytes) {
                    album_art_backdrop_encoded_owner_ =
                        std::move(encoded_owner);
                } else {
                    album_art_backdrop_encoded_owner_ = {};
                }
            }
            album_art_backdrop_direct_owner_ = resident.image;
            album_art_backdrop_owner_identity_ =
                selected_album_art_backdrop_key();
        }

        const auto key = selected_album_art_backdrop_key();
        const bool exact_resident_available =
            album_art_backdrop_direct_owner_.is_valid() &&
            album_backdrop::same_authority(
                album_art_backdrop_owner_identity_, key);
        if (!exact_resident_available) {
            if (request_missing_owner) {
                request_artwork_row(
                    selected_row_,
                    layout,
                    0U,
                    true);
            }
            return;
        }

        if (album_art_backdrop_presentation_mode() !=
            album_backdrop::PresentationMode::
                prepared_derivative) {
            cancel_album_art_backdrop_preparation();
            album_art_backdrop_refresh_deferred_ = false;
            return;
        }
        if (!album_backdrop::valid(key) ||
            album_art_backdrop_ready()) {
            album_art_backdrop_request_identity_ = {};
            album_art_backdrop_refresh_deferred_ = false;
            return;
        }
        if (album_backdrop::same(
                album_art_backdrop_request_identity_, key)) {
            return;
        }

        const bool encoded_available =
            !album_art_backdrop_encoded_owner_.is_empty() &&
            album_art_backdrop_encoded_owner_->size() > 0U &&
            album_art_backdrop_encoded_owner_->size() <=
                album_backdrop::maximum_encoded_bytes;
        const bool encoded_failed =
            album_backdrop::same_authority(
                album_art_backdrop_encoded_failure_identity_,
                key);
        const bool pixels_available =
            album_art_backdrop_pixel_owner_ &&
            album_art_backdrop_pixel_owner_->valid();
        const bool pixels_failed =
            album_backdrop::same_authority(
                album_art_backdrop_pixel_failure_identity_,
                key);
        auto action = album_backdrop::preparation_action(
            key.blur_percent,
            exact_resident_available,
            encoded_available,
            encoded_failed,
            pixels_available,
            album_art_backdrop_pixel_capture_allowed_,
            pixels_failed);

        if (action ==
            album_backdrop::PreparationAction::capture_pixels) {
            auto* native = static_cast<Gdiplus::Bitmap*>(
                album_art_backdrop_direct_owner_->getNative());
            album_art_backdrop_pixel_owner_ =
                capture_album_art_backdrop_pixels(native);
            if (!album_art_backdrop_pixel_owner_ ||
                !album_art_backdrop_pixel_owner_->valid()) {
                album_art_backdrop_pixel_owner_ = {};
                album_art_backdrop_pixel_failure_identity_ = key;
                return;
            }
            action =
                album_backdrop::PreparationAction::request_pixels;
        }

        bool submitted = false;
        if (action ==
            album_backdrop::PreparationAction::request_encoded) {
            submitted = album_art_backdrop_runtime_.request_encoded(
                key, album_art_backdrop_encoded_owner_);
        } else if (
            action ==
            album_backdrop::PreparationAction::request_pixels) {
            submitted = album_art_backdrop_runtime_.request_pixels(
                key, album_art_backdrop_pixel_owner_);
        }
        if (submitted) {
            album_art_backdrop_request_identity_ = key;
            album_art_backdrop_refresh_deferred_ = false;
        } else {
            album_art_backdrop_request_identity_ = {};
            album_art_backdrop_refresh_deferred_ = false;
        }
    }

    void commit_album_art_backdrop(
        std::shared_ptr<PreparedAlbumArtBackdrop> result) noexcept {
        synchronize_album_art_backdrop_target();
        if (result &&
            album_backdrop::same(
                album_art_backdrop_request_identity_,
                result->key)) {
            album_art_backdrop_request_identity_ = {};
        }
        const auto current =
            selected_album_art_backdrop_key();
        if (!result ||
            !album_art_backdrop_selected() ||
            !panel_is_visible() ||
            !album_backdrop::same(result->key, current)) {
            return;
        }
        if (!result->prepared || !result->bitmap) {
            if (result->source_kind ==
                AlbumArtBackdropSourceKind::encoded) {
                album_art_backdrop_encoded_failure_identity_ =
                    result->key;
                if (album_art_backdrop_pixel_capture_allowed_) {
                    queue_selected_album_art_backdrop(
                        current_layout(), false, true);
                }
            } else if (
                result->source_kind ==
                AlbumArtBackdropSourceKind::pixels) {
                album_art_backdrop_pixel_failure_identity_ =
                    result->key;
            }
            return;
        }
        if (result->source_kind ==
            AlbumArtBackdropSourceKind::pixels) {
            if (!result->working_owner ||
                !result->working_owner->valid()) {
                album_art_backdrop_pixel_failure_identity_ =
                    result->key;
                return;
            }
            album_art_backdrop_pixel_owner_ =
                std::move(result->working_owner);
            album_art_backdrop_pixel_failure_identity_ = {};
        } else {
            album_art_backdrop_encoded_failure_identity_ = {};
        }
        if (album_art_backdrop_) {
            gpu_renderer_.discard_bitmap(
                album_art_backdrop_.get());
        }
        album_art_backdrop_.swap(result->bitmap);
        std::swap(
            album_art_backdrop_identity_, result->key);
        album_art_backdrop_revision_ =
            cache_policy::next_generation(
                album_art_backdrop_revision_);
        album_art_backdrop_refresh_deferred_ = false;
        safe_invalidate_rect(current_layout().stage);
    }
    void request_artwork_row(
        std::size_t row,
        const Layout& layout,
        std::uint8_t render_class,
        bool present) noexcept {
        const auto* runtime = runtime_album_for_projection(row);
        if (!runtime || !runtime->representative.is_valid()) {
            return;
        }
        const auto key =
            artwork_key_for_row(row, layout, render_class);
        if (!key.size.valid()) {
            return;
        }
        try {
            artwork_cache_.request(
                {key,
                 runtime->representative,
                 runtime_library_
                     ? runtime_library_->generation
                     : 0U,
                 view_generation_,
                 present});
        } catch (...) {
        }
    }

    template <typename Callback>
    void for_each_visible_stage_row(
        const Layout& layout,
        Callback&& callback) const {
        if (selected_row_ == lv::no_album) {
            return;
        }
        if (configuration_.render_mode ==
                lv::RenderMode::single_cover) {
            callback(selected_row_);
            return;
        }
        const auto plan = mosaic_plan(layout);
        for (std::size_t item = 0U;
             item < plan.visible_count();
             ++item) {
            const auto row = plan.row_at(item);
            if (row != lv::no_album) {
                callback(row);
            }
        }
    }

    void update_artwork_requests() noexcept {
        if (!m_hWnd) {
            return;
        }
        if (!panel_is_visible()) {
            artwork_refresh_deferred_ = true;
            return;
        }
        artwork_refresh_deferred_ = false;
        artwork_cache_.advance_generation(
            runtime_library_
                ? runtime_library_->generation
                : 0U,
            view_generation_);
        if (!runtime_library_ || projection_count() == 0U) {
            return;
        }
        const auto layout = current_layout();
        const auto row_window = table_row_window(layout);

        // Submit every image that can affect the current frame before any
        // speculative work. This mirrors foobar2000's native owner-data
        // controls: viewport latency is never placed behind overscan.
        for_each_visible_stage_row(
            layout,
            [&](std::size_t row) {
                request_artwork_row(row, layout, 0U, true);
            });
        if (album_art_backdrop_selected()) {
            // Memory-only reuse of the selected stage owner just requested
            // above. A miss is completed by that same render-class-0 host
            // request and on_artwork_ready(), never a backdrop-specific load.
            queue_selected_album_art_backdrop(
                layout, false, true);
        }
        if (layout.show_thumbnail) {
            for (std::size_t visual_row = row_window.first_visible;
                 visual_row < row_window.visible_end;
                 ++visual_row) {
                const auto mapped = visual_row_at(visual_row);
                if (mapped.kind != drilldown::RowKind::album) {
                    continue;
                }
                request_artwork_row(
                    mapped.album,
                    layout,
                    1U,
                    true);
            }
        }

        if (selected_row_ != lv::no_album) {
            const auto mode_policy =
                mode_state::policy(configuration_.render_mode);
            const auto stage_window =
                lv::virtualization_policy::prefetch_around(
                    projection_count(),
                    selected_row_,
                    std::min<std::size_t>(
                        mode_policy.prefetch_radius,
                        static_cast<std::size_t>(
                            configuration_.prefetch_albums)));
            for (std::size_t row = stage_window.render_begin;
                 row < stage_window.render_end;
                 ++row) {
                request_artwork_row(row, layout, 0U, false);
            }
        }
        if (layout.show_thumbnail) {
            for (std::size_t visual_row = row_window.render_begin;
                 visual_row < row_window.first_visible;
                 ++visual_row) {
                const auto mapped = visual_row_at(visual_row);
                if (mapped.kind == drilldown::RowKind::album) {
                    request_artwork_row(
                        mapped.album, layout, 1U, false);
                }
            }
            for (std::size_t visual_row = row_window.visible_end;
                 visual_row < row_window.render_end;
                 ++visual_row) {
                const auto mapped = visual_row_at(visual_row);
                if (mapped.kind == drilldown::RowKind::album) {
                    request_artwork_row(
                        mapped.album, layout, 1U, false);
                }
            }
        }
    }

    void schedule_artwork_request_update() noexcept {
        if (!m_hWnd) {
            return;
        }
        if (!panel_is_visible()) {
            artwork_refresh_deferred_ = true;
            KillTimer(k_artwork_refresh_timer);
            return;
        }
        artwork_refresh_deferred_ = false;
        // Reusing the same timer ID restarts one bounded request batch.
        // Rapid wheel, resize, selection, and search changes therefore
        // collapse instead of synchronously probing hundreds of cache keys
        // for every intermediate state.
        const bool timer_armed =
            SetTimer(
                k_artwork_refresh_timer,
                k_artwork_refresh_ms,
                nullptr) != 0U;
        if (interaction::timer_fallback(timer_armed) ==
            interaction::TimerFallback::request_immediately) {
            // A timer allocation failure may cost one synchronous bounded
            // request pass, but it must not strand the visible working set.
            update_artwork_requests();
        }
    }

    struct ArtworkPresentation final {
        fb2k::imageRef image;
        stage_artwork::OwnerKey owner{};
        std::uint64_t revision = 0U;

        bool available() const noexcept {
            return image.is_valid();
        }
    };

    stage_artwork::OwnerKey stage_artwork_owner(
        const ArtworkCacheRuntime::Key& key) const noexcept {
        return {
            runtime_library_ ? runtime_library_->generation : 0U,
            key.album_token,
            key.size.pixel_width,
            key.size.pixel_height,
            key.size.dpi_percent,
            key.render_class};
    }

    bool coherent_single_cover_available() const noexcept {
        return coherent_single_cover_image_.is_valid() &&
               coherent_single_cover_owner_.valid();
    }

    void clear_coherent_single_cover() noexcept {
        coherent_single_cover_image_ = {};
        coherent_single_cover_owner_ = {};
        coherent_single_cover_revision_ = 0U;
    }

    bool adopt_selected_cover_if_resident(
        const Layout& layout) noexcept {
        ArtworkCacheRuntime::Key key;
        stage_artwork::OwnerKey target;
        fb2k::imageRef exact_image;
        const bool single_cover_active =
            configuration_.render_mode ==
                lv::RenderMode::single_cover;
        if (single_cover_active && runtime_library_ &&
            runtime_library_->generation != 0U &&
            selected_row_ != lv::no_album) {
            key = artwork_key_for_row(
                selected_row_, layout, 0U);
            target = stage_artwork_owner(key);
            exact_image = artwork_cache_.get(key);
        }

        const bool exact_available =
            exact_image.is_valid() && target.valid();
        const bool retained_available =
            coherent_single_cover_available();
        const auto decision = stage_artwork::plan(
            target,
            target,
            exact_available,
            coherent_single_cover_owner_,
            retained_available,
            single_cover_active);
        if (decision.clear_retained_owner) {
            clear_coherent_single_cover();
        }
        if (!decision.adopt_exact_owner || !exact_available) {
            return decision.clear_retained_owner;
        }

        artwork_cache_.touch(key);
        coherent_single_cover_image_ = std::move(exact_image);
        coherent_single_cover_owner_ = decision.presented_owner;
        coherent_single_cover_revision_ =
            gpu_artwork_revision(coherent_single_cover_owner_);
        return true;
    }

    void request_selected_stage_artwork() noexcept {
        if (!m_hWnd || !panel_is_visible()) {
            artwork_refresh_deferred_ = true;
            return;
        }
        if (!runtime_library_ ||
            runtime_library_->generation == 0U ||
            selected_row_ == lv::no_album) {
            (void)adopt_selected_cover_if_resident(
                current_layout());
            return;
        }
        const auto layout = current_layout();
        request_artwork_row(selected_row_, layout, 0U, true);
        if (adopt_selected_cover_if_resident(layout)) {
            safe_invalidate_rect(layout.stage);
        }
    }

    ArtworkPresentation resolve_artwork_for_row(
        std::size_t row,
        const Layout& layout,
        std::uint8_t render_class) const noexcept {
        const auto key =
            artwork_key_for_row(row, layout, render_class);
        const auto target_owner = stage_artwork_owner(key);
        auto value = artwork_cache_.get(key);
        if (value.is_valid()) {
            return {
                std::move(value),
                target_owner,
                gpu_artwork_revision(target_owner)};
        }

        if (render_class == 0U &&
            splitter_artwork_fallback_active_) {
            const auto fallback_key = artwork_key_for_row(
                row, splitter_committed_layout_, render_class);
            if (fallback_key != key) {
                value = artwork_cache_.get(fallback_key);
                if (value.is_valid()) {
                    const auto fallback_owner =
                        stage_artwork_owner(fallback_key);
                    return {
                        std::move(value),
                        fallback_owner,
                        gpu_artwork_revision(fallback_owner)};
                }
            }
        }

        const bool single_cover_target =
            render_class == 0U && row == selected_row_ &&
            configuration_.render_mode ==
                lv::RenderMode::single_cover;
        const auto decision = stage_artwork::plan(
            target_owner,
            target_owner,
            false,
            coherent_single_cover_owner_,
            coherent_single_cover_available(),
            single_cover_target);
        if (decision.source ==
                stage_artwork::DisplaySource::retained &&
            decision.has_owner()) {
            return {
                coherent_single_cover_image_,
                decision.presented_owner,
                coherent_single_cover_revision_};
        }
        return {};
    }

    fb2k::imageRef artwork_for_row(
        std::size_t row,
        const Layout& layout,
        std::uint8_t render_class) const noexcept {
        return resolve_artwork_for_row(
                   row, layout, render_class)
            .image;
    }

    void recompute_selected_palette() noexcept {
        // Never display the previous album's palette while this album's art
        // is still loading. The neutral fallback is replaced atomically by
        // the decoded album-derived palette in on_artwork_ready().
        palette_ = {};
        if (selected_row_ != lv::no_album && m_hWnd) {
            const auto layout = current_layout();
            (void)adopt_selected_cover_if_resident(layout);
            const auto image =
                artwork_cache_.get(
                    artwork_key_for_row(
                        selected_row_, layout, 0U));
            if (image.is_valid()) {
                palette_ = palette_from_image(
                    static_cast<Gdiplus::Image*>(
                        image->getNative()));
            }
        }
        invalidate_palette_dependents();
    }

    void invalidate_palette_dependents() noexcept {
        if (!m_hWnd) {
            return;
        }
        constexpr auto dependencies =
            paint_policy::palette_invalidation_plan();
        const auto layout = current_layout();
        if (dependencies.stage) {
            safe_invalidate_rect(layout.stage);
        }
        if (dependencies.toolbar) {
            safe_invalidate_rect(layout.toolbar);
        }
        if (dependencies.header) {
            safe_invalidate_rect(layout.column_header);
        }
        if (dependencies.rows) {
            safe_invalidate_rect(layout.rows);
        }
    }

    void on_artwork_ready(
        const ArtworkCacheRuntime::Key& key) noexcept {
        if (!panel_is_visible()) {
            artwork_refresh_deferred_ = true;
            return;
        }
        const auto token = selected_token();
        if (token != 0U && key.album_token == token &&
            key.render_class == 0U) {
            if (splitter_artwork_fallback_active_ &&
                key == artwork_key_for_row(
                           selected_row_,
                           current_layout(),
                           0U)) {
                splitter_artwork_fallback_active_ = false;
            }
            recompute_selected_palette();
            if (album_art_backdrop_selected()) {
                queue_selected_album_art_backdrop(
                    current_layout(), false);
            }
            return;
        }
        if (key.render_class == 0U) {
            safe_invalidate_rect(current_layout().stage);
            return;
        }
        const auto row = find_projection_by_token(key.album_token);
        if (row == lv::no_album) {
            return;
        }
        const auto visual_row = drilldown::album_visual_row(
            row,
            projection_count(),
            drilldown_state_,
            expanded_track_count());
        safe_invalidate_visual_row(visual_row, current_layout());
    }

    void draw_placeholder_cover(
        Gdiplus::Graphics& graphics,
        std::size_t row,
        const Gdiplus::RectF& bounds,
        float opacity_value) {
        const auto primary =
            palette_.valid
                ? palette_.primary
                : Gdiplus::Color(255, 44, 50, 61);
        const auto secondary =
            palette_.valid ? palette_.secondary : primary;
        const auto opacity =
            std::clamp(opacity_value, 0.0F, 1.0F);
        const auto color = alpha(
            blend(
                shade(primary, -0.22F),
                shade(secondary, -0.48F),
                0.56F),
            static_cast<BYTE>(
                std::lround(240.0F * opacity)));
        if (auto* frame =
                cpu_artwork_frame_resources_.get()) {
            frame->fill_rectangle_cached(
                graphics, bounds, color);
        } else {
            Gdiplus::SolidBrush brush(color);
            graphics.FillRectangle(&brush, bounds);
        }
        (void)row;
    }

    void draw_cover(
        Gdiplus::Graphics& graphics,
        std::size_t row,
        const Layout& layout,
        const Gdiplus::RectF& bounds,
        float opacity_value,
        bool selected,
        std::uint8_t render_class = 0U) {
        if (row == lv::no_album || bounds.Width <= 1.0F ||
            bounds.Height <= 1.0F) {
            return;
        }
        const float opacity =
            std::clamp(opacity_value, 0.0F, 1.0F);
        const auto frame_plan = frame_style::resolve(
            bounds.Width,
            bounds.Height,
            dpi_scale(m_hWnd),
            configuration_.artwork_border_weight,
            configuration_.artwork_shadow_depth,
            configuration_.artwork_border_tone);
        if (!frame_plan.valid()) {
            return;
        }
        const auto& metrics = frame_plan.geometry;
        const auto primary =
            palette_.valid
                ? palette_.primary
                : Gdiplus::Color(255, 30, 36, 47);
        const auto secondary =
            palette_.valid
                ? palette_.secondary
                : Gdiplus::Color(255, 8, 11, 16);
        const auto accent =
            palette_.valid
                ? palette_.accent
                : Gdiplus::Color(255, 215, 222, 232);
        const auto border_tone = artwork_frame_tone(
            frame_plan.border_tone,
            selected,
            primary,
            accent);
        const auto dark = shade(
            blend(primary, secondary, 0.62F), -0.52F);
        const auto surround = [&bounds](
                                  float spread,
                                  float offset_y) noexcept {
            return Gdiplus::RectF(
                bounds.X - spread,
                bounds.Y - spread + offset_y,
                bounds.Width + spread * 2.0F,
                bounds.Height + spread * 2.0F);
        };

        auto* const frame = cpu_artwork_frame_resources_.get();
        if (frame) {
            if (frame_plan.draw_ambient_shadow) {
                const auto ambient = surround(
                    metrics.ambient_spread,
                    metrics.ambient_offset_y);
                frame->fill_round_cached(
                    graphics,
                    ambient,
                    metrics.corner_radius +
                        metrics.ambient_spread,
                    Gdiplus::Color(
                        scaled_alpha(
                            frame_plan.ambient_alpha,
                            opacity),
                        0,
                        0,
                        0));
            }
            if (frame_plan.draw_contact_shadow) {
                const auto contact = surround(
                    metrics.contact_spread,
                    metrics.contact_offset_y);
                frame->fill_round_cached(
                    graphics,
                    contact,
                    metrics.corner_radius +
                        metrics.contact_spread,
                    Gdiplus::Color(
                        scaled_alpha(
                            frame_plan.contact_alpha,
                            opacity),
                        0,
                        0,
                        0));
            }
            if (selected &&
                frame_plan.draw_selection_halo) {
                const auto halo_bounds = surround(
                    metrics.selection_halo_spread, 0.0F);
                frame->stroke_round_cached(
                    graphics,
                    halo_bounds,
                    metrics.corner_radius +
                        metrics.selection_halo_spread,
                    frame->halo,
                    alpha(
                        border_tone,
                        scaled_alpha(
                            frame_plan.selection_halo_alpha,
                            opacity)),
                    metrics.selection_halo_width);
            }
            frame->fill_round_cached(
                graphics,
                bounds,
                metrics.corner_radius,
                alpha(dark, scaled_alpha(248U, opacity)));
        } else {
            fill_round(
                graphics,
                bounds,
                metrics.corner_radius,
                alpha(dark, scaled_alpha(248U, opacity)));
        }

        const Gdiplus::RectF image_bounds(
            bounds.X + metrics.image_inset,
            bounds.Y + metrics.image_inset,
            std::max(
                0.0F,
                bounds.Width - metrics.image_inset * 2.0F),
            std::max(
                0.0F,
                bounds.Height - metrics.image_inset * 2.0F));
        const auto image =
            artwork_for_row(row, layout, render_class);
        if (image.is_valid()) {
            draw_image_contained(
                graphics,
                static_cast<Gdiplus::Image*>(image->getNative()),
                image_bounds,
                opacity);
        } else {
            draw_placeholder_cover(
                graphics, row, image_bounds, opacity);
        }
        if (frame && frame_plan.draw_edge) {
            frame->stroke_round_cached(
                graphics,
                bounds,
                metrics.corner_radius,
                frame->edge,
                alpha(
                    border_tone,
                    scaled_alpha(
                        selected
                            ? frame_plan.selected_edge_alpha
                            : frame_plan.unselected_edge_alpha,
                        opacity)),
                metrics.edge_width);
        }
    }

    static bool draw_image_aspect_fill_cpu(
        Gdiplus::Graphics& graphics,
        const Gdiplus::Image* image,
        const Gdiplus::RectF& bounds) noexcept {
        if (!image ||
            bounds.Width <= 0.0F ||
            bounds.Height <= 0.0F) {
            return false;
        }
        auto* const mutable_image =
            const_cast<Gdiplus::Image*>(image);
        const float source_width = static_cast<float>(
            mutable_image->GetWidth());
        const float source_height = static_cast<float>(
            mutable_image->GetHeight());
        if (source_width <= 0.0F || source_height <= 0.0F) {
            return false;
        }

        float source_x = 0.0F;
        float source_y = 0.0F;
        float crop_width = source_width;
        float crop_height = source_height;
        const float target_aspect =
            bounds.Width / bounds.Height;
        const float source_aspect = source_width / source_height;
        if (source_aspect > target_aspect) {
            crop_width = source_height * target_aspect;
            source_x = (source_width - crop_width) * 0.5F;
        } else {
            crop_height = source_width / target_aspect;
            source_y = (source_height - crop_height) * 0.5F;
        }

        graphics.SetInterpolationMode(
            Gdiplus::InterpolationModeHighQualityBilinear);
        return graphics.DrawImage(
                   mutable_image,
                   bounds,
                   source_x,
                   source_y,
                   crop_width,
                   crop_height,
                   Gdiplus::UnitPixel) == Gdiplus::Ok;
    }

    bool draw_album_art_backdrop_cpu(
        Gdiplus::Graphics& graphics,
        const Gdiplus::RectF& bounds) const {
        if (!album_art_backdrop_selected()) {
            return false;
        }
        if (album_art_backdrop_direct_ready()) {
            auto* exact = static_cast<Gdiplus::Image*>(
                album_art_backdrop_direct_owner_->getNative());
            return draw_image_aspect_fill_cpu(
                graphics, exact, bounds);
        }
        if (!album_art_backdrop_presentable()) {
            return false;
        }
        return draw_image_aspect_fill_cpu(
            graphics,
            album_art_backdrop_.get(),
            bounds);
    }

    void draw_stage_background(
        Gdiplus::Graphics& graphics,
        const Layout& layout,
        bool include_custom_media = true) {
        if (layout.stage.Width <= 0.0F ||
            layout.stage.Height <= 0.0F) {
            return;
        }
        const auto primary =
            palette_.valid
                ? palette_.primary
                : Gdiplus::Color(255, 30, 36, 47);
        const auto secondary =
            palette_.valid
                ? palette_.secondary
                : Gdiplus::Color(255, 10, 12, 17);
        const auto media_plan = background_policy::compose(
            static_cast<std::int32_t>(
                configuration_.background_source),
            background_media_.valid(),
            configuration_.background_tint_percent,
            configuration_.background_scrim_percent,
            configuration_.glass_strength_percent);
        const auto fill_stage = [&](Gdiplus::Color color) {
            if (auto* frame =
                    cpu_artwork_frame_resources_.get()) {
                frame->fill_rectangle_cached(
                    graphics, layout.stage, color);
            } else {
                Gdiplus::SolidBrush brush(color);
                graphics.FillRectangle(&brush, layout.stage);
            }
        };

        if (!media_plan.draw_custom_raster) {
            fill_stage(
                media_plan.draw_album_art &&
                        album_art_backdrop_uniform_ready()
                    ? palette_.mean
                    : blend(
                          shade(primary, -0.68F),
                          shade(secondary, -0.78F),
                          0.5F));
        }
        if (media_plan.draw_custom_raster) {
            if (include_custom_media) {
                background_media_.draw_aspect_fill(
                    graphics, layout.stage);
            }
        } else if (media_plan.draw_album_art) {
            (void)draw_album_art_backdrop_cpu(
                graphics, layout.stage);
        }

        if (media_plan.tint_alpha > 0U) {
            fill_stage(alpha(
                blend(
                    shade(primary, -0.18F),
                    shade(secondary, -0.28F),
                    0.42F),
                media_plan.tint_alpha));
        }
        if (media_plan.scrim_alpha > 0U) {
            fill_stage(Gdiplus::Color(
                media_plan.scrim_alpha, 0, 0, 0));
        }
        if (media_plan.glass_alpha > 0U) {
            fill_stage(alpha(
                blend(
                    Gdiplus::Color(255, 244, 248, 252),
                    primary,
                    0.12F),
                media_plan.glass_alpha));
        }
    }

    void draw_single_cover(
        Gdiplus::Graphics& graphics,
        const Layout& layout) {
        draw_cover(
            graphics,
            selected_row_,
            layout,
            single_cover_bounds(layout),
            1.0F,
            true);
    }

    void draw_mosaic(
        Gdiplus::Graphics& graphics,
        const Layout& layout) {
        const auto plan = mosaic_plan(layout);
        for (std::size_t paint_index = 0U;
             paint_index < plan.visible_count();
             ++paint_index) {
            const auto row = plan.paint_row_at(paint_index);
            if (row == lv::no_album) {
                continue;
            }
            const auto cell = plan.bounds_for_row(row);
            draw_cover(
                graphics,
                row,
                layout,
                Gdiplus::RectF(
                    cell.x, cell.y, cell.width, cell.height),
                row == selected_row_ ? 1.0F : 0.82F,
                row == selected_row_);
        }
    }

    void draw_stage(
        Gdiplus::Graphics& graphics,
        const Layout& layout,
        bool include_custom_media = true) {
        if (!lv::stage_policy::should_render(
                projection_count(), selected_row_)) {
            // No dice, random-album prompt, status copy, or stale artwork.
            // render_scene() has already cleared this region to black.
            return;
        }
        draw_stage_background(
            graphics, layout, include_custom_media);
        if (configuration_.render_mode ==
                lv::RenderMode::mosaic_wall) {
            draw_mosaic(graphics, layout);
        } else {
            draw_single_cover(graphics, layout);
        }
    }


    Columns calculate_columns(const Layout& layout) const noexcept {
        Columns columns;
        const auto assign = [](
                                const layout_policy::HorizontalBand& band,
                                bool visible,
                                float& x,
                                float& width) noexcept {
            x = static_cast<float>(band.x);
            width = visible
                        ? static_cast<float>(band.width)
                        : 0.0f;
        };
        columns.left = static_cast<float>(
            layout.policy.columns.album.x);
        assign(
            layout.policy.columns.thumbnail,
            layout.show_thumbnail,
            columns.thumbnail_x,
            columns.thumbnail_width);
        assign(
            layout.policy.columns.artist,
            layout.show_artist,
            columns.artist_x,
            columns.artist_width);
        assign(
            layout.policy.columns.album,
            layout.policy.columns.show_album,
            columns.album_x,
            columns.album_width);
        assign(
            layout.policy.columns.year,
            layout.show_year,
            columns.year_x,
            columns.year_width);
        assign(
            layout.policy.columns.tracks,
            layout.show_tracks,
            columns.tracks_x,
            columns.tracks_width);
        return columns;
    }

    void draw_toolbar(
        Gdiplus::Graphics& graphics,
        const Layout& layout) {
        const float scale = dpi_scale(m_hWnd);
        Gdiplus::SolidBrush toolbar_brush(
            Gdiplus::Color(255, 8, 10, 14));
        graphics.FillRectangle(&toolbar_brush, layout.toolbar);

        const auto search_fill =
            search_has_focus_
                ? Gdiplus::Color(255, 17, 20, 26)
                : Gdiplus::Color(255, 11, 14, 19);
        fill_round(
            graphics,
            layout.search,
            std::min(10.0f * scale, layout.search.Height * 0.5f),
            search_fill);
        stroke_round(
            graphics,
            layout.search,
            std::min(10.0f * scale, layout.search.Height * 0.5f),
            search_has_focus_
                ? alpha(
                      palette_.valid
                          ? palette_.accent
                          : Gdiplus::Color(255, 210, 217, 228),
                      175)
                : Gdiplus::Color(68, 255, 255, 255),
            search_has_focus_ ? 1.5f * scale : 1.0f * scale);
        const Gdiplus::RectF glass(
            layout.search.X + 10.0f * scale,
            layout.search.Y + layout.search.Height * 0.5f -
                5.0f * scale,
            10.0f * scale,
            10.0f * scale);
        Gdiplus::Pen icon_pen(
            Gdiplus::Color(180, 220, 225, 234),
            1.5f * scale);
        graphics.DrawEllipse(&icon_pen, glass);
        graphics.DrawLine(
            &icon_pen,
            glass.GetRight() - 1.0f * scale,
            glass.GetBottom() - 1.0f * scale,
            glass.GetRight() + 4.0f * scale,
            glass.GetBottom() + 4.0f * scale);
        if (lv::ui_text::should_draw_search_text(search_text_)) {
            draw_text(
                graphics,
                search_text_,
                Gdiplus::RectF(
                    layout.search.X + 31.0f * scale,
                    layout.search.Y,
                    std::max(
                        0.0f,
                        layout.search.Width - 45.0f * scale),
                    layout.search.Height),
                visual_style::search_font_size_dip * scale,
                style_color(visual_style::search_text),
                Gdiplus::FontStyleRegular,
                Gdiplus::StringAlignmentNear,
                Gdiplus::StringAlignmentCenter,
                false,
                true);
        }
    }

    void draw_column_separators(
        Gdiplus::Graphics& graphics,
        const Layout& layout) {
        const auto bands =
            layout_policy::table_column_bands(layout.policy);
        const auto visibility =
            layout_policy::table_column_visibility(layout.policy);
        const float scale = dpi_scale(m_hWnd);
        std::size_t previous =
            table_interaction::column_count;
        for (std::size_t index = 0U;
             index < table_interaction::column_count;
             ++index) {
            if (!visibility.values[index]) {
                continue;
            }
            if (previous != table_interaction::column_count) {
                const int left_right =
                    bands[previous].x +
                    std::max(0, bands[previous].width);
                const int boundary =
                    left_right +
                    (bands[index].x - left_right) / 2;
                const auto left = layout_policy::layout_column(
                    static_cast<table_interaction::Column>(
                        previous));
                const auto right = layout_policy::layout_column(
                    static_cast<table_interaction::Column>(index));
                const bool dragging =
                    column_dragging_ &&
                    column_drag_left_ == left &&
                    column_drag_right_ == right;
                const bool hovered =
                    column_separator_hover_.hit &&
                    column_separator_hover_.left == left &&
                    column_separator_hover_.right == right;
                const auto color =
                    dragging || hovered
                        ? alpha(
                              palette_.valid
                                  ? palette_.accent
                                  : Gdiplus::Color(
                                        255, 218, 225, 236),
                              dragging ? 210 : 142)
                        : Gdiplus::Color(
                              34, 255, 255, 255);
                Gdiplus::Pen separator(
                    color,
                    dragging
                        ? 2.0F * scale
                        : hovered ? 1.5F * scale : 1.0F);
                graphics.DrawLine(
                    &separator,
                    static_cast<float>(boundary),
                    layout.column_header.Y + 5.0F * scale,
                    static_cast<float>(boundary),
                    layout.column_header.GetBottom() -
                        5.0F * scale);
            }
            previous = index;
        }
    }

    void draw_column_header(
        Gdiplus::Graphics& graphics,
        const Layout& layout,
        const Columns& columns) {
        const float scale = dpi_scale(m_hWnd);
        Gdiplus::SolidBrush header(
            Gdiplus::Color(255, 11, 13, 18));
        graphics.FillRectangle(&header, layout.column_header);
        const auto label_color =
            style_color(visual_style::column_header);
        if (layout.show_thumbnail) {
            draw_text(
                graphics,
                L"COVER",
                Gdiplus::RectF(
                    columns.thumbnail_x,
                    layout.column_header.Y,
                    columns.thumbnail_width,
                    layout.column_header.Height),
                visual_style::header_font_size_dip * scale,
                label_color,
                Gdiplus::FontStyleRegular,
                Gdiplus::StringAlignmentNear,
                Gdiplus::StringAlignmentCenter,
                false,
                true);
        }
        if (layout.show_artist) {
            draw_text(
                graphics,
                L"ARTIST",
                Gdiplus::RectF(
                    columns.artist_x,
                    layout.column_header.Y,
                    columns.artist_width,
                    layout.column_header.Height),
                visual_style::header_font_size_dip * scale,
                label_color,
                Gdiplus::FontStyleRegular,
                Gdiplus::StringAlignmentNear,
                Gdiplus::StringAlignmentCenter,
                false,
                true);
        }
        draw_text(
            graphics,
            library_refresh_unavailable_
                ? L"LIBRARY REFRESH UNAVAILABLE"
                : L"ALBUM",
            Gdiplus::RectF(
                columns.album_x,
                layout.column_header.Y,
                columns.album_width,
                layout.column_header.Height),
            visual_style::header_font_size_dip * scale,
            label_color,
            Gdiplus::FontStyleRegular,
            Gdiplus::StringAlignmentNear,
            Gdiplus::StringAlignmentCenter,
            false,
            true);
        if (layout.show_year) {
            draw_text(
                graphics,
                L"YEAR",
                Gdiplus::RectF(
                    columns.year_x,
                    layout.column_header.Y,
                    columns.year_width,
                    layout.column_header.Height),
                visual_style::header_font_size_dip * scale,
                label_color,
                Gdiplus::FontStyleRegular,
                Gdiplus::StringAlignmentFar,
                Gdiplus::StringAlignmentCenter,
                false,
                true);
        }
        if (layout.show_tracks) {
            draw_text(
                graphics,
                L"TRACKS",
                Gdiplus::RectF(
                    columns.tracks_x,
                    layout.column_header.Y,
                    columns.tracks_width,
                    layout.column_header.Height),
                visual_style::header_font_size_dip * scale,
                label_color,
                Gdiplus::FontStyleRegular,
                Gdiplus::StringAlignmentFar,
                Gdiplus::StringAlignmentCenter,
                false,
                true);
        }
        draw_column_separators(graphics, layout);
        Gdiplus::Pen line(
            Gdiplus::Color(54, 255, 255, 255),
            1.0f);
        graphics.DrawLine(
            &line,
            layout.column_header.X,
            layout.column_header.GetBottom() - 1.0f,
            layout.column_header.GetRight(),
            layout.column_header.GetBottom() - 1.0f);
    }

    void draw_title_with_marquee(
        Gdiplus::Graphics& graphics,
        std::wstring_view title,
        const Gdiplus::RectF& cell,
        float font_size,
        Gdiplus::Color color,
        std::size_t visual_row,
        std::uint64_t stable_album_token,
        table_interaction::MarqueeItem item,
        std::size_t track_index =
            table_interaction::no_row) {
        if (!marquee_animates_row(
                visual_row, stable_album_token,
                item, track_index)) {
            draw_text(
                graphics,
                title,
                cell,
                font_size,
                color,
                Gdiplus::FontStyleRegular,
                Gdiplus::StringAlignmentNear,
                Gdiplus::StringAlignmentCenter,
                false,
                true);
            return;
        }
        const auto saved = graphics.Save();
        graphics.SetClip(
            cell, Gdiplus::CombineModeIntersect);
        const float safety =
            4.0F * dpi_scale(m_hWnd);
        draw_text(
            graphics,
            title,
            Gdiplus::RectF(
                cell.X - marquee_plan_.offset_px,
                cell.Y,
                marquee_text_extent_px(cell.Width) + safety,
                cell.Height),
            font_size,
            color,
            Gdiplus::FontStyleRegular,
            Gdiplus::StringAlignmentNear,
            Gdiplus::StringAlignmentCenter,
            false,
            true);
        graphics.Restore(saved);
    }

    void draw_rows(
        Gdiplus::Graphics& graphics,
        const Layout& layout,
        const Columns& columns,
        const paint_policy::PaintPlan& paint_plan,
        const Gdiplus::RectF& dirty_bounds) {
        Gdiplus::SolidBrush black(
            Gdiplus::Color(255, 5, 7, 10));
        const auto dirty_rows = paint_policy::intersection(
            paint_rect(layout.rows),
            paint_rect(dirty_bounds));
        if (dirty_rows.valid()) {
            graphics.FillRectangle(
                &black, graphics_rect(dirty_rows));
        }
        const auto display_rows = visual_row_count();
        if (display_rows == 0U ||
            layout.row_height <= 0.0f) {
            return;
        }

        const auto save = graphics.Save();
        graphics.SetClip(
            layout.rows,
            Gdiplus::CombineModeIntersect);
        const auto rows_visible = visible_rows(layout);
        const auto window = table_row_window(layout);
        const float scale = dpi_scale(m_hWnd);
        const auto playing_row =
            projection_row_for_runtime(playing_runtime_index_);
        const auto paint_begin = std::max(
            window.render_begin,
            first_visible_row_ +
                paint_plan.first_visible_row_offset);
        const auto paint_end = std::min(
            window.render_end,
            first_visible_row_ +
                paint_plan.visible_row_offset_end);
        for (std::size_t visual_row = paint_begin;
             visual_row < paint_end;
             ++visual_row) {
            const auto mapped = visual_row_at(visual_row);
            if (!mapped.valid()) {
                continue;
            }
            const auto row = mapped.album;
            const auto* album = album_for_projection(row);
            if (!album) {
                continue;
            }
            const float y =
                layout.rows.Y +
                static_cast<float>(
                    static_cast<std::int64_t>(visual_row) -
                    static_cast<std::int64_t>(
                        first_visible_row_)) *
                    layout.row_height;
            const Gdiplus::RectF row_bounds(
                layout.rows.X,
                y,
                layout.rows.Width,
                layout.row_height);
            if (mapped.kind == drilldown::RowKind::track) {
                const auto* runtime =
                    runtime_album_for_projection(mapped.album);
                if (!runtime ||
                    mapped.track >= runtime->track_rows.size()) {
                    continue;
                }
                const auto& track =
                    runtime->track_rows[mapped.track];
                const bool focused =
                    mapped.track ==
                    drilldown_state_.focused_track;
                const auto nested_base =
                    visual_row % 2U == 0U
                        ? Gdiplus::Color(255, 8, 11, 15)
                        : Gdiplus::Color(255, 11, 14, 19);
                const auto nested_tint =
                    palette_.valid
                        ? blend(
                              nested_base,
                              shade(palette_.primary, -0.34f),
                              focused ? 0.44f : 0.18f)
                        : nested_base;
                Gdiplus::SolidBrush nested(
                    focused
                        ? alpha(nested_tint, 252)
                        : nested_tint);
                graphics.FillRectangle(&nested, row_bounds);
                Gdiplus::SolidBrush group_rail(
                    alpha(
                        palette_.valid
                            ? palette_.accent
                            : Gdiplus::Color(
                                  255, 215, 222, 233),
                        focused
                            ? visual_style::
                                  focused_track_rail_alpha
                            : visual_style::
                                  expanded_track_rail_alpha));
                graphics.FillRectangle(
                    &group_rail,
                    Gdiplus::RectF(
                        row_bounds.X,
                        row_bounds.Y,
                        (focused ? 3.0f : 1.5f) * scale,
                        row_bounds.Height));

                const bool playing_track =
                    playback_track_.is_valid() &&
                    track.handle.is_valid() &&
                    playback_track_.get_ptr() ==
                        track.handle.get_ptr();
                if (playing_track) {
                    const float cx = 10.0f * scale;
                    const float cy =
                        row_bounds.Y +
                        row_bounds.Height * 0.5f;
                    std::array<Gdiplus::PointF, 3> triangle{
                        Gdiplus::PointF(
                            cx, cy - 3.0f * scale),
                        Gdiplus::PointF(
                            cx, cy + 3.0f * scale),
                        Gdiplus::PointF(
                            cx + 5.0f * scale, cy)};
                    Gdiplus::SolidBrush playing(
                        palette_.valid
                            ? palette_.accent
                            : Gdiplus::Color(
                                  255, 224, 229, 237));
                    graphics.FillPolygon(
                        &playing,
                        triangle.data(),
                        static_cast<INT>(triangle.size()));
                }

                const float number_x =
                    row_bounds.X + 20.0f * scale;
                const auto title_cell =
                    track_title_cell(layout, columns, row_bounds);
                const float title_x = title_cell.X;
                const float duration_width = 58.0f * scale;
                const float duration_x =
                    row_bounds.GetRight() -
                    duration_width - 13.0f * scale;
                wchar_t track_number[32]{};
                const int track_number_length = swprintf_s(
                    track_number,
                    L"%llu",
                    static_cast<unsigned long long>(
                        mapped.track + 1U));
                draw_text(
                    graphics,
                    track_number_length > 0
                        ? std::wstring_view(
                              track_number,
                              static_cast<std::size_t>(
                                  track_number_length))
                        : std::wstring_view(L"?"),
                    Gdiplus::RectF(
                        number_x,
                        row_bounds.Y,
                        std::max(
                            0.0f,
                            title_x - number_x -
                                10.0f * scale),
                        row_bounds.Height),
                    visual_style::secondary_font_size_dip * scale,
                    focused
                        ? style_color(
                              visual_style::row_primary)
                        : style_color(
                              visual_style::row_secondary),
                    Gdiplus::FontStyleRegular,
                    Gdiplus::StringAlignmentNear,
                    Gdiplus::StringAlignmentCenter,
                    false,
                    false);
                draw_title_with_marquee(
                    graphics,
                    track.title.empty()
                        ? L"Unknown title"
                        : track.title,
                    title_cell,
                    visual_style::row_font_size_dip * scale,
                    focused
                        ? Gdiplus::Color(
                              255, 251, 252, 254)
                        : style_color(
                              visual_style::row_primary),
                    visual_row,
                    album->stable_id,
                    table_interaction::MarqueeItem::track,
                    mapped.track);
                wchar_t duration_text[32]{};
                draw_text(
                    graphics,
                    track_duration(
                        track.length_seconds, duration_text),
                    Gdiplus::RectF(
                        duration_x,
                        row_bounds.Y,
                        duration_width,
                        row_bounds.Height),
                    visual_style::secondary_font_size_dip * scale,
                    focused
                        ? alpha(
                              palette_.valid
                                  ? shade(
                                        palette_.accent,
                                        0.24f)
                                  : Gdiplus::Color(
                                        255, 224, 230, 238),
                              244)
                        : style_color(
                              visual_style::row_secondary),
                    Gdiplus::FontStyleRegular,
                    Gdiplus::StringAlignmentFar,
                    Gdiplus::StringAlignmentCenter,
                    false,
                    false);
                Gdiplus::Pen nested_separator(
                    Gdiplus::Color(29, 255, 255, 255),
                    1.0f);
                graphics.DrawLine(
                    &nested_separator,
                    row_bounds.X + 20.0f * scale,
                    row_bounds.GetBottom() - 1.0f,
                    row_bounds.GetRight(),
                    row_bounds.GetBottom() - 1.0f);
                continue;
            }
            const bool expanded_header =
                row == selected_row_ &&
                drilldown::is_expanded(
                    drilldown_state_, projection_count());
            if (row == selected_row_) {
                const auto start =
                    alpha(
                        palette_.valid
                            ? shade(
                                  palette_.primary,
                                  expanded_header ? -0.68f : -0.42f)
                            : Gdiplus::Color(255, 42, 50, 63),
                        expanded_header ? 238 : 244);
                const auto end =
                    alpha(
                        palette_.valid
                            ? shade(
                                  palette_.secondary,
                                  expanded_header ? -0.72f : -0.58f)
                            : Gdiplus::Color(255, 16, 20, 28),
                        expanded_header ? 242 : 248);
                Gdiplus::LinearGradientBrush active(
                    Gdiplus::PointF(
                        row_bounds.X, row_bounds.Y),
                    Gdiplus::PointF(
                        row_bounds.GetRight(), row_bounds.Y),
                    start,
                    end);
                graphics.FillRectangle(&active, row_bounds);
                Gdiplus::SolidBrush accent_brush(
                    palette_.valid
                        ? palette_.accent
                        : Gdiplus::Color(255, 215, 222, 233));
                graphics.FillRectangle(
                    &accent_brush,
                    Gdiplus::RectF(
                        row_bounds.X,
                        row_bounds.Y,
                        (expanded_header ? 1.5f : 3.0f) * scale,
                        row_bounds.Height));
                if (expanded_header) {
                    Gdiplus::Pen group_rule(
                        alpha(
                            palette_.valid
                                ? palette_.accent
                                : Gdiplus::Color(
                                      255, 215, 222, 233),
                            104),
                        1.0f);
                    graphics.DrawLine(
                        &group_rule,
                        row_bounds.X,
                        row_bounds.GetBottom() - 1.0f,
                        row_bounds.GetRight(),
                        row_bounds.GetBottom() - 1.0f);
                }
            } else {
                Gdiplus::SolidBrush stripe(
                    visual_row % 2U == 0U
                        ? Gdiplus::Color(255, 7, 9, 13)
                        : Gdiplus::Color(255, 10, 12, 17));
                graphics.FillRectangle(&stripe, row_bounds);
            }
            if (row == playing_row) {
                const float cx =
                    7.0f * scale;
                const float cy =
                    row_bounds.Y + row_bounds.Height * 0.5f;
                std::array<Gdiplus::PointF, 3> triangle{
                    Gdiplus::PointF(cx, cy - 4.0f * scale),
                    Gdiplus::PointF(cx, cy + 4.0f * scale),
                    Gdiplus::PointF(cx + 6.0f * scale, cy)};
                Gdiplus::SolidBrush playing(
                    palette_.valid
                        ? palette_.accent
                        : Gdiplus::Color(255, 222, 227, 235));
                graphics.FillPolygon(
                    &playing,
                    triangle.data(),
                    static_cast<INT>(triangle.size()));
            }

            const float text_y = row_bounds.Y;
            const float text_h = row_bounds.Height;
            if (layout.show_thumbnail) {
                const float side = std::min(
                    layout.thumbnail,
                    row_bounds.Height - 4.0f * scale);
                const Gdiplus::RectF thumb(
                    columns.thumbnail_x,
                    row_bounds.Y +
                        (row_bounds.Height - side) * 0.5f,
                    side,
                    side);
                const auto image =
                    artwork_for_row(row, layout, 1U);
                if (image.is_valid()) {
                    draw_image_contained(
                        graphics,
                        static_cast<Gdiplus::Image*>(
                            image->getNative()),
                        thumb,
                        1.0f);
                } else {
                    draw_placeholder_cover(
                        graphics, row, thumb, 0.78f);
                }
            }
            const auto main_color =
                row == selected_row_
                    ? Gdiplus::Color(255, 249, 250, 252)
                    : style_color(visual_style::row_primary);
            const auto minor_color =
                row == selected_row_
                    ? alpha(
                          palette_.valid
                              ? shade(palette_.accent, 0.24f)
                              : Gdiplus::Color(255, 220, 226, 235),
                          240)
                    : style_color(visual_style::row_secondary);
            if (layout.show_artist) {
                draw_text(
                    graphics,
                    album->artist.empty()
                        ? L"Unknown artist"
                        : album->artist,
                    Gdiplus::RectF(
                        columns.artist_x,
                        text_y,
                        columns.artist_width,
                        text_h),
                    visual_style::row_font_size_dip * scale,
                    main_color,
                    Gdiplus::FontStyleRegular,
                    Gdiplus::StringAlignmentNear,
                    Gdiplus::StringAlignmentCenter,
                    false,
                    true);
            }
            draw_title_with_marquee(
                graphics,
                album->album,
                Gdiplus::RectF(
                    columns.album_x,
                    text_y,
                    columns.album_width,
                    text_h),
                visual_style::row_font_size_dip * scale,
                main_color,
                visual_row,
                album->stable_id,
                table_interaction::MarqueeItem::album);
            if (layout.show_year) {
                draw_text(
                    graphics,
                    album->year.empty()
                        ? lv::ui_text::unknown_year
                        : album->year,
                    Gdiplus::RectF(
                        columns.year_x,
                        text_y,
                        columns.year_width,
                        text_h),
                    visual_style::secondary_font_size_dip * scale,
                    minor_color,
                    Gdiplus::FontStyleRegular,
                    Gdiplus::StringAlignmentFar,
                    Gdiplus::StringAlignmentCenter,
                    false,
                    true);
            }
            if (layout.show_tracks) {
                wchar_t duration_text[64]{};
                const auto duration = compact_duration(
                    album->total_seconds, duration_text);
                wchar_t detail_text[96]{};
                const int detail_length = swprintf_s(
                    detail_text,
                    L"%u%ls%.*ls",
                    album->track_count,
                    lv::ui_text::track_details_separator,
                    static_cast<int>(duration.size()),
                    duration.data());
                draw_text(
                    graphics,
                    detail_length > 0
                        ? std::wstring_view(
                              detail_text,
                              static_cast<std::size_t>(
                                  detail_length))
                        : duration,
                    Gdiplus::RectF(
                        columns.tracks_x,
                        text_y,
                        columns.tracks_width,
                        text_h),
                    visual_style::details_font_size_dip * scale,
                    minor_color,
                    Gdiplus::FontStyleRegular,
                    Gdiplus::StringAlignmentFar,
                    Gdiplus::StringAlignmentCenter,
                    false,
                    true);
            }
            Gdiplus::Pen separator(
                Gdiplus::Color(23, 255, 255, 255),
                1.0f);
            graphics.DrawLine(
                &separator,
                row_bounds.X,
                row_bounds.GetBottom() - 1.0f,
                row_bounds.GetRight(),
                row_bounds.GetBottom() - 1.0f);
        }

        if (display_rows > rows_visible &&
            layout.rows.Height > 0.0f) {
            const float track_width = 3.0f * scale;
            const float thumb_height = std::max(
                20.0f * scale,
                    layout.rows.Height *
                    static_cast<float>(rows_visible) /
                    static_cast<float>(display_rows));
            const float travel =
                std::max(0.0f, layout.rows.Height - thumb_height);
            const auto maximum =
                lv::virtualization_policy::maximum_first_row(
                    display_rows, rows_visible);
            const float ratio =
                maximum == 0U
                    ? 0.0f
                    : static_cast<float>(first_visible_row_) /
                          static_cast<float>(maximum);
            fill_round(
                graphics,
                Gdiplus::RectF(
                    layout.rows.GetRight() -
                        6.0f * scale,
                    layout.rows.Y + ratio * travel,
                    track_width,
                    thumb_height),
                track_width * 0.5f,
                Gdiplus::Color(105, 224, 228, 236));
        }
        graphics.Restore(save);
    }

    Gdiplus::RectF splitter_grip_bounds(
        const Layout& layout) const noexcept {
        const auto grip =
            layout_policy::splitter_grip_rect(layout.policy);
        return {
            static_cast<float>(grip.x),
            static_cast<float>(grip.y),
            static_cast<float>(grip.width),
            static_cast<float>(grip.height)};
    }


    Gdiplus::Color splitter_grip_color(
        bool dragging,
        bool hovered) const noexcept {
        const auto accent =
            palette_.valid
                ? palette_.accent
                : Gdiplus::Color(255, 215, 222, 232);
        return dragging
                   ? alpha(accent, 232)
                   : hovered
                         ? alpha(accent, 184)
                         : Gdiplus::Color(92, 222, 227, 236);
    }

    void draw_splitter_grip_shape(
        Gdiplus::Graphics& graphics,
        const Gdiplus::RectF& bounds,
        bool dragging,
        bool hovered) {
        if (bounds.Width <= 0.0F || bounds.Height <= 0.0F) {
            return;
        }
        const auto color =
            splitter_grip_color(dragging, hovered);
        if (auto* frame =
                cpu_artwork_frame_resources_.get()) {
            frame->fill_round_cached(
                graphics,
                bounds,
                bounds.Height * 0.5F,
                color);
        } else {
            fill_round(
                graphics,
                bounds,
                bounds.Height * 0.5F,
                color);
        }
    }

    void draw_splitter_grips(
        Gdiplus::Graphics& graphics,
        const Layout& layout) {
        draw_splitter_grip_shape(
            graphics,
            splitter_grip_bounds(layout),
            splitter_dragging_,
            splitter_hovered_);
    }

    bool gpu_draw_splitter_grip_shape(
        const Gdiplus::RectF& bounds,
        bool dragging,
        bool hovered) noexcept {
        if (bounds.Width <= 0.0F || bounds.Height <= 0.0F) {
            return true;
        }
        return gpu_scene_resources_.fill_rounded_rectangle(
            d2d_rect(bounds),
            bounds.Height * 0.5F,
            d2d_color(splitter_grip_color(dragging, hovered)));
    }

    bool gpu_draw_splitter_grips(
        const Layout& layout) noexcept {
        return gpu_draw_splitter_grip_shape(
            splitter_grip_bounds(layout),
            splitter_dragging_,
            splitter_hovered_);
    }

    void render_scene(
        Gdiplus::Graphics& graphics,
        const Layout& layout,
        const Gdiplus::RectF& dirty_bounds) {
        const auto plan = paint_policy::plan(
            paint_rect(dirty_bounds),
            paint_rect(layout.stage),
            paint_rect(layout.toolbar),
            paint_rect(layout.column_header),
            paint_rect(layout.rows),
            layout.row_height,
            painted_rows(layout));
        if (plan.dirty_pixels == 0U) {
            return;
        }
        FontCacheScope font_scope(font_cache_);
        const auto saved = graphics.Save();
        graphics.SetClip(
            dirty_bounds, Gdiplus::CombineModeReplace);
        graphics.SetSmoothingMode(
            Gdiplus::SmoothingModeAntiAlias);
        graphics.SetInterpolationMode(
            Gdiplus::InterpolationModeHighQualityBicubic);
        graphics.SetPixelOffsetMode(
            Gdiplus::PixelOffsetModeHighQuality);
        graphics.SetTextRenderingHint(
            Gdiplus::TextRenderingHintClearTypeGridFit);
        Gdiplus::SolidBrush clear(
            Gdiplus::Color(255, 3, 4, 7));
        graphics.FillRectangle(&clear, dirty_bounds);
        if (plan.draw_stage) {
            draw_stage(graphics, layout);
        }
        if (plan.draw_toolbar) {
            draw_toolbar(graphics, layout);
        }
        const bool needs_columns =
            plan.draw_header || plan.draw_rows;
        const auto columns =
            needs_columns ? calculate_columns(layout) : Columns{};
        if (plan.draw_header) {
            draw_column_header(graphics, layout, columns);
        }
        if (plan.draw_rows) {
            draw_rows(
                graphics, layout, columns, plan, dirty_bounds);
        }
        draw_splitter_grips(graphics, layout);
        graphics.Restore(saved);
    }

    struct GpuArtworkFrameEntry final {
        std::size_t row = lv::no_album;
        std::uint8_t render_class = 0U;
        fb2k::imageRef image;
        stage_artwork::OwnerKey presented_owner{};
        const Gdiplus::Bitmap* bitmap = nullptr;
        std::uint64_t revision = 0U;
        bool prepare_for_frame = false;
    };

    void clear_gpu_artwork_frame() noexcept {
        gpu_artwork_frame_.clear();
        gpu_artwork_frame_index_.reset();
    }

    std::uint64_t gpu_artwork_revision(
        const stage_artwork::OwnerKey& owner) const noexcept {
        std::uint64_t value = 1469598103934665603ULL;
        const auto mix = [&value](std::uint64_t field) noexcept {
            value ^= field;
            value *= 1099511628211ULL;
        };
        mix(owner.library_generation);
        mix(owner.album_token);
        mix(owner.pixel_width);
        mix(owner.pixel_height);
        mix(owner.dpi_percent);
        mix(owner.render_class);
        return value == 0U ? 1U : value;
    }

    bool add_gpu_artwork(
        std::size_t row,
        std::uint8_t render_class,
        const Layout& layout) noexcept {
        if (row == lv::no_album || row >= projection_count()) {
            return true;
        }
        std::size_t duplicate_index = 0U;
        if (gpu_artwork_frame_index_.find_row_class(
                row, render_class, duplicate_index)) {
            return duplicate_index < gpu_artwork_frame_.size();
        }
        if (gpu_artwork_frame_.size() !=
                gpu_artwork_frame_index_.entry_count() ||
            gpu_artwork_frame_.size() >=
            GpuFrameWorkingSet::max_bitmap_count) {
            return false;
        }
        try {
            auto presentation = resolve_artwork_for_row(
                row, layout, render_class);
            if (!presentation.available()) {
                return true;
            }
            auto* native = static_cast<Gdiplus::Bitmap*>(
                presentation.image->getNative());
            if (!native ||
                native->GetLastStatus() != Gdiplus::Ok ||
                native->GetWidth() == 0U ||
                native->GetHeight() == 0U) {
                return true;
            }
            // A shared decoded image must use one revision inside a frame;
            // otherwise the bridge would update the same resident identity
            // back and forth during preflight.
            const std::uint64_t revision =
                gpu_artwork_frame_index_.canonical_revision(
                    native, presentation.revision);
            gpu_artwork_frame_.push_back(
                GpuArtworkFrameEntry{
                    row,
                    render_class,
                    std::move(presentation.image),
                    presentation.owner,
                    native,
                    revision,
                    false});
            bool first_bitmap_revision = false;
            if (!gpu_artwork_frame_index_.insert(
                    row,
                    render_class,
                    native,
                    revision,
                    gpu_artwork_frame_.size() - 1U,
                    first_bitmap_revision)) {
                gpu_artwork_frame_.pop_back();
                return false;
            }
            gpu_artwork_frame_.back().prepare_for_frame =
                first_bitmap_revision;
            return true;
        } catch (...) {
            return false;
        }
    }

    bool collect_gpu_stage_artwork(
        const Layout& layout) noexcept {
        if (!lv::stage_policy::should_render(
                projection_count(), selected_row_)) {
            return true;
        }
        if (configuration_.render_mode ==
                lv::RenderMode::single_cover) {
            return add_gpu_artwork(
                selected_row_, 0U, layout);
        }
        const auto plan = mosaic_plan(layout);
        for (std::size_t item = 0U;
             item < plan.visible_count();
             ++item) {
            if (!add_gpu_artwork(
                    plan.row_at(item), 0U, layout)) {
                return false;
            }
        }
        return true;
    }

    bool collect_gpu_row_artwork(
        const Layout& layout,
        const paint_policy::PaintPlan& plan) noexcept {
        if (!plan.draw_rows || !layout.show_thumbnail ||
            layout.row_height <= 0.0F) {
            return true;
        }
        const auto window = table_row_window(layout);
        const auto paint_begin = std::max(
            window.render_begin,
            first_visible_row_ +
                plan.first_visible_row_offset);
        const auto paint_end = std::min(
            window.render_end,
            first_visible_row_ +
                plan.visible_row_offset_end);
        for (auto visual_row = paint_begin;
             visual_row < paint_end;
             ++visual_row) {
            const auto mapped = visual_row_at(visual_row);
            if (mapped.kind == drilldown::RowKind::album &&
                !add_gpu_artwork(
                    mapped.album, 1U, layout)) {
                return false;
            }
        }
        return true;
    }

    const GpuArtworkFrameEntry* gpu_artwork(
        std::size_t row,
        std::uint8_t render_class) const noexcept {
        std::size_t entry_index = 0U;
        if (!gpu_artwork_frame_index_.find_row_class(
                row, render_class, entry_index) ||
            entry_index >= gpu_artwork_frame_.size()) {
            return nullptr;
        }
        return &gpu_artwork_frame_[entry_index];
    }

    bool gpu_exact_album_backdrop_frame_ready(
        bool draw_stage,
        bool draw_album_art) const noexcept {
        if (!draw_stage || !draw_album_art ||
            !album_art_backdrop_direct_ready()) {
            return true;
        }
        const auto* exact =
            static_cast<const Gdiplus::Bitmap*>(
                album_art_backdrop_direct_owner_->getNative());
        const auto* artwork = gpu_artwork(selected_row_, 0U);
        return exact && artwork && artwork->bitmap == exact;
    }

    bool gpu_draw_image_contained(
        const GpuArtworkFrameEntry& artwork,
        const Gdiplus::RectF& bounds,
        float opacity_value) noexcept {
        if (!artwork.bitmap || bounds.Width <= 0.0F ||
            bounds.Height <= 0.0F) {
            return false;
        }
        auto* mutable_bitmap =
            const_cast<Gdiplus::Bitmap*>(artwork.bitmap);
        const float source_width =
            static_cast<float>(mutable_bitmap->GetWidth());
        const float source_height =
            static_cast<float>(mutable_bitmap->GetHeight());
        if (source_width <= 0.0F || source_height <= 0.0F) {
            return false;
        }
        const float source_ratio =
            source_width / source_height;
        const float target_ratio =
            bounds.Width / bounds.Height;
        Gdiplus::RectF target = bounds;
        if (source_ratio > target_ratio) {
            target.Height = bounds.Width / source_ratio;
            target.Y += (bounds.Height - target.Height) * 0.5F;
        } else {
            target.Width = bounds.Height * source_ratio;
            target.X += (bounds.Width - target.Width) * 0.5F;
        }
        return gpu_renderer_.draw_bitmap(
            artwork.bitmap,
            artwork.revision,
            d2d_rect(target),
            std::clamp(opacity_value, 0.0F, 1.0F));
    }

    bool gpu_draw_placeholder_cover(
        const Gdiplus::RectF& bounds,
        float opacity_value) noexcept {
        const auto base = palette_.valid
                              ? palette_.primary
                              : Gdiplus::Color(255, 44, 50, 61);
        return gpu_scene_resources_.fill_rectangle(
            d2d_rect(bounds),
            d2d_color(alpha(
                shade(base, -0.38F),
                static_cast<BYTE>(
                    242.0F *
                    std::clamp(opacity_value, 0.0F, 1.0F)))));
    }

    bool gpu_draw_cover(
        std::size_t row,
        const Layout& layout,
        const Gdiplus::RectF& bounds,
        float opacity_value,
        bool selected,
        std::uint8_t render_class = 0U) noexcept {
        if (row == lv::no_album || bounds.Width <= 1.0F ||
            bounds.Height <= 1.0F) {
            return true;
        }
        const float opacity =
            std::clamp(opacity_value, 0.0F, 1.0F);
        const auto frame_plan = frame_style::resolve(
            bounds.Width,
            bounds.Height,
            dpi_scale(m_hWnd),
            configuration_.artwork_border_weight,
            configuration_.artwork_shadow_depth,
            configuration_.artwork_border_tone);
        if (!frame_plan.valid()) {
            return false;
        }
        const auto& metrics = frame_plan.geometry;
        const auto primary =
            palette_.valid
                ? palette_.primary
                : Gdiplus::Color(255, 30, 36, 47);
        const auto secondary =
            palette_.valid
                ? palette_.secondary
                : Gdiplus::Color(255, 8, 11, 16);
        const auto accent =
            palette_.valid
                ? palette_.accent
                : Gdiplus::Color(255, 215, 222, 232);
        const auto border_tone = artwork_frame_tone(
            frame_plan.border_tone,
            selected,
            primary,
            accent);
        const auto dark = shade(
            blend(primary, secondary, 0.62F), -0.52F);
        const auto surround = [&bounds](
                                  float spread,
                                  float offset_y) noexcept {
            return Gdiplus::RectF(
                bounds.X - spread,
                bounds.Y - spread + offset_y,
                bounds.Width + spread * 2.0F,
                bounds.Height + spread * 2.0F);
        };

        bool ok = true;
        if (frame_plan.draw_ambient_shadow) {
            const auto ambient = surround(
                metrics.ambient_spread,
                metrics.ambient_offset_y);
            ok &= gpu_scene_resources_.fill_rounded_rectangle(
                d2d_rect(ambient),
                metrics.corner_radius +
                    metrics.ambient_spread,
                d2d_color(Gdiplus::Color(
                    scaled_alpha(
                        frame_plan.ambient_alpha,
                        opacity),
                    0,
                    0,
                    0)));
        }
        if (frame_plan.draw_contact_shadow) {
            const auto contact = surround(
                metrics.contact_spread,
                metrics.contact_offset_y);
            ok &= gpu_scene_resources_.fill_rounded_rectangle(
                d2d_rect(contact),
                metrics.corner_radius +
                    metrics.contact_spread,
                d2d_color(Gdiplus::Color(
                    scaled_alpha(
                        frame_plan.contact_alpha,
                        opacity),
                    0,
                    0,
                    0)));
        }
        if (selected &&
            frame_plan.draw_selection_halo) {
            const auto halo = surround(
                metrics.selection_halo_spread, 0.0F);
            ok &= gpu_scene_resources_.draw_rounded_rectangle(
                d2d_rect(halo),
                metrics.corner_radius +
                    metrics.selection_halo_spread,
                d2d_color(alpha(
                    border_tone,
                    scaled_alpha(
                        frame_plan.selection_halo_alpha,
                        opacity))),
                metrics.selection_halo_width);
        }
        ok &= gpu_scene_resources_.fill_rounded_rectangle(
            d2d_rect(bounds),
            metrics.corner_radius,
            d2d_color(alpha(
                dark,
                scaled_alpha(248U, opacity))));
        const Gdiplus::RectF image_bounds(
            bounds.X + metrics.image_inset,
            bounds.Y + metrics.image_inset,
            std::max(
                0.0F,
                bounds.Width - metrics.image_inset * 2.0F),
            std::max(
                0.0F,
                bounds.Height - metrics.image_inset * 2.0F));
        const auto* artwork =
            gpu_artwork(row, render_class);
        ok &= artwork
                  ? gpu_draw_image_contained(
                        *artwork, image_bounds, opacity)
                  : gpu_draw_placeholder_cover(
                        image_bounds, opacity);
        if (frame_plan.draw_edge) {
            ok &= gpu_scene_resources_.draw_rounded_rectangle(
                d2d_rect(bounds),
                metrics.corner_radius,
                d2d_color(alpha(
                    border_tone,
                    scaled_alpha(
                        selected
                            ? frame_plan.selected_edge_alpha
                            : frame_plan.unselected_edge_alpha,
                        opacity))),
                metrics.edge_width);
        }
        (void)layout;
        return ok;
    }

    bool gpu_draw_stage_background(
        const Layout& layout) noexcept {
        if (layout.stage.Width <= 0.0F ||
            layout.stage.Height <= 0.0F) {
            return true;
        }
        const auto primary =
            palette_.valid
                ? palette_.primary
                : Gdiplus::Color(255, 30, 36, 47);
        const auto secondary =
            palette_.valid
                ? palette_.secondary
                : Gdiplus::Color(255, 10, 12, 17);
        const auto media_plan = background_policy::compose(
            static_cast<std::int32_t>(
                configuration_.background_source),
            background_media_.valid(),
            configuration_.background_tint_percent,
            configuration_.background_scrim_percent,
            configuration_.glass_strength_percent);
        bool ok = true;
        if (!media_plan.draw_custom_raster) {
            ok &= gpu_scene_resources_.fill_rectangle(
                d2d_rect(layout.stage),
                d2d_color(
                    media_plan.draw_album_art &&
                            album_art_backdrop_uniform_ready()
                        ? palette_.mean
                        : blend(
                              shade(primary, -0.68F),
                              shade(secondary, -0.78F),
                              0.5F)));
        }
        if (media_plan.draw_album_art) {
            if (album_art_backdrop_direct_ready()) {
                const auto* exact =
                    static_cast<const Gdiplus::Bitmap*>(
                        album_art_backdrop_direct_owner_
                            ->getNative());
                const auto* artwork =
                    gpu_artwork(selected_row_, 0U);
                if (artwork && artwork->bitmap == exact) {
                    ok &= gpu_renderer_.draw_bitmap_aspect_fill(
                        artwork->bitmap,
                        artwork->revision,
                        d2d_rect(layout.stage),
                        1.0F);
                } else {
                    // Never report a coherent GPU backdrop when the exact
                    // accepted class-0 frame missed admission. Returning
                    // false selects the existing full-quality CPU fallback.
                    ok = false;
                }
            } else if (album_art_backdrop_presentable()) {
                ok &= gpu_renderer_.draw_bitmap_aspect_fill(
                    album_art_backdrop_.get(),
                    album_art_backdrop_revision_,
                    d2d_rect(layout.stage),
                    1.0F);
            }
        }
        if (media_plan.tint_alpha > 0U) {
            ok &= gpu_scene_resources_.fill_rectangle(
                d2d_rect(layout.stage),
                d2d_color(alpha(
                    blend(
                        shade(primary, -0.18F),
                        shade(secondary, -0.28F),
                        0.42F),
                    media_plan.tint_alpha)));
        }
        if (media_plan.scrim_alpha > 0U) {
            ok &= gpu_scene_resources_.fill_rectangle(
                d2d_rect(layout.stage),
                d2d_color(Gdiplus::Color(
                    media_plan.scrim_alpha, 0, 0, 0)));
        }
        if (media_plan.glass_alpha > 0U) {
            ok &= gpu_scene_resources_.fill_rectangle(
                d2d_rect(layout.stage),
                d2d_color(alpha(
                    blend(
                        Gdiplus::Color(255, 244, 248, 252),
                        primary,
                        0.12F),
                    media_plan.glass_alpha)));
        }
        return ok;
    }

    bool gpu_draw_single_cover(const Layout& layout) noexcept {
        return gpu_draw_cover(
            selected_row_,
            layout,
            single_cover_bounds(layout),
            1.0F,
            true);
    }

    bool gpu_draw_mosaic(const Layout& layout) noexcept {
        const auto plan = mosaic_plan(layout);
        bool ok = true;
        for (std::size_t paint_index = 0U;
             paint_index < plan.visible_count();
             ++paint_index) {
            const auto row = plan.paint_row_at(paint_index);
            if (row == lv::no_album) {
                continue;
            }
            const auto cell = plan.bounds_for_row(row);
            ok &= gpu_draw_cover(
                row,
                layout,
                Gdiplus::RectF(
                    cell.x, cell.y, cell.width, cell.height),
                row == selected_row_ ? 1.0F : 0.82F,
                row == selected_row_);
        }
        return ok;
    }

    bool gpu_draw_stage(const Layout& layout) noexcept {
        if (!lv::stage_policy::should_render(
                projection_count(), selected_row_)) {
            return true;
        }
        bool ok = gpu_draw_stage_background(layout);
        if (configuration_.render_mode ==
                lv::RenderMode::mosaic_wall) {
            ok &= gpu_draw_mosaic(layout);
        } else {
            ok &= gpu_draw_single_cover(layout);
        }
        return ok;
    }

    bool gpu_draw_toolbar(const Layout& layout) noexcept {
        const float scale = dpi_scale(m_hWnd);
        bool ok = gpu_scene_resources_.fill_rectangle(
            d2d_rect(layout.toolbar),
            d2d_color(Gdiplus::Color(255, 8, 10, 14)));
        const auto search_fill =
            search_has_focus_
                ? Gdiplus::Color(255, 17, 20, 26)
                : Gdiplus::Color(255, 11, 14, 19);
        const float radius =
            std::min(
                10.0F * scale,
                layout.search.Height * 0.5F);
        ok &= gpu_scene_resources_.fill_rounded_rectangle(
            d2d_rect(layout.search),
            radius,
            d2d_color(search_fill));
        ok &= gpu_scene_resources_.draw_rounded_rectangle(
            d2d_rect(layout.search),
            radius,
            d2d_color(
                search_has_focus_
                    ? alpha(
                          palette_.valid
                              ? palette_.accent
                              : Gdiplus::Color(
                                    255, 210, 217, 228),
                          175)
                    : Gdiplus::Color(
                          68, 255, 255, 255)),
            search_has_focus_
                ? 1.5F * scale
                : 1.0F * scale);
        const float icon_x =
            layout.search.X + 15.0F * scale;
        const float icon_y =
            layout.search.Y +
            layout.search.Height * 0.5F;
        ok &= gpu_scene_resources_.draw_ellipse(
            D2D1::Ellipse(
                D2D1::Point2F(icon_x, icon_y),
                5.0F * scale,
                5.0F * scale),
            d2d_color(Gdiplus::Color(
                180, 220, 225, 234)),
            1.5F * scale);
        ok &= gpu_scene_resources_.draw_line(
            D2D1::Point2F(
                icon_x + 4.0F * scale,
                icon_y + 4.0F * scale),
            D2D1::Point2F(
                icon_x + 9.0F * scale,
                icon_y + 9.0F * scale),
            d2d_color(Gdiplus::Color(
                180, 220, 225, 234)),
            1.5F * scale);
        if (lv::ui_text::should_draw_search_text(search_text_)) {
            ok &= gpu_scene_resources_.draw_text(
                search_text_,
                D2D1::RectF(
                    layout.search.X + 31.0F * scale,
                    layout.search.Y,
                    layout.search.GetRight() -
                        14.0F * scale,
                    layout.search.GetBottom()),
                visual_style::search_font_size_dip * scale,
                GpuTextAlignment::leading,
                d2d_color(style_color(
                    visual_style::search_text)));
        }
        return ok;
    }

    bool gpu_draw_column_separators(
        const Layout& layout) noexcept {
        const auto bands =
            layout_policy::table_column_bands(layout.policy);
        const auto visibility =
            layout_policy::table_column_visibility(layout.policy);
        const float scale = dpi_scale(m_hWnd);
        bool ok = true;
        std::size_t previous =
            table_interaction::column_count;
        for (std::size_t index = 0U;
             index < table_interaction::column_count;
             ++index) {
            if (!visibility.values[index]) {
                continue;
            }
            if (previous != table_interaction::column_count) {
                const int left_right =
                    bands[previous].x +
                    std::max(0, bands[previous].width);
                const int boundary =
                    left_right +
                    (bands[index].x - left_right) / 2;
                const auto left = layout_policy::layout_column(
                    static_cast<table_interaction::Column>(
                        previous));
                const auto right = layout_policy::layout_column(
                    static_cast<table_interaction::Column>(index));
                const bool dragging =
                    column_dragging_ &&
                    column_drag_left_ == left &&
                    column_drag_right_ == right;
                const bool hovered =
                    column_separator_hover_.hit &&
                    column_separator_hover_.left == left &&
                    column_separator_hover_.right == right;
                const auto color =
                    dragging || hovered
                        ? alpha(
                              palette_.valid
                                  ? palette_.accent
                                  : Gdiplus::Color(
                                        255, 218, 225, 236),
                              dragging ? 210 : 142)
                        : Gdiplus::Color(
                              34, 255, 255, 255);
                ok &= gpu_scene_resources_.draw_line(
                    D2D1::Point2F(
                        static_cast<float>(boundary),
                        layout.column_header.Y +
                            5.0F * scale),
                    D2D1::Point2F(
                        static_cast<float>(boundary),
                        layout.column_header.GetBottom() -
                            5.0F * scale),
                    d2d_color(color),
                    dragging
                        ? 2.0F * scale
                        : hovered ? 1.5F * scale : 1.0F);
            }
            previous = index;
        }
        return ok;
    }

    bool gpu_draw_column_header(
        const Layout& layout,
        const Columns& columns) noexcept {
        const float scale = dpi_scale(m_hWnd);
        bool ok = gpu_scene_resources_.fill_rectangle(
            d2d_rect(layout.column_header),
            d2d_color(Gdiplus::Color(255, 11, 13, 18)));
        const auto color =
            d2d_color(style_color(
                visual_style::column_header));
        const float size =
            visual_style::header_font_size_dip * scale;
        const auto label =
            [&](std::wstring_view text,
                float x,
                float width,
                GpuTextAlignment alignment) noexcept {
                if (width <= 0.0F) {
                    return true;
                }
                return gpu_scene_resources_.draw_text(
                    text,
                    D2D1::RectF(
                        x,
                        layout.column_header.Y,
                        x + width,
                        layout.column_header.GetBottom()),
                    size,
                    alignment,
                    color);
            };
        if (layout.show_thumbnail) {
            ok &= label(
                L"COVER",
                columns.thumbnail_x,
                columns.thumbnail_width,
                GpuTextAlignment::leading);
        }
        if (layout.show_artist) {
            ok &= label(
                L"ARTIST",
                columns.artist_x,
                columns.artist_width,
                GpuTextAlignment::leading);
        }
        ok &= label(
            library_refresh_unavailable_
                ? L"LIBRARY REFRESH UNAVAILABLE"
                : L"ALBUM",
            columns.album_x,
            columns.album_width,
            GpuTextAlignment::leading);
        if (layout.show_year) {
            ok &= label(
                L"YEAR",
                columns.year_x,
                columns.year_width,
                GpuTextAlignment::trailing);
        }
        if (layout.show_tracks) {
            ok &= label(
                L"TRACKS",
                columns.tracks_x,
                columns.tracks_width,
                GpuTextAlignment::trailing);
        }
        ok &= gpu_draw_column_separators(layout);
        ok &= gpu_scene_resources_.draw_line(
            D2D1::Point2F(
                layout.column_header.X,
                layout.column_header.GetBottom() - 1.0F),
            D2D1::Point2F(
                layout.column_header.GetRight(),
                layout.column_header.GetBottom() - 1.0F),
            d2d_color(Gdiplus::Color(
                54, 255, 255, 255)));
        return ok;
    }

    bool gpu_draw_title_with_marquee(
        std::wstring_view title,
        const Gdiplus::RectF& cell,
        float font_size,
        Gdiplus::Color color,
        std::size_t visual_row,
        std::uint64_t stable_album_token,
        table_interaction::MarqueeItem item,
        std::size_t track_index =
            table_interaction::no_row) noexcept {
        if (!marquee_animates_row(
                visual_row, stable_album_token,
                item, track_index)) {
            return gpu_scene_resources_.draw_text(
                title,
                d2d_rect(cell),
                font_size,
                GpuTextAlignment::leading,
                d2d_color(color),
                true);
        }
        auto* target = gpu_renderer_.target();
        if (!target) {
            return false;
        }
        target->PushAxisAlignedClip(
            d2d_rect(cell),
            D2D1_ANTIALIAS_MODE_ALIASED);
        const float left =
            cell.X - marquee_plan_.offset_px;
        const float safety =
            4.0F * dpi_scale(m_hWnd);
        const bool ok = gpu_scene_resources_.draw_text(
            title,
            D2D1::RectF(
                left,
                cell.Y,
                left +
                    marquee_text_extent_px(cell.Width) +
                    safety,
                cell.GetBottom()),
            font_size,
            GpuTextAlignment::leading,
            d2d_color(color),
            true);
        target->PopAxisAlignedClip();
        return ok;
    }

    bool gpu_draw_rows(
        const Layout& layout,
        const Columns& columns,
        const paint_policy::PaintPlan& plan,
        const Gdiplus::RectF& dirty_bounds) noexcept {
        const auto dirty_rows = paint_policy::intersection(
            paint_rect(layout.rows),
            paint_rect(dirty_bounds));
        bool ok = true;
        if (dirty_rows.valid()) {
            ok &= gpu_scene_resources_.fill_rectangle(
                d2d_rect(graphics_rect(dirty_rows)),
                d2d_color(Gdiplus::Color(255, 5, 7, 10)));
        }
        const auto display_rows = visual_row_count();
        if (display_rows == 0U ||
            layout.row_height <= 0.0F) {
            return ok;
        }
        auto* target = gpu_renderer_.target();
        if (!target) {
            return false;
        }
        target->PushAxisAlignedClip(
            d2d_rect(layout.rows),
            D2D1_ANTIALIAS_MODE_ALIASED);
        const auto rows_visible = visible_rows(layout);
        const auto window = table_row_window(layout);
        const auto paint_begin = std::max(
            window.render_begin,
            first_visible_row_ +
                plan.first_visible_row_offset);
        const auto paint_end = std::min(
            window.render_end,
            first_visible_row_ +
                plan.visible_row_offset_end);
        const float scale = dpi_scale(m_hWnd);
        const auto playing_row =
            projection_row_for_runtime(playing_runtime_index_);
        for (auto visual_row = paint_begin;
             visual_row < paint_end;
             ++visual_row) {
            const auto mapped = visual_row_at(visual_row);
            if (!mapped.valid()) {
                continue;
            }
            const auto* album =
                album_for_projection(mapped.album);
            if (!album) {
                continue;
            }
            const float y =
                layout.rows.Y +
                static_cast<float>(
                    static_cast<std::int64_t>(visual_row) -
                    static_cast<std::int64_t>(
                        first_visible_row_)) *
                    layout.row_height;
            const Gdiplus::RectF row_bounds(
                layout.rows.X,
                y,
                layout.rows.Width,
                layout.row_height);
            if (mapped.kind == drilldown::RowKind::track) {
                const auto* runtime =
                    runtime_album_for_projection(
                        mapped.album);
                if (!runtime ||
                    mapped.track >=
                        runtime->track_rows.size()) {
                    continue;
                }
                const auto& track =
                    runtime->track_rows[mapped.track];
                const bool focused =
                    mapped.track ==
                    drilldown_state_.focused_track;
                const auto nested_base =
                    visual_row % 2U == 0U
                        ? Gdiplus::Color(255, 8, 11, 15)
                        : Gdiplus::Color(255, 11, 14, 19);
                const auto nested_tint =
                    palette_.valid
                        ? blend(
                              nested_base,
                              shade(
                                  palette_.primary,
                                  -0.34F),
                              focused ? 0.44F : 0.18F)
                        : nested_base;
                ok &= gpu_scene_resources_.fill_rectangle(
                    d2d_rect(row_bounds),
                    d2d_color(
                        focused
                            ? alpha(nested_tint, 252)
                            : nested_tint));
                ok &= gpu_scene_resources_.fill_rectangle(
                    D2D1::RectF(
                        row_bounds.X,
                        row_bounds.Y,
                        row_bounds.X +
                            (focused ? 3.0F : 1.5F) *
                                scale,
                        row_bounds.GetBottom()),
                    d2d_color(alpha(
                        palette_.valid
                            ? palette_.accent
                            : Gdiplus::Color(
                                  255, 215, 222, 233),
                        focused
                            ? visual_style::
                                  focused_track_rail_alpha
                            : visual_style::
                                  expanded_track_rail_alpha)));
                const bool playing_track =
                    playback_track_.is_valid() &&
                    track.handle.is_valid() &&
                    playback_track_.get_ptr() ==
                        track.handle.get_ptr();
                if (playing_track) {
                    const float cx = 10.0F * scale;
                    const float cy =
                        row_bounds.Y +
                        row_bounds.Height * 0.5F;
                    const auto color = d2d_color(
                        palette_.valid
                            ? palette_.accent
                            : Gdiplus::Color(
                                  255, 224, 229, 237));
                    ok &= gpu_scene_resources_.draw_line(
                        D2D1::Point2F(
                            cx, cy - 3.0F * scale),
                        D2D1::Point2F(
                            cx + 5.0F * scale, cy),
                        color,
                        2.0F * scale);
                    ok &= gpu_scene_resources_.draw_line(
                        D2D1::Point2F(
                            cx + 5.0F * scale, cy),
                        D2D1::Point2F(
                            cx, cy + 3.0F * scale),
                        color,
                        2.0F * scale);
                }
                const float number_x =
                    row_bounds.X + 20.0F * scale;
                const auto title_cell =
                    track_title_cell(layout, columns, row_bounds);
                const float title_x = title_cell.X;
                const float duration_width =
                    58.0F * scale;
                const float duration_x =
                    row_bounds.GetRight() -
                    duration_width - 13.0F * scale;
                wchar_t number[32]{};
                const int number_length = swprintf_s(
                    number,
                    L"%llu",
                    static_cast<unsigned long long>(
                        mapped.track + 1U));
                ok &= gpu_scene_resources_.draw_text(
                    number_length > 0
                        ? std::wstring_view(
                              number,
                              static_cast<std::size_t>(
                                  number_length))
                        : std::wstring_view(L"?"),
                    D2D1::RectF(
                        number_x,
                        row_bounds.Y,
                        std::max(
                            number_x,
                            title_x - 10.0F * scale),
                        row_bounds.GetBottom()),
                    visual_style::
                            secondary_font_size_dip *
                        scale,
                    GpuTextAlignment::leading,
                    d2d_color(
                        focused
                            ? style_color(
                                  visual_style::row_primary)
                            : style_color(
                                  visual_style::row_secondary)));
                ok &= gpu_draw_title_with_marquee(
                    track.title.empty()
                        ? std::wstring_view(
                              L"Unknown title")
                        : std::wstring_view(track.title),
                    title_cell,
                    visual_style::row_font_size_dip * scale,
                    focused
                        ? Gdiplus::Color(
                              255, 251, 252, 254)
                        : style_color(
                              visual_style::row_primary),
                    visual_row,
                    album->stable_id,
                    table_interaction::MarqueeItem::track,
                    mapped.track);
                wchar_t duration_buffer[32]{};
                ok &= gpu_scene_resources_.draw_text(
                    track_duration(
                        track.length_seconds,
                        duration_buffer),
                    D2D1::RectF(
                        duration_x,
                        row_bounds.Y,
                        duration_x + duration_width,
                        row_bounds.GetBottom()),
                    visual_style::
                            secondary_font_size_dip *
                        scale,
                    GpuTextAlignment::trailing,
                    d2d_color(
                        focused
                            ? alpha(
                                  palette_.valid
                                      ? shade(
                                            palette_.accent,
                                            0.24F)
                                      : Gdiplus::Color(
                                            255,
                                            224,
                                            230,
                                            238),
                                  244)
                            : style_color(
                                  visual_style::row_secondary)));
                ok &= gpu_scene_resources_.draw_line(
                    D2D1::Point2F(
                        row_bounds.X + 20.0F * scale,
                        row_bounds.GetBottom() - 1.0F),
                    D2D1::Point2F(
                        row_bounds.GetRight(),
                        row_bounds.GetBottom() - 1.0F),
                    d2d_color(Gdiplus::Color(
                        29, 255, 255, 255)));
                continue;
            }

            const bool selected =
                mapped.album == selected_row_;
            const bool expanded_header =
                selected &&
                drilldown::is_expanded(
                    drilldown_state_,
                    projection_count());
            if (selected) {
                const auto start = alpha(
                    palette_.valid
                        ? shade(
                              palette_.primary,
                              expanded_header
                                  ? -0.68F
                                  : -0.42F)
                        : Gdiplus::Color(
                              255, 42, 50, 63),
                    expanded_header ? 238 : 244);
                const auto end = alpha(
                    palette_.valid
                        ? shade(
                              palette_.secondary,
                              expanded_header
                                  ? -0.72F
                                  : -0.58F)
                        : Gdiplus::Color(
                              255, 16, 20, 28),
                    expanded_header ? 242 : 248);
                ok &= gpu_scene_resources_.fill_rectangle(
                    d2d_rect(row_bounds),
                    d2d_color(blend(start, end, 0.5F)));
                ok &= gpu_scene_resources_.fill_rectangle(
                    D2D1::RectF(
                        row_bounds.X,
                        row_bounds.Y,
                        row_bounds.X +
                            (expanded_header
                                 ? 1.5F
                                 : 3.0F) *
                                scale,
                        row_bounds.GetBottom()),
                    d2d_color(
                        palette_.valid
                            ? palette_.accent
                            : Gdiplus::Color(
                                  255, 215, 222, 233)));
            } else {
                ok &= gpu_scene_resources_.fill_rectangle(
                    d2d_rect(row_bounds),
                    d2d_color(
                        visual_row % 2U == 0U
                            ? Gdiplus::Color(
                                  255, 7, 9, 13)
                            : Gdiplus::Color(
                                  255, 10, 12, 17)));
            }
            if (mapped.album == playing_row) {
                const float cx = 7.0F * scale;
                const float cy =
                    row_bounds.Y +
                    row_bounds.Height * 0.5F;
                const auto color = d2d_color(
                    palette_.valid
                        ? palette_.accent
                        : Gdiplus::Color(
                              255, 222, 227, 235));
                ok &= gpu_scene_resources_.draw_line(
                    D2D1::Point2F(
                        cx, cy - 4.0F * scale),
                    D2D1::Point2F(
                        cx + 6.0F * scale, cy),
                    color,
                    2.0F * scale);
                ok &= gpu_scene_resources_.draw_line(
                    D2D1::Point2F(
                        cx + 6.0F * scale, cy),
                    D2D1::Point2F(
                        cx, cy + 4.0F * scale),
                    color,
                    2.0F * scale);
            }
            if (layout.show_thumbnail) {
                const float side = std::min(
                    layout.thumbnail,
                    row_bounds.Height - 4.0F * scale);
                const Gdiplus::RectF thumb(
                    columns.thumbnail_x,
                    row_bounds.Y +
                        (row_bounds.Height - side) * 0.5F,
                    side,
                    side);
                const auto* artwork =
                    gpu_artwork(mapped.album, 1U);
                ok &= artwork
                          ? gpu_draw_image_contained(
                                *artwork, thumb, 1.0F)
                          : gpu_draw_placeholder_cover(
                                thumb, 0.78F);
            }
            const auto main_color =
                selected
                    ? Gdiplus::Color(255, 249, 250, 252)
                    : style_color(visual_style::row_primary);
            const auto minor_color =
                selected
                    ? alpha(
                          palette_.valid
                              ? shade(
                                    palette_.accent, 0.24F)
                              : Gdiplus::Color(
                                    255, 220, 226, 235),
                          240)
                    : style_color(
                          visual_style::row_secondary);
            const float row_font =
                visual_style::row_font_size_dip * scale;
            if (layout.show_artist) {
                ok &= gpu_scene_resources_.draw_text(
                    album->artist.empty()
                        ? std::wstring_view(
                              L"Unknown artist")
                        : std::wstring_view(album->artist),
                    D2D1::RectF(
                        columns.artist_x,
                        row_bounds.Y,
                        columns.artist_x +
                            columns.artist_width,
                        row_bounds.GetBottom()),
                    row_font,
                    GpuTextAlignment::leading,
                    d2d_color(main_color));
            }
            ok &= gpu_draw_title_with_marquee(
                album->album,
                Gdiplus::RectF(
                    columns.album_x,
                    row_bounds.Y,
                    columns.album_width,
                    row_bounds.Height),
                row_font,
                main_color,
                visual_row,
                album->stable_id,
                table_interaction::MarqueeItem::album);
            if (layout.show_year) {
                ok &= gpu_scene_resources_.draw_text(
                    album->year.empty()
                        ? std::wstring_view(
                              lv::ui_text::unknown_year)
                        : std::wstring_view(album->year),
                    D2D1::RectF(
                        columns.year_x,
                        row_bounds.Y,
                        columns.year_x +
                            columns.year_width,
                        row_bounds.GetBottom()),
                    visual_style::
                            secondary_font_size_dip *
                        scale,
                    GpuTextAlignment::trailing,
                    d2d_color(minor_color));
            }
            if (layout.show_tracks) {
                wchar_t duration_text[64]{};
                const auto duration = compact_duration(
                    album->total_seconds, duration_text);
                wchar_t details[96]{};
                const int details_length = swprintf_s(
                    details,
                    L"%u%ls%.*ls",
                    album->track_count,
                    lv::ui_text::track_details_separator,
                    static_cast<int>(duration.size()),
                    duration.data());
                ok &= gpu_scene_resources_.draw_text(
                    details_length > 0
                        ? std::wstring_view(
                              details,
                              static_cast<std::size_t>(
                                  details_length))
                        : duration,
                    D2D1::RectF(
                        columns.tracks_x,
                        row_bounds.Y,
                        columns.tracks_x +
                            columns.tracks_width,
                        row_bounds.GetBottom()),
                    visual_style::
                            details_font_size_dip *
                        scale,
                    GpuTextAlignment::trailing,
                    d2d_color(minor_color));
            }
            ok &= gpu_scene_resources_.draw_line(
                D2D1::Point2F(
                    row_bounds.X,
                    row_bounds.GetBottom() - 1.0F),
                D2D1::Point2F(
                    row_bounds.GetRight(),
                    row_bounds.GetBottom() - 1.0F),
                d2d_color(Gdiplus::Color(
                    23, 255, 255, 255)));
        }
        if (display_rows > rows_visible &&
            layout.rows.Height > 0.0F) {
            const float track_width = 3.0F * scale;
            const float thumb_height = std::max(
                20.0F * scale,
                layout.rows.Height *
                    static_cast<float>(rows_visible) /
                    static_cast<float>(display_rows));
            const float travel = std::max(
                0.0F,
                layout.rows.Height - thumb_height);
            const auto maximum =
                lv::virtualization_policy::maximum_first_row(
                    display_rows, rows_visible);
            const float ratio =
                maximum == 0U
                    ? 0.0F
                    : static_cast<float>(
                          first_visible_row_) /
                          static_cast<float>(maximum);
            ok &= gpu_scene_resources_.fill_rounded_rectangle(
                D2D1::RectF(
                    layout.rows.GetRight() -
                        6.0F * scale,
                    layout.rows.Y + ratio * travel,
                    layout.rows.GetRight() -
                        6.0F * scale + track_width,
                    layout.rows.Y + ratio * travel +
                        thumb_height),
                track_width * 0.5F,
                d2d_color(Gdiplus::Color(
                    105, 224, 228, 236)));
        }
        target->PopAxisAlignedClip();
        return ok;
    }

    bool prepare_gpu_scene_resources(
        const Layout& layout,
        const paint_policy::PaintPlan& plan) noexcept {
        if (!gpu_scene_resources_.prepare_target(
                gpu_renderer_.target(),
                gpu_renderer_.target_generation())) {
            return false;
        }
        const float scale = dpi_scale(m_hWnd);
        bool ok = true;
        if (plan.draw_toolbar &&
            lv::ui_text::should_draw_search_text(search_text_)) {
            ok &= gpu_scene_resources_.prepare_text(
                visual_style::search_font_size_dip * scale,
                GpuTextAlignment::leading);
        }
        if (plan.draw_header) {
            const float size =
                visual_style::header_font_size_dip * scale;
            ok &= gpu_scene_resources_.prepare_text(
                size, GpuTextAlignment::leading);
            ok &= gpu_scene_resources_.prepare_text(
                size, GpuTextAlignment::trailing);
        }
        if (plan.draw_rows) {
            ok &= gpu_scene_resources_.prepare_text(
                visual_style::row_font_size_dip * scale,
                GpuTextAlignment::leading,
                true);
            ok &= gpu_scene_resources_.prepare_text(
                visual_style::row_font_size_dip * scale,
                GpuTextAlignment::leading);
            ok &= gpu_scene_resources_.prepare_text(
                visual_style::secondary_font_size_dip * scale,
                GpuTextAlignment::leading);
            ok &= gpu_scene_resources_.prepare_text(
                visual_style::secondary_font_size_dip * scale,
                GpuTextAlignment::trailing);
            ok &= gpu_scene_resources_.prepare_text(
                visual_style::details_font_size_dip * scale,
                GpuTextAlignment::trailing);
        }
        return ok;
    }

    bool draw_gpu_native_scene(
        const Layout& layout,
        const paint_policy::PaintPlan& plan,
        const Gdiplus::RectF& dirty) noexcept {
        bool ok = true;
        if (plan.draw_stage) {
            ok &= gpu_draw_stage(layout);
        }
        if (plan.draw_toolbar) {
            ok &= gpu_draw_toolbar(layout);
        }
        const bool needs_columns =
            plan.draw_header || plan.draw_rows;
        const auto columns = needs_columns
                                 ? calculate_columns(layout)
                                 : Columns{};
        if (plan.draw_header) {
            ok &= gpu_draw_column_header(
                layout, columns);
        }
        if (plan.draw_rows) {
            ok &= gpu_draw_rows(
                layout, columns, plan, dirty);
        }
        ok &= gpu_draw_splitter_grips(layout);
        return ok;
    }

    bool try_gpu_paint(
        const Layout& layout,
        int width,
        int height,
        const RECT& invalidated_rect,
        bool& full_recovery_required) noexcept {
        if (!m_hWnd || width <= 0 || height <= 0) {
            return false;
        }
        const D2D1_RECT_F requested_dirty = D2D1::RectF(
            static_cast<float>(
                std::clamp<LONG>(
                    invalidated_rect.left, 0, width)),
            static_cast<float>(
                std::clamp<LONG>(
                    invalidated_rect.top, 0, height)),
            static_cast<float>(
                std::clamp<LONG>(
                    invalidated_rect.right, 0, width)),
            static_cast<float>(
                std::clamp<LONG>(
                    invalidated_rect.bottom, 0, height)));
        const Gdiplus::RectF requested_graphics_dirty(
            requested_dirty.left,
            requested_dirty.top,
            std::max(
                0.0F,
                requested_dirty.right - requested_dirty.left),
            std::max(
                0.0F,
                requested_dirty.bottom - requested_dirty.top));
        const auto requested_paint_dirty =
            paint_rect(requested_graphics_dirty);
        if (paint_policy::pixel_area(requested_paint_dirty) == 0U) {
            return true;
        }
        if (!gpu_renderer_.prepare_frame_resources(
                static_cast<UINT>(width),
                static_cast<UINT>(height))) {
            return false;
        }
        const bool complete_frame_required =
            gpu_renderer_.prepared_frame_requires_full_redraw(
                &requested_dirty);
        full_recovery_required =
            full_recovery_required || complete_frame_required;
        const auto effective_paint_dirty =
            paint_policy::effective_dirty(
                requested_paint_dirty,
                paint_rect(layout.client),
                complete_frame_required);
        const Gdiplus::RectF graphics_dirty =
            graphics_rect(effective_paint_dirty);
        const D2D1_RECT_F dirty = d2d_rect(graphics_dirty);
        const auto plan = paint_policy::plan(
            paint_rect(graphics_dirty),
            paint_rect(layout.stage),
            paint_rect(layout.toolbar),
            paint_rect(layout.column_header),
            paint_rect(layout.rows),
            layout.row_height,
            painted_rows(layout));
        if (plan.dirty_pixels == 0U) {
            return true;
        }
        const auto media_plan = plan.draw_stage
                                    ? background_policy::compose(
                                          static_cast<std::int32_t>(
                                              configuration_.background_source),
                                          background_media_.valid(),
                                          configuration_.background_tint_percent,
                                          configuration_.background_scrim_percent,
                                          configuration_.glass_strength_percent)
                                    : background_policy::CompositionPlan{};
        const bool draw_custom_media =
            plan.draw_stage && media_plan.draw_custom_raster;
        const auto* media_bitmap =
            draw_custom_media
                ? background_media_.current_bitmap()
                : nullptr;
        // A replacement may eventually reuse a retired GDI+ allocation at
        // the same address. Include the request generation so that a newly
        // published still/GIF/WIC image can never alias an older resident
        // Direct2D bitmap. Video additionally mixes its mutable frame
        // revision; multiplying by an odd 64-bit constant preserves a unique
        // mapping for every frame revision within one source generation.
        const bool video_media =
            draw_custom_media &&
            background_media_.media_type() ==
            lv::BackgroundMediaType::video;
        const std::uint64_t frame_revision =
            video_media
                ? background_media_.current_bitmap_revision()
                : 0U;
        const std::uint64_t media_revision =
            media_bitmap
                ? requested_background_generation_ ^
                      (frame_revision *
                       0x9E3779B97F4A7C15ULL)
                : 0U;
        if (plan.draw_stage) {
            if (video_media) {
                if (gpu_last_video_bitmap_ != media_bitmap) {
                    gpu_renderer_.discard_bitmap(
                        gpu_last_video_bitmap_);
                    gpu_last_video_bitmap_ = media_bitmap;
                }
            } else if (gpu_last_video_bitmap_) {
                gpu_renderer_.discard_bitmap(
                    gpu_last_video_bitmap_);
                gpu_last_video_bitmap_ = nullptr;
            }
        }
        clear_gpu_artwork_frame();
        if ((plan.draw_stage &&
             !collect_gpu_stage_artwork(layout)) ||
            !gpu_exact_album_backdrop_frame_ready(
                plan.draw_stage,
                media_plan.draw_album_art) ||
            !collect_gpu_row_artwork(layout, plan)) {
            clear_gpu_artwork_frame();
            return false;
        }
        if (!prepare_gpu_frame_resources(
                layout,
                plan,
                media_bitmap,
                media_revision,
                draw_custom_media)) {
            clear_gpu_artwork_frame();
            return false;
        }
        if (!gpu_renderer_.begin_frame(
                static_cast<UINT>(width),
                static_cast<UINT>(height),
                D2D1::ColorF(D2D1::ColorF::Black),
                &dirty)) {
            clear_gpu_artwork_frame();
            return false;
        }

        bool media_ok = true;
        if (draw_custom_media) {
            media_ok = media_bitmap != nullptr;
            if (media_bitmap &&
                layout.stage.Width > 0.0F &&
                layout.stage.Height > 0.0F) {
                media_ok =
                    gpu_renderer_.draw_bitmap_aspect_fill(
                        media_bitmap,
                        media_revision,
                        D2D1::RectF(
                            layout.stage.X,
                            layout.stage.Y,
                            layout.stage.GetRight(),
                            layout.stage.GetBottom()));
            }
        }

        const bool scene_ok = draw_gpu_native_scene(
            layout, plan, graphics_dirty);
        const bool logical_frame_complete =
            media_ok && scene_ok;
        const bool presented =
            gpu_renderer_.end_frame(logical_frame_complete);
        clear_gpu_artwork_frame();
        if (presented) {
            const auto backend = gpu_renderer_.backend();
            if (!gpu_logged_backend_ ||
                *gpu_logged_backend_ != backend) {
                gpu_logged_backend_ = backend;
                log_console_diagnostic(
                    diagnostics::Event::renderer_backend,
                    backend == GpuRenderBackend::hardware
                        ? "renderer-gpu-hardware"
                        : "renderer-gpu-software-fallback");
            }
            if (backend == GpuRenderBackend::hardware &&
                media_ok && scene_ok) {
                legacy_back_buffer_needed_ = false;
                if (back_buffer_) {
                    retire_back_buffer(std::move(back_buffer_));
                    back_buffer_coherent_ = false;
                }
            }
        }
        return logical_frame_complete && presented;
    }

    bool prepare_gpu_frame_resources(
        const Layout& layout,
        const paint_policy::PaintPlan& plan,
        const Gdiplus::Bitmap* media_bitmap,
        std::uint64_t media_revision,
        bool draw_media) noexcept {
        if (draw_media &&
            (!media_bitmap ||
             !gpu_renderer_.prepare_bitmap(
                 media_bitmap, media_revision))) {
            return false;
        }
        if (plan.draw_stage &&
            album_art_backdrop_selected() &&
            album_art_backdrop_presentable() &&
            !gpu_renderer_.prepare_bitmap(
                album_art_backdrop_.get(),
                album_art_backdrop_revision_)) {
            return false;
        }
        for (const auto& entry : gpu_artwork_frame_) {
            if (!entry.bitmap || !entry.prepare_for_frame) {
                continue;
            }
            if (!gpu_renderer_.prepare_bitmap(
                    entry.bitmap, entry.revision)) {
                return false;
            }
        }
        return prepare_gpu_scene_resources(layout, plan);
    }

    static void retire_back_buffer(
        std::unique_ptr<Gdiplus::Bitmap> value) noexcept {
        if (!value) {
            return;
        }
        try {
            auto retired =
                std::shared_ptr<Gdiplus::Bitmap>(std::move(value));
            const auto task_guard =
                async_task_manager::g_acquire();
            fb2k::inCpuWorkerThread(
                [retired = std::move(retired),
                 task_guard]() mutable {
                    retired.reset();
                    (void)task_guard;
                });
        } catch (...) {
            // Worker launch can fail only during host teardown. The bounded
            // surface then retires synchronously as this function returns.
        }
    }

    void request_legacy_back_buffer(
        int width,
        int height) noexcept {
        legacy_back_buffer_needed_ = true;
        pending_back_buffer_width_ = std::max(0, width);
        pending_back_buffer_height_ = std::max(0, height);
        if (!m_hWnd || back_buffer_resize_scheduled_) {
            return;
        }
        back_buffer_resize_scheduled_ =
            SetTimer(
                k_back_buffer_resize_timer,
                k_back_buffer_resize_ms,
                nullptr) != 0U;
    }

    void prepare_back_buffer(int width, int height) noexcept {
        if (lv::resource_policy::surface_strategy(width, height) !=
                lv::resource_policy::SurfaceStrategy::buffered) {
            retire_back_buffer(std::move(back_buffer_));
            back_buffer_coherent_ = false;
            legacy_back_buffer_needed_ = false;
            return;
        }
        if (!legacy_back_buffer_needed_) {
            return;
        }
        if (back_buffer_ &&
            static_cast<int>(back_buffer_->GetWidth()) >= width &&
            static_cast<int>(back_buffer_->GetHeight()) >= height) {
            return;
        }
        try {
            auto candidate = std::make_unique<Gdiplus::Bitmap>(
                width,
                height,
                PixelFormat32bppPARGB);
            if (candidate->GetLastStatus() != Gdiplus::Ok) {
                candidate.reset();
            }
            if (!candidate) {
                back_buffer_coherent_ = false;
                return;
            }
            auto retired = std::move(back_buffer_);
            back_buffer_ = std::move(candidate);
            back_buffer_coherent_ = false;
            retire_back_buffer(std::move(retired));
        } catch (...) {
            back_buffer_coherent_ = false;
        }
    }

    void on_paint(CDCHandle) noexcept {
        if (async_bridge_ &&
            async_bridge_->recovery_pending()) {
            drain_async_recovery();
        }
        if (animation_timer_retry_posted_) {
            // PostMessage failure falls back to WM_PAINT. The retry itself
            // may attempt SetTimer only once and never posts another wake.
            animation_timer_retry_posted_ = false;
            update_animation_timer(false);
        }
        const bool replacement_was_pending =
            background_replacement_ != nullptr;
        if (consume_background_notification()) {
            if (replacement_was_pending) {
                safe_invalidate_rect(current_layout().stage);
            }
            raster_pacing::reset(raster_animation_cadence_);
            update_animation_timer();
        }
        PAINTSTRUCT paint{};
        HDC dc = BeginPaint(&paint);
        if (!dc) {
            return;
        }
        try {
            RECT client{};
            GetClientRect(&client);
            const int width =
                std::max<LONG>(0, client.right - client.left);
            const int height =
                std::max<LONG>(0, client.bottom - client.top);
            const auto layout = calculate_layout(width, height);
            Gdiplus::RectF dirty(
                static_cast<float>(paint.rcPaint.left),
                static_cast<float>(paint.rcPaint.top),
                static_cast<float>(
                    std::max<LONG>(
                        0,
                        paint.rcPaint.right -
                            paint.rcPaint.left)),
                static_cast<float>(
                    std::max<LONG>(
                        0,
                        paint.rcPaint.bottom -
                            paint.rcPaint.top)));
            const auto strategy =
                lv::resource_policy::surface_strategy(width, height);
            const bool gpu_domain_available_before =
                gpu_renderer_.backend() !=
                GpuRenderBackend::unavailable;
            bool gpu_full_recovery_required = false;
            bool gpu_presented =
                strategy !=
                    lv::resource_policy::SurfaceStrategy::reject &&
                try_gpu_paint(
                    layout,
                    width,
                    height,
                    paint.rcPaint,
                    gpu_full_recovery_required);
            if (strategy !=
                    lv::resource_policy::SurfaceStrategy::reject &&
                !gpu_presented && gpu_domain_available_before &&
                gpu_renderer_.backend() ==
                    GpuRenderBackend::unavailable) {
                RECT original_paint_clip{};
                const int original_paint_clip_type =
                    GetClipBox(dc, &original_paint_clip);
                gpu_full_recovery_required =
                    gpu_full_recovery_required ||
                    original_paint_clip_type != SIMPLEREGION ||
                    paint_policy::
                        domain_retry_requires_full_recovery(
                            paint_policy::Rect{
                                static_cast<double>(
                                    original_paint_clip.left),
                                static_cast<double>(
                                    original_paint_clip.top),
                                static_cast<double>(
                                    original_paint_clip.right),
                                static_cast<double>(
                                    original_paint_clip.bottom)},
                            paint_rect(layout.client));
                const RECT full_client_rect{
                    0,
                    0,
                    static_cast<LONG>(width),
                    static_cast<LONG>(height)};
                gpu_presented = try_gpu_paint(
                    layout,
                    width,
                    height,
                    full_client_rect,
                    gpu_full_recovery_required);
            }
            if (!gpu_presented && gpu_full_recovery_required) {
                // The current BeginPaint DC is clipped to the original
                // partial update. Retain its coherent pixels, perform the
                // normal bounded CPU fallback below, and queue one complete
                // no-erase recovery paint for the newly created target.
                safe_invalidate();
            }
            if (strategy ==
                lv::resource_policy::SurfaceStrategy::reject) {
                FillRect(
                    dc,
                    &paint.rcPaint,
                    static_cast<HBRUSH>(
                        GetStockObject(BLACK_BRUSH)));
            } else if (gpu_presented) {
                // Hardware-first Direct2D composed resident media/covers,
                // native scene primitives, and DirectWrite text.
            } else if (
                strategy ==
                lv::resource_policy::SurfaceStrategy::buffered) {
                request_legacy_back_buffer(width, height);
                const bool matching_buffer =
                    back_buffer_ &&
                    static_cast<int>(back_buffer_->GetWidth()) >= width &&
                    static_cast<int>(back_buffer_->GetHeight()) >= height;
                if (matching_buffer) {
                    if (!back_buffer_coherent_) {
                        dirty = Gdiplus::RectF(
                            0.0f,
                            0.0f,
                            static_cast<float>(width),
                            static_cast<float>(height));
                    }
                    Gdiplus::Graphics scene(back_buffer_.get());
                    render_scene(
                        scene,
                        layout,
                        dirty);
                    back_buffer_coherent_ = true;
                    Gdiplus::Graphics screen(dc);
                    screen.SetCompositingMode(
                        Gdiplus::CompositingModeSourceCopy);
                    screen.DrawImage(
                        back_buffer_.get(),
                        dirty,
                        dirty.X,
                        dirty.Y,
                        dirty.Width,
                        dirty.Height,
                        Gdiplus::UnitPixel);
                } else {
                    Gdiplus::Graphics screen(dc);
                    render_scene(
                        screen,
                        layout,
                        dirty);
                }
            } else {
                Gdiplus::Graphics screen(dc);
                render_scene(
                    screen,
                    layout,
                    dirty);
            }
        } catch (...) {
            FillRect(dc, &paint.rcPaint, static_cast<HBRUSH>(
                GetStockObject(BLACK_BRUSH)));
        }
        EndPaint(&paint);
    }
    void on_size(UINT, CSize size) noexcept {
        cancel_splitter_drag_for_external_state();
        reset_marquee();
        splitter_hovered_ = false;
        splitter_tracking_leave_ = false;
        splitter_artwork_fallback_active_ = false;
        pending_back_buffer_width_ =
            static_cast<int>(std::max<LONG>(0, size.cx));
        pending_back_buffer_height_ =
            static_cast<int>(std::max<LONG>(0, size.cy));
        back_buffer_coherent_ = false;
        KillTimer(k_back_buffer_resize_timer);
        back_buffer_resize_scheduled_ =
            SetTimer(
                k_back_buffer_resize_timer,
                k_back_buffer_resize_ms,
                nullptr) != 0U;
        const auto resized_layout = current_layout();
        clamp_first_visible(resized_layout);
        synchronize_mosaic_window(resized_layout);
        view_generation_ =
            cache_policy::next_generation(view_generation_);
        schedule_artwork_request_update();
        schedule_interaction_commit(
            interaction::DeferredEffect::
                refresh_marquee_owner);
        safe_invalidate();
    }
    void on_show_window(BOOL shown, UINT) noexcept {
        if (!shown) {
            cancel_splitter_drag_for_external_state();
            reset_marquee(false, false);
            marquee_pointer_inside_ = false;
        }
        if (shown) {
            if (library_rebuild_deferred_) {
                const bool preserve_startup_delay =
                    library_startup_rebuild_deferred_;
                library_rebuild_deferred_ = false;
                library_startup_rebuild_deferred_ = false;
                if (!library_job_running_) {
                    if (preserve_startup_delay) {
                        schedule_startup_library_rebuild();
                    } else {
                        begin_library_rebuild();
                    }
                }
            }
            const bool wait_for_library =
                library_job_running_ ||
                library_rebuild_deferred_ ||
                library_debounce_armed_ ||
                library_startup_debounce_armed_;
            if (!wait_for_library &&
                search_debounce_deferred_) {
                search_debounce_deferred_ = false;
                request_current_projection_rebuild(true);
            } else if (!wait_for_library &&
                projection_rebuild_deferred_ &&
                !projection_job_running_) {
                projection_rebuild_deferred_ = false;
                begin_projection_rebuild();
            }
            if (artwork_refresh_deferred_) {
                artwork_refresh_deferred_ = false;
                recompute_selected_palette();
                schedule_artwork_request_update();
            }
            if (album_art_backdrop_refresh_deferred_ ||
                album_art_backdrop_selected()) {
                queue_selected_album_art_backdrop(
                    current_layout(), true, true);
            }
            schedule_interaction_commit(
                interaction::DeferredEffect::
                    refresh_marquee_owner);
            update_animation_timer();
            safe_invalidate();
        } else {
            if (library_debounce_armed_ ||
                library_startup_debounce_armed_) {
                const bool preserve_startup_delay =
                    library_startup_debounce_armed_ &&
                    !library_debounce_armed_;
                cancel_library_rebuild_timers();
                library_rebuild_deferred_ = true;
                library_startup_rebuild_deferred_ =
                    preserve_startup_delay;
            }
            if (library_job_running_ && !rebuild_after_job_) {
                rebuild_after_job_ = true;
                library_rebuild_deferred_ = true;
                requested_library_generation_ =
                    cache_policy::next_generation(
                        requested_library_generation_);
                cancel_library_worker();
            }
            if (search_debounce_armed_) {
                KillTimer(k_search_debounce_timer);
                search_debounce_armed_ = false;
                search_debounce_deferred_ = true;
            }
            if (projection_job_running_) {
                if (!projection_restart_pending_) {
                    requested_projection_generation_ =
                        cache_policy::next_generation(
                            requested_projection_generation_);
                    projection_restart_pending_ = true;
                }
                projection_rebuild_deferred_ = true;
                cancel_projection_worker();
            }
            KillTimer(k_artwork_refresh_timer);
            if (runtime_library_ && projection_count() > 0U) {
                artwork_refresh_deferred_ = true;
            }
            album_art_backdrop_runtime_.cancel();
            album_art_backdrop_request_identity_ = {};
            if (album_art_backdrop_selected() &&
                selected_token() != 0U) {
                album_art_backdrop_refresh_deferred_ = true;
            }
            background_media_.set_active(false);
            if (background_replacement_) {
                background_replacement_->set_active(false);
            }
            if (animation_timer_running_) {
                KillTimer(k_animation_timer);
                animation_timer_running_ = false;
            }
            animation_timer_interval_ms_ = 0U;
            animation_timer_retry_posted_ = false;
            raster_pacing::reset(raster_animation_cadence_);
        }
    }

    LRESULT on_dpi_changed(
        UINT,
        WPARAM,
        LPARAM,
        BOOL&) noexcept {
        cancel_splitter_drag_for_external_state();
        reset_marquee();
        splitter_hovered_ = false;
        splitter_tracking_leave_ = false;
        font_cache_.clear();
        wheel_remainder_ = 0;
        stage_wheel_remainder_ = 0;
        artwork_cache_.cancel_all();
        splitter_artwork_fallback_active_ = false;
        synchronize_mosaic_window(current_layout());
        view_generation_ =
            cache_policy::next_generation(view_generation_);
        schedule_artwork_request_update();
        schedule_interaction_commit(
            interaction::DeferredEffect::
                refresh_marquee_owner);
        safe_invalidate();
        return 0;
    }

    LRESULT on_get_dialog_code(
        UINT,
        WPARAM key,
        LPARAM,
        BOOL&) noexcept {
        if (in_layout_edit_mode()) {
            return 0;
        }
        if (search_has_focus_) {
            LRESULT result =
                DLGC_HASSETSEL | DLGC_WANTCHARS | DLGC_WANTARROWS;
            if (static_cast<UINT>(key) == VK_RETURN ||
                static_cast<UINT>(key) == VK_ESCAPE) {
                result |= DLGC_WANTMESSAGE;
            }
            return result;
        }
        switch (static_cast<UINT>(key)) {
        case VK_LEFT:
        case VK_RIGHT:
        case VK_UP:
        case VK_DOWN:
        case VK_PRIOR:
        case VK_NEXT:
        case VK_HOME:
        case VK_END:
            return DLGC_WANTARROWS;
        case VK_RETURN:
        case VK_ESCAPE:
            return DLGC_WANTMESSAGE;
        default:
            return 0;
        }
    }

    bool forward_foobar_shortcut(UINT key) noexcept {
        try {
            return keyboard_shortcut_manager::get()->
                on_keydown_auto(static_cast<WPARAM>(key));
        } catch (...) {
            return false;
        }
    }

    void capture_search_anchor() noexcept {
        if (search_anchor_active_) {
            return;
        }
        search_anchor_ = {
            selected_token(),
            selected_row_,
            first_visible_row_,
            drilldown_state_.focused_track,
            drilldown::is_expanded(
                drilldown_state_, projection_count())};
        search_anchor_active_ = true;
    }

    void restore_search_anchor_now(
        std::wstring) noexcept {
        KillTimer(k_search_debounce_timer);
        search_debounce_armed_ = false;
        search_text_.clear();
        search_select_all_ = false;
        request_current_projection_rebuild(false);
        safe_invalidate();
    }

    void schedule_search_apply() noexcept {
        if (!m_hWnd) {
            return;
        }
        const auto delay = static_cast<UINT>(
            std::max(1, configuration_.search_debounce_ms));
        search_debounce_armed_ =
            SetTimer(
                k_search_debounce_timer,
                delay,
                nullptr) != 0U;
        if (interaction::timer_fallback(search_debounce_armed_) ==
            interaction::TimerFallback::request_immediately) {
            search_debounce_armed_ = false;
            // Timer failure bypasses the debounce but still builds on the
            // coalesced CPU worker; projection work never moves to the UI.
            request_current_projection_rebuild(true);
            safe_invalidate();
        }
    }

    void apply_search_edit(
        std::wstring previous) noexcept {
        const auto action = interaction::classify_search_edit(
            previous, search_text_);
        if (action ==
            interaction::SearchApply::request_full_projection_now) {
            restore_search_anchor_now(std::move(previous));
        } else if (
            action ==
            interaction::SearchApply::debounce_filtered_projection) {
            if (interaction::normalized_query_empty(previous)) {
                capture_search_anchor();
            }
            invalidate_projection_worker_for_debounce();
            schedule_search_apply();
            safe_invalidate();
        }
    }

    void clear_search() noexcept {
        KillTimer(k_search_debounce_timer);
        search_debounce_armed_ = false;
        if (search_text_.empty()) {
            search_select_all_ = false;
            search_has_focus_ = false;
            safe_invalidate();
            return;
        }
        auto previous = search_text_;
        restore_search_anchor_now(std::move(previous));
    }

    bool handle_local_key(UINT key) noexcept {
        const bool control =
            (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        const bool alt =
            (GetKeyState(VK_MENU) & 0x8000) != 0;
        const bool shift =
            (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        if (control && !alt && !shift &&
            (key == 'F' || key == 'L')) {
            search_has_focus_ = true;
            search_select_all_ = false;
            safe_invalidate();
            return true;
        }
        if (search_has_focus_ && control && !alt && !shift &&
            key == 'A') {
            search_select_all_ = !search_text_.empty();
            safe_invalidate();
            return true;
        }
        if (control && !alt && !shift && key == '1') {
            set_render_mode(lv::RenderMode::single_cover);
            return true;
        }
        if (control && !alt && !shift && key == '2') {
            set_render_mode(lv::RenderMode::mosaic_wall);
            return true;
        }
        if (!search_has_focus_ &&
            drilldown::is_track_queue_shortcut(
                shift,
                control,
                alt,
                key == VK_RETURN,
                drilldown_state_,
                projection_count(),
                expanded_track_count())) {
            // Consume the documented local action even if the SDK declines
            // the mutation; forwarding could invoke an unrelated global
            // Shift+Enter command after the visible track gesture.
            enqueue_focused_item(false);
            return true;
        }
        if (control || alt || shift) {
            return false;
        }

        if (search_has_focus_) {
            if (key == VK_ESCAPE) {
                if (search_text_.empty()) {
                    search_has_focus_ = false;
                    safe_invalidate();
                } else {
                    clear_search();
                    search_has_focus_ = true;
                }
                return true;
            }
            if (key == VK_BACK) {
                if (!search_text_.empty()) {
                    auto previous = search_text_;
                    if (search_select_all_) {
                        search_text_.clear();
                        search_select_all_ = false;
                    } else {
                        search_text_.pop_back();
                    }
                    apply_search_edit(std::move(previous));
                }
                return true;
            }
            if (key == VK_DELETE) {
                clear_search();
                search_has_focus_ = true;
                return true;
            }
        }

        const auto layout = current_layout();
        const auto page = static_cast<std::int64_t>(
            std::max<std::size_t>(1U, visible_rows(layout)));
        switch (key) {
        case VK_LEFT:
            navigate_left();
            return true;
        case VK_RIGHT:
            navigate_right();
            return true;
        case VK_UP:
            if (move_expanded_track(-1)) {
                return true;
            }
            move_selection(-1);
            return true;
        case VK_DOWN:
            if (move_expanded_track(1)) {
                return true;
            }
            move_selection(1);
            return true;
        case VK_PRIOR:
            move_selection(-page);
            return true;
        case VK_NEXT:
            move_selection(page);
            return true;
        case VK_HOME:
            if (projection_count() > 0U) {
                select_row(0U, true, true);
            }
            return true;
        case VK_END:
            if (projection_count() > 0U) {
                select_row(
                    projection_count() - 1U,
                    true,
                    true);
            }
            return true;
        case VK_RETURN:
            return play_focused_item();
        case VK_ESCAPE:
            clear_search();
            return true;
        default:
            return false;
        }
    }

    bool search_consumes_text_key(UINT key) const noexcept {
        if (!search_has_focus_) {
            return false;
        }
        const bool control =
            (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        const bool alt =
            (GetKeyState(VK_MENU) & 0x8000) != 0;
        const bool plain = !control && !alt;
        const bool alt_gr = control && alt;
        if (!plain && !alt_gr) {
            return false;
        }
        const UINT mapped =
            MapVirtualKeyW(key, MAPVK_VK_TO_CHAR) & 0x7FFFFFFFU;
        return mapped != 0U || key == VK_SPACE ||
               key == VK_PROCESSKEY;
    }

    void on_key_down(UINT key, UINT, UINT) noexcept {
        if (in_layout_edit_mode()) {
            SetMsgHandled(FALSE);
            return;
        }
        if (handle_local_key(key)) {
            return;
        }
        if (search_consumes_text_key(key)) {
            return;
        }
        SetMsgHandled(forward_foobar_shortcut(key));
    }

    LRESULT on_system_key_down(
        UINT,
        WPARAM key,
        LPARAM,
        BOOL& handled) noexcept {
        if (search_consumes_text_key(static_cast<UINT>(key))) {
            handled = TRUE;
            return 0;
        }
        handled = forward_foobar_shortcut(
                      static_cast<UINT>(key))
                      ? TRUE
                      : FALSE;
        return 0;
    }

    void on_char(TCHAR character, UINT, UINT) noexcept {
        if (!search_has_focus_ || in_layout_edit_mode()) {
            SetMsgHandled(FALSE);
            return;
        }
        if (character >= 0x20 &&
            character != 0x7F &&
            search_text_.size() < lv::max_search_characters) {
            auto previous = search_text_;
            if (search_select_all_) {
                search_text_.clear();
                search_select_all_ = false;
            }
            search_text_.push_back(
                static_cast<wchar_t>(character));
            apply_search_edit(std::move(previous));
            return;
        }
        if (character == L'\b' || character == L'\r' ||
            character == L'\n' || character == 27) {
            return;
        }
        SetMsgHandled(FALSE);
    }

    void on_timer(UINT_PTR timer_id) noexcept {
        try {
            if (timer_id == k_interaction_commit_timer) {
                KillTimer(timer_id);
                apply_interaction_batch(
                    pending_interaction_effects_.consume());
                return;
            }
            if (timer_id == k_navigation_settle_timer) {
                KillTimer(timer_id);
                apply_settled_navigation_batch(
                    pending_navigation_settled_effects_.consume());
                return;
            }
            if (timer_id == k_selection_handoff_timer) {
                KillTimer(timer_id);
                apply_selection_handoff_batch(
                    pending_selection_handoff_effects_.consume());
                return;
            }
            if (timer_id == k_library_debounce_timer) {
                begin_library_rebuild();
                return;
            }
            if (timer_id ==
                k_library_startup_debounce_timer) {
                begin_library_rebuild(true);
                return;
            }
            if (timer_id == k_search_debounce_timer) {
                KillTimer(timer_id);
                search_debounce_armed_ = false;
                request_current_projection_rebuild(true);
                safe_invalidate();
                return;
            }
            if (timer_id == k_artwork_refresh_timer) {
                KillTimer(timer_id);
                update_artwork_requests();
                return;
            }
            if (timer_id == k_back_buffer_resize_timer) {
                KillTimer(timer_id);
                back_buffer_resize_scheduled_ = false;
                prepare_back_buffer(
                    pending_back_buffer_width_,
                    pending_back_buffer_height_);
                safe_invalidate();
                return;
            }
            if (timer_id == k_animation_timer) {
                const ULONGLONG now = GetTickCount64();
                bool media_changed = false;
                if (background_animation_active()) {
                    if (!raster_animation_cadence_.active) {
                        (void)start_raster_animation_cadence(now);
                    }
                    const auto decision = raster_pacing::tick(
                        raster_animation_cadence_,
                        now,
                        [this](std::uint32_t frame) noexcept {
                            return background_media_
                                .frame_delay_ms(frame);
                        });
                    if (decision.present) {
                        if (background_media_.advance_by(
                                decision.frames_to_advance)) {
                            media_changed = true;
                        } else {
                            raster_pacing::reset(
                                raster_animation_cadence_);
                        }
                    }
                }
                update_animation_timer();
                if (media_changed) {
                    safe_invalidate_media_rect(
                        current_layout().stage);
                }
                return;
            }
        } catch (...) {
            KillTimer(timer_id);
            if (timer_id == k_animation_timer) {
                animation_timer_running_ = false;
                animation_timer_interval_ms_ = 0U;
            }
        }
        SetMsgHandled(FALSE);
    }

    BOOL on_mouse_wheel(
        UINT,
        short delta,
        CPoint point) noexcept {
        if (in_layout_edit_mode() || projection_count() == 0U) {
            SetMsgHandled(FALSE);
            return FALSE;
        }
        ScreenToClient(&point);
        const auto layout = current_layout();
        marquee_pointer_inside_ = true;
        marquee_pointer_position_ = point;
        if (contains(layout.stage, point)) {
            const int accumulated =
                std::clamp(
                    stage_wheel_remainder_ +
                        static_cast<int>(delta),
                    -32767,
                    32767);
            const int notches = accumulated / WHEEL_DELTA;
            stage_wheel_remainder_ =
                accumulated % WHEEL_DELTA;
            if (notches != 0) {
                move_selection(-notches);
            }
            return TRUE;
        }
        if (!contains(layout.rows, point)) {
            SetMsgHandled(FALSE);
            return FALSE;
        }
        UINT configured_lines = 3U;
        if (!SystemParametersInfoW(
                SPI_GETWHEELSCROLLLINES,
                0,
                &configured_lines,
                0)) {
            configured_lines = 3U;
        }
        const int rows_per_notch =
            configured_lines == WHEEL_PAGESCROLL
                ? static_cast<int>(std::clamp<std::size_t>(
                      visible_rows(layout), 1U, 100U))
                : static_cast<int>(
                      std::clamp<UINT>(
                          configured_lines, 1U, 100U));
        const auto wheel = layout_policy::apply_wheel(
            first_visible_row_,
            visual_row_count(),
            visible_rows(layout),
            delta,
            wheel_remainder_,
            rows_per_notch);
        wheel_remainder_ = wheel.remainder;
        if (wheel.first_row != first_visible_row_) {
            first_visible_row_ = wheel.first_row;
            reset_marquee(false);
            // Keep a coherent keyboard/mouse focus inside the newly visible
            // window. This prevents the highlight from disappearing while
            // the wheel moves the virtual viewport and makes the next
            // Up/Down/Enter action operate on what the user can see.
            const auto capacity = visible_rows(layout);
            const auto total = visual_row_count();
            const auto focused = selected_visual_row();
            if (capacity > 0U && total > 0U &&
                (focused == drilldown::no_index ||
                 focused < first_visible_row_ ||
                 focused - first_visible_row_ >= capacity)) {
                const auto last_visible = std::min(
                    total - 1U,
                    first_visible_row_ + capacity - 1U);
                const auto edge =
                    focused != drilldown::no_index &&
                            focused >= first_visible_row_
                        ? last_visible
                        : first_visible_row_;
                const auto mapped = visual_row_at(edge);
                if (mapped.kind == drilldown::RowKind::track &&
                    mapped.album == selected_row_ &&
                    mapped.track < expanded_track_count()) {
                    drilldown_state_.focused_track = mapped.track;
                    schedule_navigation_settled_commit(
                        interaction::DeferredEffect::
                            publish_selection);
                } else if (
                    mapped.kind == drilldown::RowKind::album &&
                    mapped.album < projection_count()) {
                    select_row(mapped.album, false, true);
                }
            }
            view_generation_ =
                cache_policy::next_generation(view_generation_);
            schedule_interaction_commit(
                interaction::DeferredEffect::
                    repaint_row_viewport |
                interaction::DeferredEffect::
                    refresh_marquee_owner);
            schedule_navigation_settled_commit(
                interaction::DeferredEffect::
                    refresh_artwork_requests);
        }
        return TRUE;
    }

    drilldown::VisualRow row_from_point(
        CPoint point,
        const Layout& layout) const noexcept {
        const auto hit = layout_policy::hit_test(
            layout.policy,
            point.x,
            point.y,
            first_visible_row_,
            visual_row_count());
        return hit.region == layout_policy::HitRegion::row
                   ? visual_row_at(hit.row)
                   : drilldown::VisualRow{};
    }

    std::size_t stage_row_from_point(
        CPoint point,
        const Layout& layout) const noexcept {
        if (!contains(layout.stage, point) ||
            selected_row_ == lv::no_album ||
            projection_count() == 0U) {
            return lv::no_album;
        }
        if (configuration_.render_mode ==
                lv::RenderMode::mosaic_wall) {
            return mosaic_plan(layout).hit_row(
                static_cast<float>(point.x),
                static_cast<float>(point.y));
        }
        return contains(single_cover_bounds(layout), point)
                   ? selected_row_
                   : lv::no_album;
    }

    bool splitter_contains(
        const Layout& layout,
        CPoint point) const noexcept {
        const auto bounds =
            layout_policy::splitter_hit_rect(layout.policy);
        return layout_policy::contains(
            bounds, point.x, point.y);
    }

    bool toolbar_splitter_contains(
        const Layout& layout,
        CPoint point) const noexcept {
        const auto bounds =
            layout_policy::toolbar_splitter_hit_rect(
                layout.policy);
        return layout_policy::contains(
            bounds, point.x, point.y);
    }

    void invalidate_splitter(
        const Layout& layout) noexcept {
        const auto bounds =
            layout_policy::splitter_hit_rect(layout.policy);
        safe_invalidate_rect(Gdiplus::RectF(
            static_cast<float>(bounds.x),
            static_cast<float>(bounds.y),
            static_cast<float>(bounds.width),
            static_cast<float>(bounds.height)));
    }


    layout_policy::ColumnSeparatorHit column_separator_at(
        const Layout& layout,
        CPoint point) const noexcept {
        return layout_policy::column_separator_hit(
            layout.policy, point.x, point.y);
    }

    static bool same_column_separator(
        const layout_policy::ColumnSeparatorHit& left,
        const layout_policy::ColumnSeparatorHit& right) noexcept {
        return left.hit == right.hit &&
               left.left == right.left &&
               left.right == right.right &&
               left.boundary_x == right.boundary_x;
    }

    void invalidate_column_header(
        const Layout& layout) noexcept {
        safe_invalidate_rect(layout.column_header);
    }

    void update_marquee_hover(
        CPoint point,
        const Layout&) noexcept {
        marquee_pointer_inside_ = true;
        marquee_pointer_position_ = point;
        schedule_interaction_commit(
            interaction::DeferredEffect::
                refresh_marquee_owner);
    }

    void track_splitter_leave() noexcept {
        if (!m_hWnd || splitter_tracking_leave_) {
            return;
        }
        TRACKMOUSEEVENT tracking{
            sizeof(tracking), TME_LEAVE, m_hWnd, 0U};
        splitter_tracking_leave_ =
            ::TrackMouseEvent(&tracking) != FALSE;
    }

    void cancel_splitter_drag_for_external_state() noexcept {
        const bool had_drag =
            splitter_dragging_ ||
            toolbar_splitter_dragging_ ||
            column_dragging_;
        splitter_dragging_ = false;
        splitter_preview_percent_ =
            configuration_.artwork_region_percent;
        toolbar_splitter_dragging_ = false;
        toolbar_splitter_preview_height_dip_ =
            configuration_.search_toolbar_height_dip;
        column_dragging_ = false;
        column_drag_preview_profile_ =
            configuration_.table_column_width_profile;
        column_drag_start_profile_ =
            configuration_.table_column_width_profile;
        column_drag_left_ = layout_policy::ColumnId::none;
        column_drag_right_ = layout_policy::ColumnId::none;
        column_separator_hover_ = {};
        splitter_hovered_ = false;
        splitter_tracking_leave_ = false;
        splitter_artwork_fallback_active_ = false;
        if (had_drag && GetCapture() == m_hWnd) {
            ReleaseCapture();
        }
        if (had_drag && m_hWnd) {
            safe_invalidate();
        }
    }

    void finish_column_drag(
        bool commit,
        bool release_capture = true) noexcept {
        if (!column_dragging_) {
            return;
        }
        const auto normalized =
            table_interaction::normalize_width_profile(
                column_drag_preview_profile_);
        const bool changed =
            normalized !=
            configuration_.table_column_width_profile;
        column_dragging_ = false;
        if (commit) {
            configuration_.table_column_width_profile =
                normalized;
            configuration_.normalize();
        } else {
            column_drag_preview_profile_ =
                configuration_.table_column_width_profile;
        }
        column_drag_left_ = layout_policy::ColumnId::none;
        column_drag_right_ = layout_policy::ColumnId::none;
        column_separator_hover_ = {};
        splitter_tracking_leave_ = false;
        if (release_capture && GetCapture() == m_hWnd) {
            ReleaseCapture();
        }
        reset_marquee(true, false);
        if (changed || !commit) {
            const auto layout = current_layout();
            safe_invalidate_rect(layout.column_header);
            safe_invalidate_rect(layout.rows);
        }
        update_animation_timer();
        schedule_interaction_commit(
            interaction::DeferredEffect::
                refresh_marquee_owner);
    }

    void finish_splitter_drag(
        bool commit,
        bool release_capture = true) noexcept {
        if (!splitter_dragging_) {
            return;
        }
        const bool changed =
            splitter_preview_percent_ !=
            configuration_.artwork_region_percent;
        splitter_dragging_ = false;
        if (commit) {
            configuration_.artwork_region_percent =
                splitter_preview_percent_;
        } else {
            splitter_preview_percent_ =
                configuration_.artwork_region_percent;
        }
        if (release_capture && GetCapture() == m_hWnd) {
            ReleaseCapture();
        }
        splitter_hovered_ = false;
        splitter_tracking_leave_ = false;
        splitter_artwork_fallback_active_ =
            commit && changed;
        const auto layout = current_layout();
        if (splitter_artwork_fallback_active_ &&
            selected_row_ != lv::no_album) {
            const auto current_key = artwork_key_for_row(
                selected_row_, layout, 0U);
            const auto previous_key = artwork_key_for_row(
                selected_row_,
                splitter_committed_layout_,
                0U);
            if (current_key == previous_key ||
                artwork_cache_.get(current_key).is_valid()) {
                splitter_artwork_fallback_active_ = false;
            }
        }
        synchronize_mosaic_window(layout);
        if (commit && changed) {
            view_generation_ =
                cache_policy::next_generation(view_generation_);
            schedule_artwork_request_update();
        }
        safe_invalidate();
        schedule_interaction_commit(
            interaction::DeferredEffect::
                refresh_marquee_owner);
    }

    void finish_toolbar_splitter_drag(
        bool commit,
        bool release_capture = true) noexcept {
        if (!toolbar_splitter_dragging_) {
            return;
        }
        const bool changed =
            toolbar_splitter_preview_height_dip_ !=
            configuration_.search_toolbar_height_dip;
        toolbar_splitter_dragging_ = false;
        if (commit) {
            configuration_.search_toolbar_height_dip =
                toolbar_splitter_preview_height_dip_;
            configuration_.normalize();
        } else {
            toolbar_splitter_preview_height_dip_ =
                configuration_.search_toolbar_height_dip;
        }
        if (release_capture && GetCapture() == m_hWnd) {
            ReleaseCapture();
        }
        splitter_tracking_leave_ = false;
        const auto layout = current_layout();
        if (commit && changed) {
            clamp_first_visible(layout);
            reveal_selected(layout);
            view_generation_ =
                cache_policy::next_generation(view_generation_);
            schedule_artwork_request_update();
        }
        schedule_interaction_commit(
            interaction::DeferredEffect::
                refresh_marquee_owner);
        safe_invalidate_rect(layout.browser);
    }

    void on_mouse_move(UINT, CPoint point) noexcept {
        if (in_layout_edit_mode()) {
            return;
        }
        marquee_pointer_inside_ = true;
        marquee_pointer_position_ = point;
        if (column_dragging_) {
            const auto preview =
                layout_policy::preview_column_resize(
                    column_drag_committed_layout_.policy,
                    column_drag_start_profile_,
                    column_drag_left_,
                    column_drag_right_,
                    static_cast<int>(
                        static_cast<std::int64_t>(point.x) -
                        column_drag_start_x_));
            if (preview.valid &&
                preview.profile !=
                    column_drag_preview_profile_) {
                column_drag_preview_profile_ =
                    preview.profile;
                schedule_interaction_commit(
                    interaction::DeferredEffect::
                        repaint_table);
            }
            return;
        }
        if (splitter_dragging_) {
            const auto requested =
                layout_policy::shifted_artwork_percent(
                    splitter_drag_start_percent_,
                    static_cast<std::int64_t>(point.y) -
                        splitter_drag_start_y_,
                    splitter_committed_layout_.
                        policy.client.height);
            if (requested != splitter_preview_percent_) {
                splitter_preview_percent_ = requested;
                synchronize_mosaic_window(current_layout());
                schedule_interaction_commit(
                    interaction::DeferredEffect::
                        repaint_full_layout);
            }
            return;
        }
        if (toolbar_splitter_dragging_) {
            const auto requested =
                layout_policy::shifted_toolbar_height_dip(
                    toolbar_splitter_drag_start_height_dip_,
                    static_cast<std::int64_t>(point.y) -
                        toolbar_splitter_drag_start_y_,
                    toolbar_splitter_committed_layout_.
                        policy.dpi_percent);
            if (requested !=
                toolbar_splitter_preview_height_dip_) {
                toolbar_splitter_preview_height_dip_ =
                    requested;
                schedule_interaction_commit(
                    interaction::DeferredEffect::
                        repaint_toolbar |
                    interaction::DeferredEffect::
                        repaint_row_viewport);
            }
            return;
        }
        const auto layout = current_layout();
        const bool hovered =
            splitter_contains(layout, point);
        const auto column_hover =
            column_separator_at(layout, point);
        track_splitter_leave();
        if (hovered != splitter_hovered_) {
            splitter_hovered_ = hovered;
            invalidate_splitter(layout);
        }
        if (!same_column_separator(
                column_hover, column_separator_hover_)) {
            column_separator_hover_ = column_hover;
            invalidate_column_header(layout);
        }
        update_marquee_hover(point, layout);
    }

    void on_mouse_leave() noexcept {
        splitter_tracking_leave_ = false;
        if (splitter_dragging_ ||
            toolbar_splitter_dragging_ ||
            column_dragging_) {
            return;
        }
        const auto layout = current_layout();
        marquee_pointer_inside_ = false;
        schedule_interaction_commit(
            interaction::DeferredEffect::
                refresh_marquee_owner);
        if (column_separator_hover_.hit) {
            column_separator_hover_ = {};
            invalidate_column_header(layout);
        }
        if (splitter_hovered_) {
            splitter_hovered_ = false;
            invalidate_splitter(layout);
        }
    }

    void on_left_button_up(UINT, CPoint point) noexcept {
        if (column_dragging_) {
            const auto preview =
                layout_policy::preview_column_resize(
                    column_drag_committed_layout_.policy,
                    column_drag_start_profile_,
                    column_drag_left_,
                    column_drag_right_,
                    static_cast<int>(
                        static_cast<std::int64_t>(point.x) -
                        column_drag_start_x_));
            if (preview.valid) {
                column_drag_preview_profile_ =
                    preview.profile;
            }
            finish_column_drag(true);
            return;
        }
        if (splitter_dragging_) {
            const auto requested =
                layout_policy::shifted_artwork_percent(
                    splitter_drag_start_percent_,
                    static_cast<std::int64_t>(point.y) -
                        splitter_drag_start_y_,
                    splitter_committed_layout_.
                        policy.client.height);
            splitter_preview_percent_ = requested;
            finish_splitter_drag(true);
            return;
        }
        if (toolbar_splitter_dragging_) {
            const auto requested =
                layout_policy::shifted_toolbar_height_dip(
                    toolbar_splitter_drag_start_height_dip_,
                    static_cast<std::int64_t>(point.y) -
                        toolbar_splitter_drag_start_y_,
                    toolbar_splitter_committed_layout_.
                        policy.dpi_percent);
            toolbar_splitter_preview_height_dip_ =
                requested;
            finish_toolbar_splitter_drag(true);
            return;
        }
        SetMsgHandled(FALSE);
    }

    void on_capture_changed(HWND) noexcept {
        if (column_dragging_) {
            finish_column_drag(true, false);
        } else if (splitter_dragging_) {
            finish_splitter_drag(true, false);
        } else if (toolbar_splitter_dragging_) {
            finish_toolbar_splitter_drag(true, false);
        }
    }

    BOOL on_set_cursor(
        CWindow,
        UINT hit_test,
        UINT) noexcept {
        if (in_layout_edit_mode() || hit_test != HTCLIENT) {
            SetMsgHandled(FALSE);
            return FALSE;
        }
        bool over_column_separator = column_dragging_;
        if (!over_column_separator) {
            CPoint point{};
            if (GetCursorPos(&point)) {
                ScreenToClient(&point);
                over_column_separator =
                    column_separator_at(
                        current_layout(), point).hit;
            }
        }
        if (over_column_separator) {
            SetCursor(LoadCursor(nullptr, IDC_SIZEWE));
            return TRUE;
        }
        bool over_splitter =
            splitter_dragging_ ||
            toolbar_splitter_dragging_;
        if (!over_splitter) {
            CPoint point{};
            if (GetCursorPos(&point)) {
                ScreenToClient(&point);
                const auto layout = current_layout();
                over_splitter =
                    splitter_contains(layout, point) ||
                    toolbar_splitter_contains(layout, point);
            }
        }
        if (!over_splitter) {
            SetMsgHandled(FALSE);
            return FALSE;
        }
        SetCursor(LoadCursor(nullptr, IDC_SIZENS));
        return TRUE;
    }

    void on_left_button_down(UINT, CPoint point) noexcept {
        const bool focused = request_focus();
        if (in_layout_edit_mode()) {
            return;
        }
        const auto layout = current_layout();
        const auto column_separator =
            column_separator_at(layout, point);
        if (column_separator.hit) {
            reset_marquee();
            column_drag_committed_layout_ = layout;
            column_drag_start_x_ = point.x;
            column_drag_start_profile_ =
                configuration_.table_column_width_profile;
            column_drag_preview_profile_ =
                column_drag_start_profile_;
            column_drag_left_ = column_separator.left;
            column_drag_right_ = column_separator.right;
            column_separator_hover_ = column_separator;
            column_dragging_ = true;
            track_splitter_leave();
            SetCapture();
            if (GetCapture() != m_hWnd) {
                column_dragging_ = false;
                column_drag_left_ =
                    layout_policy::ColumnId::none;
                column_drag_right_ =
                    layout_policy::ColumnId::none;
                column_separator_hover_ = {};
            }
            invalidate_column_header(layout);
            return;
        }
        if (splitter_contains(layout, point)) {
            reset_marquee();
            splitter_committed_layout_ = layout;
            splitter_drag_start_y_ = point.y;
            splitter_drag_start_percent_ =
                configuration_.artwork_region_percent;
            splitter_preview_percent_ =
                splitter_drag_start_percent_;
            splitter_artwork_fallback_active_ = true;
            splitter_dragging_ = true;
            splitter_hovered_ = true;
            track_splitter_leave();
            SetCapture();
            if (GetCapture() != m_hWnd) {
                splitter_dragging_ = false;
                splitter_hovered_ = false;
                splitter_artwork_fallback_active_ = false;
            }
            invalidate_splitter(layout);
            return;
        }
        if (toolbar_splitter_contains(layout, point)) {
            reset_marquee();
            toolbar_splitter_committed_layout_ = layout;
            toolbar_splitter_drag_start_y_ = point.y;
            toolbar_splitter_drag_start_height_dip_ =
                configuration_.search_toolbar_height_dip;
            toolbar_splitter_preview_height_dip_ =
                toolbar_splitter_drag_start_height_dip_;
            toolbar_splitter_dragging_ = true;
            track_splitter_leave();
            SetCapture();
            if (GetCapture() != m_hWnd) {
                toolbar_splitter_dragging_ = false;
                toolbar_splitter_preview_height_dip_ =
                    configuration_.search_toolbar_height_dip;
            }
            return;
        }
        if (contains(layout.search, point)) {
            search_has_focus_ = focused;
            safe_invalidate();
            return;
        }
        if (search_has_focus_) {
            search_has_focus_ = false;
            safe_invalidate();
        }
        const auto hit_row = row_from_point(point, layout);
        if (hit_row.kind == drilldown::RowKind::track) {
            focus_expanded_track(
                hit_row.album, hit_row.track);
            return;
        }
        if (hit_row.kind == drilldown::RowKind::album) {
            if (hit_row.album == selected_row_) {
                if (drilldown::is_expanded(
                        drilldown_state_, projection_count())) {
                    collapse_selected_album();
                } else {
                    expand_selected_album();
                }
                return;
            }
            select_row(hit_row.album, true, true);
            return;
        }
        if (contains(layout.stage, point) &&
            projection_count() > 0U) {
            const auto stage_row =
                stage_row_from_point(point, layout);
            if (stage_row != lv::no_album) {
                select_row(stage_row, true, true);
                return;
            }
            move_selection(
                static_cast<float>(point.x) <
                        layout.stage.X +
                            layout.stage.Width * 0.5f
                    ? -1
                    : 1);
        }
    }

    void on_left_button_double_click(
        UINT,
        CPoint point) noexcept {
        if (in_layout_edit_mode()) {
            return;
        }
        request_focus();
        const auto layout = current_layout();
        if (splitter_contains(layout, point) ||
            toolbar_splitter_contains(layout, point) ||
            column_separator_at(layout, point).hit) {
            return;
        }
        const auto hit_row = row_from_point(point, layout);
        if (hit_row.kind == drilldown::RowKind::track) {
            if (focus_expanded_track(
                    hit_row.album, hit_row.track)) {
                play_focused_item();
            }
            return;
        }
        auto row =
            hit_row.kind == drilldown::RowKind::album
                ? hit_row.album
                : stage_row_from_point(point, layout);
        if (row != lv::no_album) {
            select_row(row, false, false);
            play_selected_album();
        }
    }
    void set_render_mode(lv::RenderMode mode) noexcept {
        mode = lv::configuration_policy::normalize_render_mode(
            static_cast<std::int32_t>(mode));
        if (configuration_.render_mode == mode) {
            return;
        }
        configuration_.render_mode = mode;
        configuration_.normalize();
        if (mode != lv::RenderMode::single_cover) {
            clear_coherent_single_cover();
        }

        render_state_.mode = mode;
        render_state_ =
            mode_state::normalize(
                render_state_, projection_count());
        mosaic_window_first_ = lv::no_album;
        const auto layout = current_layout();
        synchronize_mosaic_window(layout);
        if (mode == lv::RenderMode::single_cover) {
            (void)adopt_selected_cover_if_resident(layout);
        }
        apply_menu_effects(
            menu_policy::full_layout_and_artwork);
    }

    void set_view_mode(lv::LibraryViewMode mode) noexcept {
        mode = lv::configuration_policy::normalize_view_mode(
            static_cast<std::int32_t>(mode));
        if (configuration_.view_mode == mode) {
            return;
        }
        configuration_.view_mode = mode;
        configuration_.normalize();
        request_current_projection_rebuild(true);
    }

    void on_context_menu(
        CWindow,
        CPoint point) noexcept {
        if (in_layout_edit_mode()) {
            return;
        }
        request_focus();
        const bool keyboard_invoked =
            point.x == -1 && point.y == -1;
        bool context_track =
            drilldown::is_expanded(
                drilldown_state_, projection_count()) &&
            drilldown_state_.focused_track <
                expanded_track_count();
        if (!keyboard_invoked) {
            CPoint client = point;
            ScreenToClient(&client);
            const auto layout = current_layout();
            const auto hit_row =
                row_from_point(client, layout);
            if (hit_row.kind == drilldown::RowKind::track) {
                context_track = focus_expanded_track(
                    hit_row.album, hit_row.track);
            } else {
                auto row =
                    hit_row.kind == drilldown::RowKind::album
                        ? hit_row.album
                        : stage_row_from_point(client, layout);
                if (row != lv::no_album) {
                    select_row(row, false, true);
                    context_track = false;
                }
            }
        } else {
            RECT client{};
            GetClientRect(&client);
            point = CPoint(
                (client.left + client.right) / 2,
                (client.top + client.bottom) / 2);
            ClientToScreen(&point);
        }

        // TrackPopupMenu runs a nested message loop. Capture the handles now
        // so playback-follow or projection commits cannot retarget play,
        // queue, or destructive native actions while the menu is open.
        ContextActionTarget context_target;
        const bool context_target_available =
            capture_context_target(
                context_track, context_target);
        context_track =
            context_target_available &&
            context_target.focused_track;

        using Command = menu_policy::Command;
        const auto command_id = [](Command command) noexcept {
            return static_cast<UINT>(menu_policy::id(command));
        };
        constexpr auto& row_values = menu_policy::row_height_dip;
        constexpr auto& artwork_values =
            menu_policy::artwork_region_percent;
        constexpr auto& gap_values =
            menu_policy::artwork_table_gap_dip;
        constexpr auto& percentage_values =
            menu_policy::percentage;
        constexpr auto& cover_size_values =
            menu_policy::single_cover_size_percent;
        constexpr auto& border_weight_values =
            menu_policy::border_weight;
        constexpr auto& shadow_depth_values =
            menu_policy::shadow_depth;
        constexpr auto& border_tone_values =
            menu_policy::border_tone;
        constexpr auto& marquee_values =
            menu_policy::marquee_hover_delay_ms;

        HMENU menu = CreatePopupMenu();
        HMENU browse_menu = CreatePopupMenu();
        HMENU modes = CreatePopupMenu();
        HMENU views = CreatePopupMenu();
        HMENU sort_menu = CreatePopupMenu();
        HMENU follow = CreatePopupMenu();
        HMENU appearance_menu = CreatePopupMenu();
        HMENU columns_menu = CreatePopupMenu();
        HMENU marquee_menu = CreatePopupMenu();
        HMENU sizes_menu = CreatePopupMenu();
        HMENU cover_size_menu = CreatePopupMenu();
        HMENU artwork_frame_menu = CreatePopupMenu();
        HMENU border_weight_menu = CreatePopupMenu();
        HMENU shadow_depth_menu = CreatePopupMenu();
        HMENU border_tone_menu = CreatePopupMenu();
        HMENU background_menu = CreatePopupMenu();
        HMENU background_source_menu = CreatePopupMenu();
        HMENU row_menu = CreatePopupMenu();
        HMENU artwork_menu = CreatePopupMenu();
        HMENU gap_menu = CreatePopupMenu();
        HMENU tint_menu = CreatePopupMenu();
        HMENU scrim_menu = CreatePopupMenu();
        HMENU album_art_blur_menu = CreatePopupMenu();
        HMENU glass_menu = CreatePopupMenu();
        HMENU diagnostics_menu = CreatePopupMenu();
        HMENU maintenance_menu = CreatePopupMenu();
        const std::array<HMENU, 26> created_menus{
            menu,
            browse_menu,
            modes,
            views,
            sort_menu,
            follow,
            appearance_menu,
            columns_menu,
            marquee_menu,
            sizes_menu,
            cover_size_menu,
            artwork_frame_menu,
            border_weight_menu,
            shadow_depth_menu,
            border_tone_menu,
            background_menu,
            background_source_menu,
            row_menu,
            artwork_menu,
            gap_menu,
            tint_menu,
            scrim_menu,
            album_art_blur_menu,
            glass_menu,
            diagnostics_menu,
            maintenance_menu};
        if (std::any_of(
                created_menus.begin(),
                created_menus.end(),
                [](HMENU value) { return value == nullptr; })) {
            for (const auto created : created_menus) {
                if (created) {
                    DestroyMenu(created);
                }
            }
            return;
        }

        const auto checked = [](bool value) noexcept {
            return MF_STRING | (value ? MF_CHECKED : MF_UNCHECKED);
        };
        AppendMenu(
            menu,
            context_target_available ? MF_STRING : MF_GRAYED,
            command_id(Command::enqueue),
            context_track
                ? L"Add selected track to playback queue"
                : L"Add selected album to playback queue");
        AppendMenu(
            menu,
            context_target_available ? MF_STRING : MF_GRAYED,
            command_id(Command::play),
            context_track
                ? L"Play selected album from this track"
                : L"Play selected album");
        AppendMenu(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenu(
            menu,
            context_target_available ? MF_STRING : MF_GRAYED,
            command_id(Command::native_actions),
            L"foobar2000 actions...");
        AppendMenu(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenu(
            modes,
            checked(configuration_.render_mode ==
                    lv::RenderMode::single_cover),
            command_id(Command::single_cover),
            L"Single Cover");
        AppendMenu(
            modes,
            checked(configuration_.render_mode ==
                    lv::RenderMode::mosaic_wall),
            command_id(Command::mosaic),
            L"Mosaic Wall");
        CheckMenuRadioItem(
            modes,
            command_id(Command::single_cover),
            command_id(Command::mosaic),
            configuration_.render_mode ==
                    lv::RenderMode::mosaic_wall
                ? command_id(Command::mosaic)
                : command_id(Command::single_cover),
            MF_BYCOMMAND);
        AppendMenu(
            appearance_menu,
            MF_POPUP,
            reinterpret_cast<UINT_PTR>(modes),
            L"Artwork presentation");

        const std::array<
            std::pair<Command, lv::LibraryViewMode>, 6> view_items{{
            {Command::view_artist_album_year,
             lv::LibraryViewMode::artist_album_year},
            {Command::view_folder,
             lv::LibraryViewMode::folder_structure},
            {Command::view_album, lv::LibraryViewMode::album},
            {Command::view_artist, lv::LibraryViewMode::artist},
            {Command::view_genre, lv::LibraryViewMode::genre},
            {Command::view_year, lv::LibraryViewMode::year}}};
        for (const auto& item : view_items) {
            AppendMenu(
                views,
                checked(configuration_.view_mode == item.second),
                command_id(item.first),
                view_mode_name(item.second).c_str());
        }
        CheckMenuRadioItem(
            views,
            command_id(Command::view_artist_album_year),
            command_id(Command::view_year),
            command_id(menu_policy::offset_command(
                Command::view_artist_album_year,
                static_cast<std::size_t>(
                    configuration_.view_mode))),
            MF_BYCOMMAND);
        AppendMenu(
            sort_menu,
            checked(
                configuration_.sort_direction ==
                lv::SortDirection::ascending),
            command_id(Command::sort_ascending),
            L"Ascending");
        AppendMenu(
            sort_menu,
            checked(
                configuration_.sort_direction ==
                lv::SortDirection::descending),
            command_id(Command::sort_descending),
            L"Descending");
        CheckMenuRadioItem(
            sort_menu,
            command_id(Command::sort_ascending),
            command_id(Command::sort_descending),
            configuration_.sort_direction ==
                    lv::SortDirection::descending
                ? command_id(Command::sort_descending)
                : command_id(Command::sort_ascending),
            MF_BYCOMMAND);
        AppendMenu(
            browse_menu,
            MF_POPUP,
            reinterpret_cast<UINT_PTR>(views),
            L"Library order");
        AppendMenu(
            browse_menu,
            MF_POPUP,
            reinterpret_cast<UINT_PTR>(sort_menu),
            L"Sort direction");

        AppendMenu(
            follow,
            checked(
                configuration_.follow_mode ==
                lv::SelectionFollowMode::library_selection),
            command_id(Command::follow_selection),
            L"Follow foobar2000 / browser selection");
        AppendMenu(
            follow,
            checked(
                configuration_.follow_mode ==
                lv::SelectionFollowMode::now_playing),
            command_id(Command::follow_playback),
            L"Follow now playing");
        CheckMenuRadioItem(
            follow,
            command_id(Command::follow_selection),
            command_id(Command::follow_playback),
            configuration_.follow_mode ==
                    lv::SelectionFollowMode::now_playing
                ? command_id(Command::follow_playback)
                : command_id(Command::follow_selection),
            MF_BYCOMMAND);
        AppendMenu(
            browse_menu,
            MF_POPUP,
            reinterpret_cast<UINT_PTR>(follow),
            L"Selection follows");
        AppendMenu(browse_menu, MF_SEPARATOR, 0, nullptr);
        AppendMenu(
            browse_menu,
            checked(configuration_.wrap_cover_navigation),
            command_id(Command::wrap),
            L"Wrap navigation at the ends");
        AppendMenu(browse_menu, MF_SEPARATOR, 0, nullptr);
        AppendMenu(
            browse_menu,
            search_text_.empty() ? MF_GRAYED : MF_STRING,
            command_id(Command::clear_search),
            L"Clear current search");
        AppendMenu(
            menu,
            MF_POPUP,
            reinterpret_cast<UINT_PTR>(browse_menu),
            L"Browse");

        AppendMenu(
            columns_menu,
            checked(configuration_.show_thumbnails),
            command_id(Command::thumbnails),
            L"Album thumbnails");
        AppendMenu(
            columns_menu,
            checked(configuration_.show_year),
            command_id(Command::year),
            L"Year column");
        AppendMenu(
            columns_menu,
            checked(configuration_.show_track_count),
            command_id(Command::tracks),
            L"Track count and duration");
        const auto append_numeric_menu =
            [&checked, &command_id](
                HMENU target,
                Command base,
                const auto& values,
                int current,
                const wchar_t* suffix) {
                for (std::size_t index = 0U;
                     index < values.size();
                     ++index) {
                    const auto label =
                        std::to_wstring(values[index]) + suffix;
                    AppendMenu(
                        target,
                        checked(current == values[index]),
                        command_id(menu_policy::offset_command(
                            base, index)),
                        label.c_str());
                }
                for (std::size_t index = 0U;
                     index < values.size();
                     ++index) {
                    if (current == values[index]) {
                        CheckMenuRadioItem(
                            target,
                            command_id(base),
                            command_id(
                                menu_policy::offset_command(
                                    base, values.size() - 1U)),
                            command_id(
                                menu_policy::offset_command(
                                    base, index)),
                            MF_BYCOMMAND);
                        break;
                    }
                }
            };
        const auto append_named_radio_menu =
            [&checked, &command_id](
                HMENU target,
                Command base,
                const auto& values,
                const auto current,
                const auto& labels) {
                if (values.size() != labels.size()) {
                    return;
                }
                for (std::size_t index = 0U;
                     index < values.size();
                     ++index) {
                    AppendMenu(
                        target,
                        checked(current == values[index]),
                        command_id(menu_policy::offset_command(
                            base, index)),
                        labels[index]);
                }
                const auto found = std::find(
                    values.begin(), values.end(), current);
                if (found != values.end()) {
                    const auto index = static_cast<std::size_t>(
                        std::distance(values.begin(), found));
                    CheckMenuRadioItem(
                        target,
                        command_id(base),
                        command_id(menu_policy::offset_command(
                            base, values.size() - 1U)),
                        command_id(menu_policy::offset_command(
                            base, index)),
                        MF_BYCOMMAND);
                }
            };
        const std::array<const wchar_t*, 7> cover_size_labels{{
            L"Smallest (40%)",
            L"Extra small (50%)",
            L"Small (60%)",
            L"Medium (70%)",
            L"Large (80%)",
            L"Extra large (90%)",
            L"Maximum (100%)"}};
        const std::array<const wchar_t*, 7> border_weight_labels{{
            L"Off",
            L"Minimal",
            L"Fine",
            L"Defined",
            L"Bold",
            L"Heavy",
            L"Maximum"}};
        const std::array<const wchar_t*, 6> shadow_depth_labels{{
            L"Off",
            L"Soft",
            L"Balanced",
            L"Strong",
            L"Deep",
            L"Maximum"}};
        const std::array<const wchar_t*, 4> border_tone_labels{{
            L"Album accent",
            L"Adaptive contrast",
            L"Bright neutral",
            L"Dark neutral"}};
        append_named_radio_menu(
            cover_size_menu,
            Command::single_cover_size_value_base,
            cover_size_values,
            configuration_.single_cover_size_percent,
            cover_size_labels);
        append_named_radio_menu(
            border_weight_menu,
            Command::border_weight_value_base,
            border_weight_values,
            configuration_.artwork_border_weight,
            border_weight_labels);
        append_named_radio_menu(
            shadow_depth_menu,
            Command::shadow_depth_value_base,
            shadow_depth_values,
            configuration_.artwork_shadow_depth,
            shadow_depth_labels);
        append_named_radio_menu(
            border_tone_menu,
            Command::border_tone_value_base,
            border_tone_values,
            configuration_.artwork_border_tone,
            border_tone_labels);
        append_numeric_menu(
            row_menu,
            Command::row_value_base,
            row_values,
            configuration_.row_height_dip,
            L" DIP");
        append_numeric_menu(
            artwork_menu,
            Command::artwork_value_base,
            artwork_values,
            configuration_.artwork_region_percent,
            L"%");
        append_numeric_menu(
            gap_menu,
            Command::gap_value_base,
            gap_values,
            configuration_.artwork_table_gap_dip,
            L" DIP");
        append_numeric_menu(
            marquee_menu,
            Command::marquee_hover_delay_value_base,
            marquee_values,
            configuration_.marquee_hover_delay_ms,
            L" ms");
        const auto row_label =
            L"Row height (" +
            std::to_wstring(configuration_.row_height_dip) + L" DIP)";
        const auto artwork_label =
            L"Artwork area height (" +
            std::to_wstring(
                configuration_.artwork_region_percent) + L"%)";
        const auto cover_size_label =
            L"Album cover size (" +
            std::to_wstring(
                configuration_.single_cover_size_percent) + L"%)";
        const auto gap_label =
            L"Artwork-to-list spacing (" +
            std::to_wstring(
                configuration_.artwork_table_gap_dip) + L" DIP)";
        AppendMenu(
            sizes_menu,
            MF_POPUP,
            reinterpret_cast<UINT_PTR>(row_menu),
            row_label.c_str());
        AppendMenu(
            sizes_menu,
            MF_POPUP,
            reinterpret_cast<UINT_PTR>(artwork_menu),
            artwork_label.c_str());
        AppendMenu(
            sizes_menu,
            MF_POPUP |
                (configuration_.render_mode ==
                         lv::RenderMode::single_cover
                     ? 0U
                     : MF_GRAYED),
            reinterpret_cast<UINT_PTR>(cover_size_menu),
            cover_size_label.c_str());
        AppendMenu(
            sizes_menu,
            MF_POPUP,
            reinterpret_cast<UINT_PTR>(gap_menu),
            gap_label.c_str());
        AppendMenu(
            appearance_menu,
            MF_POPUP,
            reinterpret_cast<UINT_PTR>(columns_menu),
            L"Columns");
        AppendMenu(
            appearance_menu,
            MF_POPUP,
            reinterpret_cast<UINT_PTR>(marquee_menu),
            L"Title scroll delay");
        AppendMenu(
            appearance_menu,
            MF_POPUP,
            reinterpret_cast<UINT_PTR>(sizes_menu),
            L"Layout and density");
        AppendMenu(
            artwork_frame_menu,
            MF_POPUP,
            reinterpret_cast<UINT_PTR>(border_weight_menu),
            L"Border weight");
        AppendMenu(
            artwork_frame_menu,
            MF_POPUP,
            reinterpret_cast<UINT_PTR>(shadow_depth_menu),
            L"Cast shadow");
        AppendMenu(
            artwork_frame_menu,
            MF_POPUP,
            reinterpret_cast<UINT_PTR>(border_tone_menu),
            L"Border tone");
        AppendMenu(
            appearance_menu,
            MF_POPUP,
            reinterpret_cast<UINT_PTR>(artwork_frame_menu),
            L"Artwork frame");

        AppendMenu(
            menu,
            MF_POPUP,
            reinterpret_cast<UINT_PTR>(appearance_menu),
            L"Appearance");
        const bool has_custom_background =
            !configuration_.background_path_utf8.empty();
        const bool custom_background_active =
            has_custom_background &&
            configuration_.background_source ==
                background_policy::SourceMode::custom_raster;
        const bool album_art_background_active =
            album_art_backdrop_selected();
        const bool custom_motion_available =
            background_motion_available();
        AppendMenu(
            background_source_menu,
            checked(album_art_background_active),
            command_id(Command::background_artwork),
            L"Album artwork");
        AppendMenu(
            background_source_menu,
            checked(custom_background_active) |
                (has_custom_background ? 0U : MF_GRAYED),
            command_id(Command::background_custom),
            L"Custom image or video");
        CheckMenuRadioItem(
            background_source_menu,
            command_id(Command::background_artwork),
            command_id(Command::background_custom),
            custom_background_active
                ? command_id(Command::background_custom)
                : command_id(Command::background_artwork),
            MF_BYCOMMAND);
        AppendMenu(
            background_source_menu,
            MF_SEPARATOR,
            0,
            nullptr);
        AppendMenu(
            background_source_menu,
            MF_STRING,
            command_id(Command::background_choose),
            has_custom_background
                ? L"Choose or replace custom media..."
                : L"Choose custom media...");
        AppendMenu(
            background_menu,
            MF_POPUP,
            reinterpret_cast<UINT_PTR>(
                background_source_menu),
            L"Source");
        AppendMenu(background_menu, MF_SEPARATOR, 0, nullptr);
        append_numeric_menu(
            album_art_blur_menu,
            Command::album_art_blur_value_base,
            percentage_values,
            configuration_.album_art_blur_percent,
            L"%");
        ModifyMenuW(
            album_art_blur_menu,
            command_id(Command::album_art_blur_value_base),
            MF_BYCOMMAND |
                checked(
                    configuration_.album_art_blur_percent == 0),
            command_id(Command::album_art_blur_value_base),
            L"No blur / full detail (0%)");
        const auto complete_blur_command =
            menu_policy::offset_command(
                Command::album_art_blur_value_base,
                percentage_values.size() - 1U);
        ModifyMenuW(
            album_art_blur_menu,
            command_id(complete_blur_command),
            MF_BYCOMMAND |
                checked(
                    configuration_.album_art_blur_percent == 100),
            command_id(complete_blur_command),
            L"Complete blur / no detail (100%)");
        append_numeric_menu(
            glass_menu,
            Command::glass_value_base,
            percentage_values,
            configuration_.glass_strength_percent,
            L"%");
        const auto album_art_blur_label =
            L"Artwork blur (" +
            std::to_wstring(
                configuration_.album_art_blur_percent) + L"%)";
        const auto glass_label =
            L"Glass strength (" +
            std::to_wstring(
                configuration_.glass_strength_percent) + L"%)";
        AppendMenu(
            background_menu,
            MF_POPUP |
                (album_art_background_active
                     ? 0U
                     : MF_GRAYED),
            reinterpret_cast<UINT_PTR>(album_art_blur_menu),
            album_art_blur_label.c_str());
        AppendMenu(
            background_menu,
            MF_POPUP |
                (album_art_background_active
                     ? 0U
                     : MF_GRAYED),
            reinterpret_cast<UINT_PTR>(glass_menu),
            glass_label.c_str());
        AppendMenu(background_menu, MF_SEPARATOR, 0, nullptr);
        append_numeric_menu(
            tint_menu,
            Command::tint_value_base,
            percentage_values,
            configuration_.background_tint_percent,
            L"%");
        append_numeric_menu(
            scrim_menu,
            Command::scrim_value_base,
            percentage_values,
            configuration_.background_scrim_percent,
            L"%");
        const auto tint_label =
            L"Tint (" +
            std::to_wstring(
                configuration_.background_tint_percent) + L"%)";
        const auto scrim_label =
            L"Dark overlay (" +
            std::to_wstring(
                configuration_.background_scrim_percent) + L"%)";
        AppendMenu(
            background_menu,
            MF_POPUP,
            reinterpret_cast<UINT_PTR>(tint_menu),
            tint_label.c_str());
        AppendMenu(
            background_menu,
            MF_POPUP |
                (custom_background_active
                     ? 0U
                     : MF_GRAYED),
            reinterpret_cast<UINT_PTR>(scrim_menu),
            scrim_label.c_str());
        AppendMenu(background_menu, MF_SEPARATOR, 0, nullptr);
        AppendMenu(
            background_menu,
            checked(!configuration_.background_reduced_motion) |
                (custom_motion_available
                     ? 0U
                     : MF_GRAYED),
            command_id(Command::background_animation),
            L"Play animated media");
        AppendMenu(
            background_menu,
            configuration_.background_source ==
                        background_policy::SourceMode::
                            album_art_backdrop &&
                    configuration_.background_path_utf8.empty() &&
                    configuration_.background_tint_percent ==
                        lv::configuration_policy::
                            background_tint_percent.fallback &&
                    configuration_.background_scrim_percent ==
                        lv::configuration_policy::
                            background_scrim_percent.fallback &&
                    configuration_.album_art_blur_percent ==
                        lv::configuration_policy::
                            album_art_blur_percent.fallback &&
                    configuration_.glass_strength_percent ==
                        lv::configuration_policy::
                            glass_strength_percent.fallback &&
                    !configuration_.background_reduced_motion
                ? MF_GRAYED
                : MF_STRING,
            command_id(Command::background_reset),
            L"Reset background");
        AppendMenu(
            menu,
            MF_POPUP,
            reinterpret_cast<UINT_PTR>(background_menu),
            L"Background");
        AppendMenu(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenu(
            maintenance_menu,
            MF_STRING,
            command_id(Command::rebuild),
            L"Refresh library index");
        AppendMenu(
            maintenance_menu,
            MF_STRING,
            command_id(Command::reset),
            L"Reset panel settings to defaults");
        AppendMenu(
            menu,
            MF_POPUP,
            reinterpret_cast<UINT_PTR>(maintenance_menu),
            L"Maintenance");
        AppendMenu(
            diagnostics_menu,
            checked(configuration_.console_diagnostics),
            command_id(Command::console_diagnostics),
            L"Console diagnostics");
        AppendMenu(
            diagnostics_menu,
            MF_STRING,
            command_id(Command::console_snapshot),
            L"Log current snapshot to Console");
        AppendMenu(
            menu,
            MF_POPUP,
            reinterpret_cast<UINT_PTR>(diagnostics_menu),
            L"Diagnostics");

        const auto command = static_cast<Command>(
            TrackPopupMenu(
                menu,
                TPM_RETURNCMD | TPM_RIGHTBUTTON,
                point.x,
                point.y,
                0,
                m_hWnd,
                nullptr));
        DestroyMenu(menu);

        if (command == Command::native_actions) {
            show_native_context_actions(
                context_target.native_items, point);
            return;
        }

        if (command == Command::console_diagnostics) {
            configuration_.console_diagnostics =
                !configuration_.console_diagnostics;
            console_diagnostics_policy_.reset();
            if (configuration_.console_diagnostics) {
                log_console_diagnostic(
                    diagnostics::Event::panel_lifecycle,
                    "console-diagnostics-enabled");
            }
            return;
        }
        if (command == Command::console_snapshot) {
            log_console_snapshot();
            return;
        }

        if (menu_policy::is_row_command(command)) {
            const auto requested =
                row_values[menu_policy::command_index(
                    command, Command::row_value_base)];
            const auto effects = menu_policy::if_changed(
                configuration_.row_height_dip != requested,
                menu_policy::row_layout_and_artwork);
            if (menu_policy::empty(effects)) {
                return;
            }
            configuration_.row_height_dip = requested;
            configuration_.normalize();
            apply_menu_effects(effects);
            return;
        }
        if (menu_policy::is_artwork_command(command)) {
            const auto requested =
                artwork_values[menu_policy::command_index(
                    command, Command::artwork_value_base)];
            const auto effects = menu_policy::if_changed(
                configuration_.artwork_region_percent != requested,
                menu_policy::full_layout_and_artwork);
            if (menu_policy::empty(effects)) {
                return;
            }
            configuration_.artwork_region_percent = requested;
            configuration_.normalize();
            apply_menu_effects(effects);
            return;
        }
        if (menu_policy::is_gap_command(command)) {
            const auto requested =
                gap_values[menu_policy::command_index(
                    command, Command::gap_value_base)];
            const auto effects = menu_policy::if_changed(
                configuration_.artwork_table_gap_dip != requested,
                menu_policy::full_layout_and_artwork);
            if (menu_policy::empty(effects)) {
                return;
            }
            configuration_.artwork_table_gap_dip = requested;
            configuration_.normalize();
            apply_menu_effects(effects);
            return;
        }
        if (menu_policy::is_marquee_hover_delay_command(command)) {
            const auto requested =
                marquee_values[menu_policy::command_index(
                    command,
                    Command::marquee_hover_delay_value_base)];
            const auto effects = menu_policy::if_changed(
                configuration_.marquee_hover_delay_ms != requested,
                menu_policy::marquee_timing);
            if (menu_policy::empty(effects)) {
                return;
            }
            configuration_.marquee_hover_delay_ms =
                requested;
            configuration_.normalize();
            apply_menu_effects(effects);
            return;
        }
        if (menu_policy::is_single_cover_size_command(command)) {
            const auto requested =
                cover_size_values[menu_policy::command_index(
                    command,
                    Command::single_cover_size_value_base)];
            if (configuration_.single_cover_size_percent ==
                requested) {
                return;
            }
            configuration_.single_cover_size_percent = requested;
            configuration_.normalize();
            if (configuration_.render_mode ==
                lv::RenderMode::single_cover) {
                apply_menu_effects(menu_policy::stage_only);
            }
            return;
        }
        if (menu_policy::is_border_weight_command(command)) {
            const auto requested =
                border_weight_values[menu_policy::command_index(
                    command,
                    Command::border_weight_value_base)];
            const auto effects = menu_policy::if_changed(
                configuration_.artwork_border_weight != requested,
                menu_policy::stage_only);
            if (menu_policy::empty(effects)) {
                return;
            }
            configuration_.artwork_border_weight = requested;
            configuration_.normalize();
            apply_menu_effects(effects);
            return;
        }
        if (menu_policy::is_shadow_depth_command(command)) {
            const auto requested =
                shadow_depth_values[menu_policy::command_index(
                    command,
                    Command::shadow_depth_value_base)];
            const auto effects = menu_policy::if_changed(
                configuration_.artwork_shadow_depth != requested,
                menu_policy::stage_only);
            if (menu_policy::empty(effects)) {
                return;
            }
            configuration_.artwork_shadow_depth = requested;
            configuration_.normalize();
            apply_menu_effects(effects);
            return;
        }
        if (menu_policy::is_border_tone_command(command)) {
            const auto requested =
                border_tone_values[menu_policy::command_index(
                    command,
                    Command::border_tone_value_base)];
            const auto effects = menu_policy::if_changed(
                configuration_.artwork_border_tone != requested,
                menu_policy::stage_only);
            if (menu_policy::empty(effects)) {
                return;
            }
            configuration_.artwork_border_tone = requested;
            configuration_.normalize();
            apply_menu_effects(effects);
            return;
        }
        if (menu_policy::is_tint_command(command)) {
            const auto requested =
                percentage_values[
                    menu_policy::command_index(
                        command, Command::tint_value_base)];
            const auto effects = menu_policy::if_changed(
                configuration_.background_tint_percent != requested,
                menu_policy::stage_only);
            if (menu_policy::empty(effects)) {
                return;
            }
            configuration_.background_tint_percent = requested;
            configuration_.normalize();
            apply_menu_effects(effects);
            return;
        }
        if (menu_policy::is_scrim_command(command)) {
            const auto requested =
                percentage_values[
                    menu_policy::command_index(
                        command, Command::scrim_value_base)];
            const auto effects = menu_policy::if_changed(
                configuration_.background_scrim_percent != requested,
                menu_policy::stage_only);
            if (menu_policy::empty(effects)) {
                return;
            }
            configuration_.background_scrim_percent = requested;
            configuration_.normalize();
            apply_menu_effects(effects);
            return;
        }
        if (menu_policy::is_album_art_blur_command(command)) {
            if (!album_art_backdrop_selected()) {
                return;
            }
            const auto requested =
                percentage_values[
                    menu_policy::command_index(
                        command,
                        Command::album_art_blur_value_base)];
            const auto effects = menu_policy::if_changed(
                configuration_.album_art_blur_percent !=
                    requested,
                menu_policy::stage_only);
            if (menu_policy::empty(effects)) {
                return;
            }
            configuration_.album_art_blur_percent = requested;
            configuration_.normalize();
            album_art_backdrop_runtime_.cancel();
            album_art_backdrop_request_identity_ = {};
            album_art_backdrop_refresh_deferred_ = false;
            queue_selected_album_art_backdrop(
                current_layout(), false, true);
            apply_menu_effects(effects);
            return;
        }
        if (menu_policy::is_glass_command(command)) {
            if (!album_art_backdrop_selected()) {
                return;
            }
            const auto requested =
                percentage_values[
                    menu_policy::command_index(
                        command,
                        Command::glass_value_base)];
            const auto effects = menu_policy::if_changed(
                configuration_.glass_strength_percent !=
                    requested,
                menu_policy::stage_only);
            if (menu_policy::empty(effects)) {
                return;
            }
            configuration_.glass_strength_percent = requested;
            configuration_.normalize();
            apply_menu_effects(effects);
            return;
        }
        if (command == Command::background_choose) {
            (void)choose_background_media();
            return;
        }

        switch (command) {
        case Command::play:
            (void)play_context_target(context_target);
            return;
        case Command::enqueue:
            (void)enqueue_context_target(context_target);
            return;
        case Command::single_cover:
            set_render_mode(lv::RenderMode::single_cover);
            return;
        case Command::mosaic:
            set_render_mode(lv::RenderMode::mosaic_wall);
            return;
        case Command::view_artist_album_year:
        case Command::view_folder:
        case Command::view_album:
        case Command::view_artist:
        case Command::view_genre:
        case Command::view_year:
            set_view_mode(static_cast<lv::LibraryViewMode>(
                menu_policy::command_index(
                    command, Command::view_artist_album_year)));
            return;
        case Command::sort_ascending:
            if (configuration_.sort_direction ==
                lv::SortDirection::ascending) {
                return;
            }
            configuration_.sort_direction =
                lv::SortDirection::ascending;
            configuration_.normalize();
            request_current_projection_rebuild(true);
            return;
        case Command::sort_descending:
            if (configuration_.sort_direction ==
                lv::SortDirection::descending) {
                return;
            }
            configuration_.sort_direction =
                lv::SortDirection::descending;
            configuration_.normalize();
            request_current_projection_rebuild(true);
            return;
        case Command::follow_selection:
            if (configuration_.follow_mode ==
                lv::SelectionFollowMode::library_selection) {
                return;
            }
            configuration_.follow_mode =
                lv::SelectionFollowMode::library_selection;
            configuration_.normalize();
            refresh_shared_selection();
            apply_external_follow_target();
            return;
        case Command::follow_playback:
            if (configuration_.follow_mode ==
                lv::SelectionFollowMode::now_playing) {
                return;
            }
            configuration_.follow_mode =
                lv::SelectionFollowMode::now_playing;
            configuration_.normalize();
            refresh_playback_track();
            apply_external_follow_target();
            return;
        case Command::thumbnails: {
            configuration_.show_thumbnails =
                !configuration_.show_thumbnails;
            configuration_.normalize();
            apply_menu_effects(
                menu_policy::table_and_artwork);
            return;
        }
        case Command::year:
            configuration_.show_year = !configuration_.show_year;
            configuration_.normalize();
            apply_menu_effects(menu_policy::table_only);
            return;
        case Command::tracks:
            configuration_.show_track_count =
                !configuration_.show_track_count;
            configuration_.normalize();
            apply_menu_effects(menu_policy::table_only);
            return;
        case Command::wrap:
            configuration_.wrap_cover_navigation =
                !configuration_.wrap_cover_navigation;
            configuration_.normalize();
            return;
        case Command::background_artwork:
            if (album_art_background_active) {
                return;
            }
            configuration_.background_source =
                background_policy::SourceMode::album_art_backdrop;
            configuration_.normalize();
            invalidate_background_requests();
            clear_background_media_async();
            revoke_album_art_backdrop_source_authority();
            queue_selected_album_art_backdrop(
                current_layout(), true, true);
            apply_menu_effects(menu_policy::stage_motion);
            return;
        case Command::background_custom:
            (void)activate_configured_background();
            return;
        case Command::background_animation:
            if (!custom_motion_available) {
                return;
            }
            configuration_.background_reduced_motion =
                !configuration_.background_reduced_motion;
            configuration_.normalize();
            apply_menu_effects(menu_policy::stage_motion);
            return;
        case Command::background_reset: {
            const bool source_changed =
                configuration_.background_source !=
                background_policy::SourceMode::
                    album_art_backdrop;
            const bool changed =
                configuration_.background_source !=
                    background_policy::SourceMode::
                        album_art_backdrop ||
                !configuration_.background_path_utf8.empty() ||
                configuration_.background_tint_percent !=
                    lv::configuration_policy::
                        background_tint_percent.fallback ||
                configuration_.background_scrim_percent !=
                    lv::configuration_policy::
                        background_scrim_percent.fallback ||
                configuration_.background_reduced_motion ||
                configuration_.album_art_blur_percent !=
                    lv::configuration_policy::
                        album_art_blur_percent.fallback ||
                configuration_.glass_strength_percent !=
                    lv::configuration_policy::
                        glass_strength_percent.fallback;
            if (!changed) {
                return;
            }
            configuration_.background_source =
                background_policy::SourceMode::
                    album_art_backdrop;
            configuration_.background_path_utf8.clear();
            configuration_.background_tint_percent =
                lv::configuration_policy::
                    background_tint_percent.fallback;
            configuration_.background_scrim_percent =
                lv::configuration_policy::
                    background_scrim_percent.fallback;
            configuration_.background_reduced_motion = false;
            configuration_.album_art_blur_percent =
                lv::configuration_policy::
                    album_art_blur_percent.fallback;
            configuration_.glass_strength_percent =
                lv::configuration_policy::
                    glass_strength_percent.fallback;
            configuration_.normalize();
            invalidate_background_requests();
            clear_background_media_async();
            if (source_changed) {
                revoke_album_art_backdrop_source_authority();
            } else {
                cancel_album_art_backdrop_preparation();
                album_art_backdrop_refresh_deferred_ = false;
            }
            queue_selected_album_art_backdrop(
                current_layout(), source_changed, true);
            apply_menu_effects(menu_policy::stage_motion);
            return;
        }
        case Command::clear_search:
            clear_search();
            return;
        case Command::rebuild:
            // Let TrackPopupMenu return and the closed menu paint before the
            // required main-thread SDK snapshot is acquired.
            schedule_library_rebuild(false);
            return;
        case Command::reset:
            configuration_ = {};
            configuration_.normalize();
            clear_coherent_single_cover();
            revoke_album_art_backdrop_source_authority();
            console_diagnostics_policy_.reset();
            invalidate_background_requests();
            clear_background_media_async();
            search_text_.clear();
            search_select_all_ = false;
            search_anchor_ = {};
            search_anchor_active_ = false;
            render_state_.mode = configuration_.render_mode;
            render_state_ = mode_state::normalize(
                render_state_, projection_count());
            mosaic_window_first_ = lv::no_album;
            synchronize_mosaic_window(current_layout());
            apply_artwork_budget();
            request_current_projection_rebuild(false);
            apply_menu_effects({
                true,
                true,
                false,
                false,
                menu_policy::Invalidation::full});
            return;
        default:
            return;
        }
    }

protected:
    const ui_element_instance_callback::ptr m_callback;

private:
    FontCache font_cache_;
    std::unique_ptr<CpuArtworkFrameResources>
        cpu_artwork_frame_resources_;
    lv::LibraryConfiguration configuration_;
    std::shared_ptr<AsyncBridge> async_bridge_;
    std::shared_ptr<std::atomic_bool> library_cancel_;
    std::shared_ptr<std::atomic_bool> projection_cancel_;
    std::shared_ptr<const lv::RuntimeLibrary> runtime_library_;
    std::shared_ptr<const lv::RuntimeLibrary>
        pending_projection_runtime_;
    std::shared_ptr<const lv::ProjectionBundle>
        projection_bundle_;
    mode_state::State render_state_;
    drilldown::State drilldown_state_;
    StagePalette palette_;
    fb2k::imageRef coherent_single_cover_image_;
    stage_artwork::OwnerKey coherent_single_cover_owner_{};
    std::uint64_t coherent_single_cover_revision_ = 0U;
    metadb_handle_ptr shared_selection_track_;
    metadb_handle_ptr playback_track_;
    ui_selection_holder::ptr selection_holder_;
    std::unique_ptr<Gdiplus::Bitmap> back_buffer_;
    GpuRenderBridge gpu_renderer_;
    GpuSceneResources gpu_scene_resources_;
    std::vector<GpuArtworkFrameEntry> gpu_artwork_frame_;
    GpuArtworkFrameIndex gpu_artwork_frame_index_;
    const Gdiplus::Bitmap* gpu_last_video_bitmap_ = nullptr;
    std::optional<GpuRenderBackend> gpu_logged_backend_;
    bool back_buffer_coherent_ = false;
    bool legacy_back_buffer_needed_ = false;
    bool back_buffer_resize_scheduled_ = false;
    int pending_back_buffer_width_ = 0;
    int pending_back_buffer_height_ = 0;
    lv::BackgroundRasterCache background_media_;
    std::unique_ptr<lv::BackgroundRasterCache>
        background_replacement_;
    std::optional<BackgroundLoadRequest>
        background_replacement_request_;
    std::unique_ptr<Gdiplus::Bitmap> album_art_backdrop_;
    album_backdrop::Key album_art_backdrop_identity_{};
    album_backdrop::Key
        album_art_backdrop_request_identity_{};
    AlbumArtBackdropRuntime album_art_backdrop_runtime_;
    std::uint64_t album_art_backdrop_revision_ = 1U;
    std::uint64_t
        album_art_backdrop_selection_generation_ = 1U;
    std::uint64_t
        album_art_backdrop_target_library_generation_ = 0U;
    std::uint64_t album_art_backdrop_target_token_ = 0U;
    std::uint64_t album_art_backdrop_source_token_ = 0U;
    fb2k::memBlockRef album_art_backdrop_encoded_owner_;
    AlbumArtBackdropPixelOwner album_art_backdrop_pixel_owner_;
    fb2k::imageRef album_art_backdrop_direct_owner_;
    album_backdrop::Key album_art_backdrop_owner_identity_{};
    album_backdrop::Key
        album_art_backdrop_encoded_failure_identity_{};
    album_backdrop::Key
        album_art_backdrop_pixel_failure_identity_{};
    bool album_art_backdrop_pixel_capture_allowed_ = false;
    // True only while effective visibility defers exact replacement work.
    // A visible cache miss never authorizes stale backdrop presentation.
    bool album_art_backdrop_refresh_deferred_ = false;
    std::wstring search_text_;
    interaction::SearchAnchor search_anchor_{};
    interaction::EffectAccumulator pending_interaction_effects_{};
    interaction::HandoffEffectAccumulator
        pending_selection_handoff_effects_{};
    interaction::SettledEffectAccumulator
        pending_navigation_settled_effects_{};
    std::size_t selected_row_ = lv::no_album;
    std::size_t first_visible_row_ = 0U;
    std::size_t mosaic_window_first_ = lv::no_album;
    Layout splitter_committed_layout_{};
    Layout toolbar_splitter_committed_layout_{};
    Layout column_drag_committed_layout_{};
    table_interaction::MarqueeState marquee_state_{};
    table_interaction::MarqueePlan marquee_plan_{};
    CPoint marquee_pointer_position_{};
    bool marquee_pointer_inside_ = false;
    layout_policy::ColumnSeparatorHit
        column_separator_hover_{};
    layout_policy::ColumnId column_drag_left_ =
        layout_policy::ColumnId::none;
    layout_policy::ColumnId column_drag_right_ =
        layout_policy::ColumnId::none;
    int column_drag_start_x_ = 0;
    std::uint64_t column_drag_start_profile_ =
        table_interaction::automatic_width_profile;
    std::uint64_t column_drag_preview_profile_ =
        table_interaction::automatic_width_profile;
    int toolbar_splitter_drag_start_y_ = 0;
    int toolbar_splitter_drag_start_height_dip_ =
        lv::configuration_policy::
            search_toolbar_height_dip.fallback;
    int toolbar_splitter_preview_height_dip_ =
        lv::configuration_policy::
            search_toolbar_height_dip.fallback;
    int splitter_drag_start_y_ = 0;
    int splitter_drag_start_percent_ =
        lv::configuration_policy::
            artwork_region_percent.fallback;
    int splitter_preview_percent_ =
        lv::configuration_policy::
            artwork_region_percent.fallback;
    std::size_t playing_runtime_index_ = lv::no_album;
    std::uint64_t requested_library_generation_ = 0U;
    std::uint64_t requested_projection_generation_ = 0U;
    std::uint64_t requested_background_generation_ = 0U;
    std::uint64_t view_generation_ = 1U;
    raster_pacing::State raster_animation_cadence_{};
    int wheel_remainder_ = 0;
    int stage_wheel_remainder_ = 0;
    UINT animation_timer_interval_ms_ = 0U;
    bool library_job_running_ = false;
    bool library_refresh_unavailable_ = false;
    bool rebuild_after_job_ = false;
    bool library_debounce_armed_ = false;
    bool library_startup_debounce_armed_ = false;
    bool library_rebuild_deferred_ = false;
    bool library_startup_rebuild_deferred_ = false;
    bool projection_job_running_ = false;
    bool projection_restart_pending_ = false;
    bool projection_rebuild_deferred_ = false;
    bool pending_projection_preserve_selection_ = true;
    bool pending_projection_library_commit_ = false;
    bool search_debounce_armed_ = false;
    bool search_debounce_deferred_ = false;
    bool artwork_refresh_deferred_ = false;
    bool search_has_focus_ = false;
    bool search_select_all_ = false;
    bool search_anchor_active_ = false;
    bool publishing_selection_ = false;
    bool column_dragging_ = false;
    bool splitter_dragging_ = false;
    bool splitter_hovered_ = false;
    bool toolbar_splitter_dragging_ = false;
    bool splitter_tracking_leave_ = false;
    bool splitter_artwork_fallback_active_ = false;
    bool animation_timer_running_ = false;
    bool animation_timer_retry_posted_ = false;
    diagnostics::ConsoleDiagnosticsPolicy
        console_diagnostics_policy_;

    // Keep this member last. It destroys its weak callback state before the
    // rest of the panel can disappear and never calls a dead owner.
    ArtworkCacheRuntime artwork_cache_;
};

class LibraryVisualizerElement
    : public ui_element_impl_withpopup<LibraryVisualizerPanel> {};

service_factory_single_t<LibraryVisualizerElement>
    g_library_visualizer_factory;

} // namespace
