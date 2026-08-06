// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#include "../src/foo_library_visualizer/album_art_backdrop_image.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exception>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace backdrop_policy =
    samuel::library_visualizer::album_art_backdrop_policy;

using samuel::fb2kui::AlbumArtBackdropImagePreparation;
using samuel::fb2kui::AlbumArtBackdropPixelOwner;
using samuel::fb2kui::AlbumArtBackdropPixels;

class TestContext final {
public:
    bool expect(bool condition, const std::string& message) {
        ++checks_;
        if (!condition) {
            ++failures_;
            std::cerr << "FAIL: " << message << '\n';
        }
        return condition;
    }

    std::size_t checks() const noexcept {
        return checks_;
    }

    std::size_t failures() const noexcept {
        return failures_;
    }

private:
    std::size_t checks_ = 0U;
    std::size_t failures_ = 0U;
};

std::vector<std::uint32_t> make_pattern_pixels(
    std::uint32_t width,
    std::uint32_t height) {
    std::vector<std::uint32_t> pixels(
        static_cast<std::size_t>(width) * height);
    for (std::uint32_t y = 0U; y < height; ++y) {
        for (std::uint32_t x = 0U; x < width; ++x) {
            const bool coarse = ((x / 23U) + (y / 17U)) % 2U != 0U;
            std::uint32_t hash =
                (x + 1U) * 0x9e3779b9U ^
                (y + 1U) * 0x85ebca6bU;
            hash ^= hash >> 16U;
            hash *= 0x7feb352dU;
            hash ^= hash >> 15U;
            const auto red = static_cast<std::uint8_t>(
                ((hash >> 16U) + x * 3U + (coarse ? 91U : 0U)) &
                0xffU);
            const auto green = static_cast<std::uint8_t>(
                ((hash >> 8U) + y * 5U + (coarse ? 37U : 0U)) &
                0xffU);
            const auto blue = static_cast<std::uint8_t>(
                (hash + x * 7U + y * 11U + (coarse ? 149U : 0U)) &
                0xffU);
            pixels[static_cast<std::size_t>(y) * width + x] =
                0xff000000U |
                (static_cast<std::uint32_t>(red) << 16U) |
                (static_cast<std::uint32_t>(green) << 8U) |
                static_cast<std::uint32_t>(blue);
        }
    }
    return pixels;
}

bool write_bitmap_pixels(
    Gdiplus::Bitmap& bitmap,
    const std::vector<std::uint32_t>& pixels) {
    const auto width = bitmap.GetWidth();
    const auto height = bitmap.GetHeight();
    if (width == 0U || height == 0U ||
        pixels.size() != static_cast<std::size_t>(width) * height) {
        return false;
    }

    Gdiplus::BitmapData locked{};
    const Gdiplus::Rect bounds(
        0,
        0,
        static_cast<INT>(width),
        static_cast<INT>(height));
    if (bitmap.LockBits(
            &bounds,
            Gdiplus::ImageLockModeWrite,
            PixelFormat32bppPARGB,
            &locked) != Gdiplus::Ok ||
        !locked.Scan0 || locked.Stride == 0) {
        return false;
    }

    bool success = false;
    const auto stride = static_cast<std::int64_t>(locked.Stride);
    const auto stride_magnitude = stride < 0 ? -stride : stride;
    const auto row_bytes =
        static_cast<std::uint64_t>(width) * sizeof(std::uint32_t);
    if (static_cast<std::uint64_t>(stride_magnitude) >= row_bytes) {
        for (std::uint32_t y = 0U; y < height; ++y) {
            auto* row =
                static_cast<std::uint8_t*>(locked.Scan0) +
                static_cast<std::ptrdiff_t>(y) * locked.Stride;
            std::memcpy(
                row,
                pixels.data() + static_cast<std::size_t>(y) * width,
                static_cast<std::size_t>(row_bytes));
        }
        success = true;
    }
    bitmap.UnlockBits(&locked);
    return success;
}

std::vector<std::uint32_t> read_bitmap_pixels(
    Gdiplus::Bitmap* bitmap) {
    if (!bitmap || bitmap->GetLastStatus() != Gdiplus::Ok) {
        return {};
    }
    const auto width = bitmap->GetWidth();
    const auto height = bitmap->GetHeight();
    if (width == 0U || height == 0U) {
        return {};
    }

    Gdiplus::BitmapData locked{};
    const Gdiplus::Rect bounds(
        0,
        0,
        static_cast<INT>(width),
        static_cast<INT>(height));
    if (bitmap->LockBits(
            &bounds,
            Gdiplus::ImageLockModeRead,
            PixelFormat32bppPARGB,
            &locked) != Gdiplus::Ok ||
        !locked.Scan0 || locked.Stride == 0) {
        return {};
    }

    std::vector<std::uint32_t> pixels(
        static_cast<std::size_t>(width) * height);
    bool success = false;
    const auto stride = static_cast<std::int64_t>(locked.Stride);
    const auto stride_magnitude = stride < 0 ? -stride : stride;
    const auto row_bytes =
        static_cast<std::uint64_t>(width) * sizeof(std::uint32_t);
    if (static_cast<std::uint64_t>(stride_magnitude) >= row_bytes) {
        for (std::uint32_t y = 0U; y < height; ++y) {
            const auto* row =
                static_cast<const std::uint8_t*>(locked.Scan0) +
                static_cast<std::ptrdiff_t>(y) * locked.Stride;
            std::memcpy(
                pixels.data() + static_cast<std::size_t>(y) * width,
                row,
                static_cast<std::size_t>(row_bytes));
        }
        success = true;
    }
    bitmap->UnlockBits(&locked);
    return success ? std::move(pixels) : std::vector<std::uint32_t>{};
}

std::unique_ptr<Gdiplus::Bitmap> make_bitmap(
    std::uint32_t width,
    std::uint32_t height,
    const std::vector<std::uint32_t>& pixels) {
    auto bitmap = std::make_unique<Gdiplus::Bitmap>(
        static_cast<INT>(width),
        static_cast<INT>(height),
        PixelFormat32bppPARGB);
    if (!bitmap || bitmap->GetLastStatus() != Gdiplus::Ok ||
        !write_bitmap_pixels(*bitmap, pixels)) {
        return {};
    }
    return bitmap;
}

std::uint64_t channel_distance(
    std::uint32_t left,
    std::uint32_t right) noexcept {
    std::uint64_t total = 0U;
    for (unsigned shift : {0U, 8U, 16U}) {
        const auto left_channel =
            static_cast<int>((left >> shift) & 0xffU);
        const auto right_channel =
            static_cast<int>((right >> shift) & 0xffU);
        total += static_cast<std::uint64_t>(
            std::abs(left_channel - right_channel));
    }
    return total;
}

std::uint64_t spatial_detail(
    const std::vector<std::uint32_t>& pixels,
    std::uint32_t width,
    std::uint32_t height) noexcept {
    if (pixels.size() != static_cast<std::size_t>(width) * height) {
        return 0U;
    }
    std::uint64_t total = 0U;
    for (std::uint32_t y = 0U; y < height; ++y) {
        for (std::uint32_t x = 0U; x < width; ++x) {
            const auto index = static_cast<std::size_t>(y) * width + x;
            if (x + 1U < width) {
                total += channel_distance(pixels[index], pixels[index + 1U]);
            }
            if (y + 1U < height) {
                total += channel_distance(
                    pixels[index],
                    pixels[index + width]);
            }
        }
    }
    return total;
}

std::uint32_t mean_argb(
    const std::vector<std::uint32_t>& pixels) noexcept {
    std::uint64_t alpha = 0U;
    std::uint64_t red = 0U;
    std::uint64_t green = 0U;
    std::uint64_t blue = 0U;
    for (const auto pixel : pixels) {
        alpha += (pixel >> 24U) & 0xffU;
        red += (pixel >> 16U) & 0xffU;
        green += (pixel >> 8U) & 0xffU;
        blue += pixel & 0xffU;
    }
    const auto count = static_cast<std::uint64_t>(pixels.size());
    return (static_cast<std::uint32_t>(alpha / count) << 24U) |
           (static_cast<std::uint32_t>(red / count) << 16U) |
           (static_cast<std::uint32_t>(green / count) << 8U) |
           static_cast<std::uint32_t>(blue / count);
}

bool complete(const AlbumArtBackdropImagePreparation& value) noexcept {
    return value.bitmap && value.working_owner &&
           value.working_owner->valid();
}

void test_independent_capture(TestContext& context) {
    constexpr std::uint32_t width = 64U;
    constexpr std::uint32_t height = 48U;
    const auto expected = make_pattern_pixels(width, height);
    auto original = make_bitmap(width, height, expected);
    if (!context.expect(
            original != nullptr,
            "independent-capture source bitmap is available")) {
        return;
    }

    const auto captured =
        samuel::fb2kui::capture_album_art_backdrop_pixels(original.get());
    if (!context.expect(
            captured && captured->valid(),
            "capture creates a valid independent owner")) {
        return;
    }
    context.expect(
        captured->pargb == expected,
        "capture preserves every source pixel");

    std::vector<std::uint32_t> mutation(expected.size(), 0xff12e45aU);
    context.expect(
        write_bitmap_pixels(*original, mutation),
        "original bitmap can be mutated after capture");
    original.reset();
    mutation.clear();

    const auto prepared =
        samuel::fb2kui::prepare_album_art_backdrop_pixels(captured, 0);
    if (!context.expect(
            complete(prepared),
            "captured owner remains preparable after source destruction")) {
        return;
    }
    context.expect(
        read_bitmap_pixels(prepared.bitmap.get()) == expected,
        "prepared pixels are independent of later source mutation/destruction");
}

void test_blur_spatial_behavior(TestContext& context) {
    constexpr std::uint32_t width = 256U;
    constexpr std::uint32_t height = 192U;
    const auto source_pixels = make_pattern_pixels(width, height);
    const auto source_bitmap = make_bitmap(width, height, source_pixels);
    if (!context.expect(
            source_bitmap != nullptr,
            "blur source bitmap is available")) {
        return;
    }
    const auto owner =
        samuel::fb2kui::capture_album_art_backdrop_pixels(source_bitmap.get());
    if (!context.expect(
            owner && owner->valid(),
            "blur source capture is valid")) {
        return;
    }

    const auto blur0 =
        samuel::fb2kui::prepare_album_art_backdrop_pixels(owner, 0);
    const auto blur1 =
        samuel::fb2kui::prepare_album_art_backdrop_pixels(owner, 1);
    const auto blur40 =
        samuel::fb2kui::prepare_album_art_backdrop_pixels(owner, 40);
    const auto blur99 =
        samuel::fb2kui::prepare_album_art_backdrop_pixels(owner, 99);
    if (!context.expect(
            complete(blur0) && complete(blur1) && complete(blur40) &&
                complete(blur99),
            "blur 0/1/40/99 all produce coherent preparations")) {
        return;
    }

    const auto pixels0 = read_bitmap_pixels(blur0.bitmap.get());
    const auto pixels1 = read_bitmap_pixels(blur1.bitmap.get());
    const auto pixels40 = read_bitmap_pixels(blur40.bitmap.get());
    const auto pixels99 = read_bitmap_pixels(blur99.bitmap.get());
    context.expect(
        pixels0 == source_pixels,
        "blur 0 is an exact unmodified presentation");
    context.expect(
        pixels1 != pixels0,
        "blur 1 applies a visible spatial transform");
    context.expect(
        pixels40 != pixels1,
        "blur 40 remains distinct from blur 1");
    context.expect(
        pixels99 != pixels40,
        "blur 99 remains distinct from blur 40");
    context.expect(
        !pixels99.empty() &&
            !std::all_of(
                pixels99.begin(),
                pixels99.end(),
                [&](std::uint32_t pixel) {
                    return pixel == pixels99.front();
                }),
        "blur 99 retains spatial information below the 100% endpoint");

    const auto detail0 = spatial_detail(pixels0, width, height);
    const auto detail1 = spatial_detail(pixels1, width, height);
    const auto detail40 = spatial_detail(pixels40, width, height);
    const auto detail99 = spatial_detail(pixels99, width, height);
    std::cout << "blur_spatial_detail blur0=" << detail0
              << " blur1=" << detail1
              << " blur40=" << detail40
              << " blur99=" << detail99 << '\n';
    context.expect(
        detail0 > detail1 && detail1 > detail40 && detail40 > detail99 &&
            detail99 > 0U,
        "blur 0/1/40/99 progressively reduce spatial detail");

    const auto blur100 =
        samuel::fb2kui::prepare_album_art_backdrop_pixels(owner, 100);
    if (!context.expect(
            complete(blur100),
            "blur 100 produces a coherent preparation")) {
        return;
    }
    const auto pixels100 = read_bitmap_pixels(blur100.bitmap.get());
    const auto expected_mean = mean_argb(source_pixels);
    context.expect(
        pixels100.size() == source_pixels.size(),
        "blur 100 preserves working dimensions");
    context.expect(
        !pixels100.empty() &&
            std::all_of(
                pixels100.begin(),
                pixels100.end(),
                [&](std::uint32_t pixel) {
                    return pixel == expected_mean;
                }),
        "blur 100 is exactly uniform at the source mean color");
}

void test_invalid_boundaries(TestContext& context) {
    context.expect(
        !samuel::fb2kui::capture_album_art_backdrop_pixels(nullptr),
        "null bitmap capture fails closed");

    Gdiplus::Bitmap empty_bitmap(0, 0, PixelFormat32bppPARGB);
    context.expect(
        !samuel::fb2kui::capture_album_art_backdrop_pixels(&empty_bitmap),
        "empty bitmap capture fails closed");

    Gdiplus::Bitmap oversized_bitmap(
        static_cast<INT>(
            backdrop_policy::maximum_decoded_capture_edge + 1U),
        1,
        PixelFormat32bppPARGB);
    context.expect(
        !samuel::fb2kui::capture_album_art_backdrop_pixels(
            &oversized_bitmap),
        "bitmap beyond the decoded edge boundary fails closed");

    AlbumArtBackdropPixels empty_pixels;
    context.expect(
        !empty_pixels.valid(),
        "empty decoded owner is invalid");
    auto mismatched_pixels = std::make_shared<AlbumArtBackdropPixels>();
    mismatched_pixels->width = 2U;
    mismatched_pixels->height = 2U;
    mismatched_pixels->pargb.resize(3U);
    context.expect(
        !mismatched_pixels->valid(),
        "decoded owner with mismatched storage is invalid");
    const AlbumArtBackdropPixelOwner mismatched_owner = mismatched_pixels;
    const auto mismatched_preparation =
        samuel::fb2kui::prepare_album_art_backdrop_pixels(
            mismatched_owner,
            40);
    context.expect(
        !mismatched_preparation.bitmap &&
            !mismatched_preparation.working_owner,
        "invalid decoded owner cannot be prepared");

    auto oversized_pixels = std::make_shared<AlbumArtBackdropPixels>();
    oversized_pixels->width =
        backdrop_policy::maximum_decoded_capture_edge + 1U;
    oversized_pixels->height = 1U;
    oversized_pixels->pargb.resize(oversized_pixels->width);
    context.expect(
        !oversized_pixels->valid(),
        "decoded owner beyond the edge boundary is invalid");

    const auto null_pixels =
        samuel::fb2kui::prepare_album_art_backdrop_pixels({}, 40);
    context.expect(
        !null_pixels.bitmap && !null_pixels.working_owner,
        "null decoded owner fails closed");

    const std::uint8_t marker = 0U;
    const auto null_encoded =
        samuel::fb2kui::prepare_album_art_backdrop_encoded(nullptr, 1U, 40);
    const auto empty_encoded =
        samuel::fb2kui::prepare_album_art_backdrop_encoded(&marker, 0U, 40);
    const auto oversized_encoded =
        samuel::fb2kui::prepare_album_art_backdrop_encoded(
            &marker,
            backdrop_policy::maximum_encoded_bytes + 1U,
            40);
    context.expect(
        !null_encoded.bitmap && !null_encoded.working_owner,
        "null encoded bytes fail closed");
    context.expect(
        !empty_encoded.bitmap && !empty_encoded.working_owner,
        "empty encoded bytes fail closed");
    context.expect(
        !oversized_encoded.bitmap && !oversized_encoded.working_owner,
        "oversized encoded bytes fail before decoding");

    std::array<std::uint8_t, 64U> unsupported{};
    for (std::size_t index = 0U; index < unsupported.size(); ++index) {
        unsupported[index] = static_cast<std::uint8_t>(
            (index * 73U + 19U) & 0xffU);
    }
    const auto unsupported_encoded =
        samuel::fb2kui::prepare_album_art_backdrop_encoded(
            unsupported.data(),
            unsupported.size(),
            40);
    context.expect(
        !unsupported_encoded.bitmap &&
            !unsupported_encoded.working_owner,
        "unsupported encoded bytes fail cleanly without a partial result");
}

void test_working_owner_compaction(TestContext& context) {
    constexpr std::uint32_t source_dimension = 2048U;
    auto source_pixels =
        make_pattern_pixels(source_dimension, source_dimension);
    auto source_bitmap =
        make_bitmap(source_dimension, source_dimension, source_pixels);
    source_pixels.clear();
    source_pixels.shrink_to_fit();
    if (!context.expect(
            source_bitmap != nullptr,
            "maximum decoded source bitmap is available for compaction")) {
        return;
    }
    auto source_owner =
        samuel::fb2kui::capture_album_art_backdrop_pixels(
            source_bitmap.get());
    source_bitmap.reset();
    if (!context.expect(
            source_owner && source_owner->valid() &&
                source_owner->width == source_dimension &&
                source_owner->height == source_dimension,
            "maximum decoded capture remains within the admitted boundary")) {
        return;
    }

    auto compacted =
        samuel::fb2kui::prepare_album_art_backdrop_pixels(source_owner, 0);
    source_owner.reset();
    if (!context.expect(
            complete(compacted),
            "oversized decoded owner prepares through a bounded working copy")) {
        return;
    }
    context.expect(
        compacted.bitmap->GetWidth() == backdrop_policy::working_dimension &&
            compacted.bitmap->GetHeight() ==
                backdrop_policy::working_dimension,
        "square 2048 source compacts to the exact 768 working dimensions");
    context.expect(
        compacted.working_owner->width <=
                backdrop_policy::working_dimension &&
            compacted.working_owner->height <=
                backdrop_policy::working_dimension &&
            compacted.working_owner->pargb.size() <=
                backdrop_policy::working_pixels,
        "retained working owner never exceeds the 768 working budget");

    const auto retained_owner = compacted.working_owner;
    const auto reparsed =
        samuel::fb2kui::prepare_album_art_backdrop_pixels(
            retained_owner,
            99);
    context.expect(
        complete(reparsed),
        "compacted owner can drive a later blur-only preparation");
    context.expect(
        reparsed.working_owner.get() == retained_owner.get(),
        "blur-only reprepare retains the compact owner without recapture");
}

double percentile(
    const std::vector<double>& sorted_samples,
    double fraction) {
    const auto rank = static_cast<std::size_t>(std::ceil(
        fraction * static_cast<double>(sorted_samples.size())));
    const auto index = std::max<std::size_t>(1U, rank) - 1U;
    return sorted_samples[std::min(index, sorted_samples.size() - 1U)];
}

void test_capture_performance(TestContext& context) {
    constexpr std::uint32_t dimension = 2048U;
    constexpr std::size_t warmup_count = 5U;
    constexpr std::size_t sample_count = 41U;
    constexpr double p95_budget_ms = 1000.0 / 120.0;

    auto source_pixels = make_pattern_pixels(dimension, dimension);
    const auto source_bitmap =
        make_bitmap(dimension, dimension, source_pixels);
    source_pixels.clear();
    source_pixels.shrink_to_fit();
    if (!context.expect(
            source_bitmap != nullptr,
            "maximum decoded source bitmap is available for telemetry")) {
        return;
    }

    std::uint32_t checksum = 0U;
    for (std::size_t index = 0U; index < warmup_count; ++index) {
        const auto owner =
            samuel::fb2kui::capture_album_art_backdrop_pixels(
                source_bitmap.get());
        if (!context.expect(
                owner && owner->valid(),
                "maximum-size capture warmup remains coherent")) {
            return;
        }
        checksum ^= owner->pargb[index % owner->pargb.size()];
    }

    std::vector<double> elapsed_ms;
    elapsed_ms.reserve(sample_count);
    for (std::size_t index = 0U; index < sample_count; ++index) {
        const auto started = std::chrono::steady_clock::now();
        const auto owner =
            samuel::fb2kui::capture_album_art_backdrop_pixels(
                source_bitmap.get());
        const auto finished = std::chrono::steady_clock::now();
        if (!context.expect(
                owner && owner->valid() && owner->width == dimension &&
                    owner->height == dimension,
                "measured maximum-size capture remains coherent")) {
            return;
        }
        checksum ^= owner->pargb[
            (index * 65537U) % owner->pargb.size()];
        elapsed_ms.push_back(
            std::chrono::duration<double, std::milli>(finished - started)
                .count());
    }
    std::sort(elapsed_ms.begin(), elapsed_ms.end());
    const auto p50_ms = percentile(elapsed_ms, 0.50);
    const auto p95_ms = percentile(elapsed_ms, 0.95);
    const auto maximum_ms = elapsed_ms.back();
    std::cout << std::fixed << std::setprecision(3)
              << "perf_profile=album-art-backdrop-capture"
              << " source=2048x2048"
              << " samples=" << sample_count
              << " p50_ms=" << p50_ms
              << " p95_ms=" << p95_ms
              << " max_ms=" << maximum_ms
              << " p95_budget_hz=120"
              << " p95_budget_ms=" << p95_budget_ms
              << " checksum=" << checksum << '\n';
    context.expect(
        p95_ms <= p95_budget_ms,
        "2048x2048 capture p95 stays inside the hard 120 Hz frame budget");
}

} // namespace

int main() {
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token = 0U;
    if (Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok) {
        std::cerr << "FAIL: GDI+ initialization failed\n";
        return 1;
    }

    int result = 1;
    {
        TestContext context;
        try {
            test_independent_capture(context);
            test_blur_spatial_behavior(context);
            test_invalid_boundaries(context);
            test_working_owner_compaction(context);
            test_capture_performance(context);
        } catch (const std::exception& error) {
            context.expect(
                false,
                std::string("unexpected exception: ") + error.what());
        } catch (...) {
            context.expect(false, "unexpected non-standard exception");
        }
        std::cout << "checks=" << context.checks()
                  << " failures=" << context.failures() << '\n';
        result = context.failures() == 0U ? 0 : 1;
    }
    Gdiplus::GdiplusShutdown(token);
    return result;
}
