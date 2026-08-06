// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#include "pch.h"
#include "background_media.h"
#include "../shared/media_file_io.h"
#include "../shared/runtime_safety.h"

#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <propvarutil.h>
#include <wincodec.h>
#include <wincodecsdk.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <deque>
#include <limits>
#include <mutex>
#include <new>
#include <thread>

namespace samuel::library_visualizer {

#if defined(SAMUEL_MEDIA_FIXTURE_TEST)
void observe_video_fixture_sample(
    LONGLONG timestamp,
    const BYTE* bytes,
    std::size_t byte_count);
bool consume_video_fixture_retirement_wake_failure() noexcept;
void observe_video_fixture_state_retirement(
    std::uint64_t state_id,
    DWORD thread_id) noexcept;
#endif

namespace {

using Microsoft::WRL::ComPtr;

constexpr DWORD k_all_streams =
    static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS);
constexpr DWORD k_video_stream =
    static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM);
// Large enough to inspect a bounded set of ISO-BMFF compatible brands while
// remaining a tiny, fixed read regardless of the source-file size.
constexpr std::size_t k_signature_probe_bytes = 512U;
constexpr std::size_t k_max_live_video_sessions = 2U;
constexpr std::size_t k_max_pending_video_sessions = 8U;
constexpr std::size_t k_video_frame_pool_slots = 3U;
constexpr DWORD k_state_retirement_poll_ms = 500U;
constexpr auto k_pending_video_admission_timeout =
    std::chrono::seconds(5);
constexpr auto k_video_open_timeout = std::chrono::seconds(5);
constexpr auto k_video_sample_timeout = std::chrono::seconds(5);
constexpr auto k_video_cancel_grace = std::chrono::milliseconds(250);

std::atomic<UINT_PTR> g_next_notification_token{1};
#if defined(SAMUEL_MEDIA_FIXTURE_TEST)
std::atomic<bool> g_fail_next_frame_pool_resize{false};
std::atomic<std::uint64_t>
    g_next_fixture_retirement_state_id{1U};
#endif

bool pin_current_module_for_process() noexcept {
    static std::once_flag once;
    static bool pinned = false;
    std::call_once(once, [] {
        HMODULE module = nullptr;
        pinned = GetModuleHandleExW(
                     GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                         GET_MODULE_HANDLE_EX_FLAG_PIN,
                     reinterpret_cast<LPCWSTR>(
                         &g_next_notification_token),
                     &module) != FALSE;
    });
    return pinned;
}

UINT_PTR next_notification_token() noexcept {
    UINT_PTR token = g_next_notification_token.fetch_add(1);
    if (token == 0) {
        token = g_next_notification_token.fetch_add(1);
    }
    return token;
}

bool valid_background_dimensions(UINT width, UINT height) noexcept {
    std::size_t bytes = 0;
    return safety::checked_media_frame_bytes(width, height, bytes);
}

std::wstring media_foundation_url_from_path(
    const std::wstring& path) {
    if (!safety::valid_media_path(path)) {
        return {};
    }
    const std::size_t requested =
        std::min<std::size_t>(
            safety::k_max_media_path_characters,
            path.size() * 3U + 32U);
    std::vector<wchar_t> buffer(
        std::max<std::size_t>(requested, path.size() + 2U),
        L'\0');
    DWORD characters = static_cast<DWORD>(buffer.size());
    const HRESULT status = UrlCreateFromPathW(
        path.c_str(), buffer.data(), &characters, 0);
    if (SUCCEEDED(status) && buffer.front() != L'\0') {
        return std::wstring(buffer.data());
    }
    // Media Foundation accepts a local path on supported Windows builds. The
    // wide path remains a correct fallback if URL canonicalization declines a
    // syntactically valid long/device path.
    return path;
}

bool probe_wic_capability(std::vector<BYTE>& bytes) noexcept {
    if (bytes.empty() || bytes.size() > static_cast<std::size_t>(UINT_MAX)) {
        return false;
    }
    const HRESULT apartment =
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool uninitialize = SUCCEEDED(apartment);
    if (FAILED(apartment) && apartment != RPC_E_CHANGED_MODE) {
        return false;
    }

    bool supported = false;
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    if (SUCCEEDED(CoCreateInstance(
            CLSID_WICImagingFactory2,
            nullptr,
            CLSCTX_INPROC_SERVER,
            IID_PPV_ARGS(&factory))) ||
        SUCCEEDED(CoCreateInstance(
            CLSID_WICImagingFactory,
            nullptr,
            CLSCTX_INPROC_SERVER,
            IID_PPV_ARGS(&factory)))) {
        UINT frame_count = 0U;
        UINT width = 0U;
        UINT height = 0U;
        supported =
            SUCCEEDED(factory->CreateStream(&stream)) &&
            SUCCEEDED(stream->InitializeFromMemory(
                bytes.data(),
                static_cast<DWORD>(bytes.size()))) &&
            SUCCEEDED(factory->CreateDecoderFromStream(
                stream.Get(),
                nullptr,
                WICDecodeMetadataCacheOnDemand,
                &decoder)) &&
            SUCCEEDED(decoder->GetFrameCount(&frame_count)) &&
            frame_count > 0U &&
            SUCCEEDED(decoder->GetFrame(0U, &frame)) &&
            SUCCEEDED(frame->GetSize(&width, &height)) &&
            valid_background_dimensions(width, height);
    }
    frame.Reset();
    stream.Reset();
    decoder.Reset();
    factory.Reset();
    if (uninitialize) {
        CoUninitialize();
    }
    return supported;
}

void draw_aspect_fill(
    Gdiplus::Graphics& graphics,
    Gdiplus::Image& image,
    const Gdiplus::RectF& bounds) {
    const float width = static_cast<float>(image.GetWidth());
    const float height = static_cast<float>(image.GetHeight());
    if (!std::isfinite(width) || !std::isfinite(height) ||
        !std::isfinite(bounds.X) || !std::isfinite(bounds.Y) ||
        !std::isfinite(bounds.Width) || !std::isfinite(bounds.Height) ||
        width <= 0.0f || height <= 0.0f ||
        bounds.Width <= 0.0f || bounds.Height <= 0.0f) {
        return;
    }
    const float scale =
        std::max(bounds.Width / width, bounds.Height / height);
    const float crop_width = bounds.Width / scale;
    const float crop_height = bounds.Height / scale;
    const float crop_x = (width - crop_width) * 0.5f;
    const float crop_y = (height - crop_height) * 0.5f;
    graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
    graphics.DrawImage(
        &image,
        bounds,
        crop_x,
        crop_y,
        crop_width,
        crop_height,
        Gdiplus::UnitPixel);
}

bool refresh_video_reader_format(
    IMFSourceReader* reader,
    UINT& width,
    UINT& height,
    LONG& fallback_stride,
    LONGLONG& frame_duration) {
    if (!reader) {
        return false;
    }
    ComPtr<IMFMediaType> actual;
    if (FAILED(reader->GetCurrentMediaType(
            k_video_stream, &actual)) ||
        FAILED(MFGetAttributeSize(
            actual.Get(), MF_MT_FRAME_SIZE, &width, &height)) ||
        !valid_background_dimensions(width, height)) {
        return false;
    }

    UINT32 encoded_stride = 0;
    if (SUCCEEDED(actual->GetUINT32(
            MF_MT_DEFAULT_STRIDE, &encoded_stride))) {
        fallback_stride = static_cast<LONG>(encoded_stride);
    } else {
        fallback_stride = static_cast<LONG>(width * 4U);
    }
    UINT32 frame_rate_numerator = 0;
    UINT32 frame_rate_denominator = 0;
    if (SUCCEEDED(MFGetAttributeRatio(
            actual.Get(),
            MF_MT_FRAME_RATE,
            &frame_rate_numerator,
            &frame_rate_denominator)) &&
        frame_rate_numerator > 0 && frame_rate_denominator > 0) {
        frame_duration = safety::normalize_frame_duration_hns(
            static_cast<LONGLONG>(
                10000000.0 *
                static_cast<double>(frame_rate_denominator) /
                static_cast<double>(frame_rate_numerator)));
    } else {
        frame_duration = safety::normalize_frame_duration_hns(333333);
    }
    return true;
}

bool configure_video_reader(
    IMFSourceReader* reader,
    UINT& width,
    UINT& height,
    LONG& fallback_stride,
    LONGLONG& frame_duration) {
    if (!reader) {
        return false;
    }
    if (FAILED(reader->SetStreamSelection(
            k_all_streams, FALSE)) ||
        FAILED(reader->SetStreamSelection(
            k_video_stream, TRUE))) {
        return false;
    }

    ComPtr<IMFMediaType> requested;
    if (FAILED(MFCreateMediaType(&requested)) ||
        FAILED(requested->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video)) ||
        FAILED(requested->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32)) ||
        FAILED(reader->SetCurrentMediaType(
            k_video_stream,
            nullptr,
            requested.Get()))) {
        return false;
    }

    return refresh_video_reader_format(
        reader,
        width,
        height,
        fallback_stride,
        frame_duration);
}

bool copy_video_frame(
    IMFSample* sample,
    UINT width,
    UINT height,
    LONG fallback_stride,
    std::vector<BYTE>& output) {
    if (!sample || !valid_background_dimensions(width, height)) {
        return false;
    }
    std::size_t output_bytes = 0;
    if (!safety::checked_media_frame_bytes(
            width, height, output_bytes)) {
        return false;
    }
    const size_t row_bytes = static_cast<size_t>(width) * 4U;
    output.resize(output_bytes);

    ComPtr<IMFMediaBuffer> buffer;
    if (FAILED(sample->ConvertToContiguousBuffer(&buffer))) {
        return false;
    }

    ComPtr<IMF2DBuffer> buffer_2d;
    if (SUCCEEDED(buffer.As(&buffer_2d))) {
        BYTE* scanline = nullptr;
        LONG stride = 0;
        if (FAILED(buffer_2d->Lock2D(&scanline, &stride)) || !scanline) {
            return false;
        }
        const uint64_t absolute_stride =
            stride < 0
                ? static_cast<uint64_t>(-static_cast<int64_t>(stride))
                : static_cast<uint64_t>(stride);
        if (absolute_stride < row_bytes) {
            buffer_2d->Unlock2D();
            return false;
        }
        for (UINT y = 0; y < height; ++y) {
            std::memcpy(
                output.data() + static_cast<size_t>(y) * row_bytes,
                scanline + static_cast<ptrdiff_t>(y) * stride,
                row_bytes);
        }
        buffer_2d->Unlock2D();
        return true;
    }

    BYTE* data = nullptr;
    DWORD maximum = 0;
    DWORD current = 0;
    if (FAILED(buffer->Lock(&data, &maximum, &current)) || !data) {
        return false;
    }
    const LONG stride = fallback_stride != 0
                            ? fallback_stride
                            : static_cast<LONG>(row_bytes);
    const size_t absolute_stride =
        static_cast<size_t>(
            stride < 0
                ? -static_cast<int64_t>(stride)
                : static_cast<int64_t>(stride));
    if (absolute_stride < row_bytes ||
        static_cast<size_t>(height - 1) >
            (SIZE_MAX - row_bytes) / absolute_stride) {
        buffer->Unlock();
        return false;
    }
    const size_t required =
        absolute_stride * static_cast<size_t>(height - 1) + row_bytes;
    if (current < required) {
        buffer->Unlock();
        return false;
    }
    const BYTE* first_row =
        stride < 0 ? data + absolute_stride * (height - 1) : data;
    for (UINT y = 0; y < height; ++y) {
        std::memcpy(
            output.data() + static_cast<size_t>(y) * row_bytes,
            first_row + static_cast<ptrdiff_t>(y) * stride,
            row_bytes);
    }
    buffer->Unlock();
    return true;
}

bool decode_wic_first_frame(
    const void* bytes,
    std::size_t byte_count,
    std::unique_ptr<Gdiplus::Bitmap>& output) noexcept {
    output.reset();
    if (!bytes ||
        !safety::valid_image_source_bytes(byte_count) ||
        byte_count > std::numeric_limits<DWORD>::max()) {
        return false;
    }
    const HRESULT apartment_status =
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool uninitialize = SUCCEEDED(apartment_status);
    if (FAILED(apartment_status) &&
        apartment_status != RPC_E_CHANGED_MODE) {
        return false;
    }
    struct ApartmentCleanup {
        bool active;
        ~ApartmentCleanup() {
            if (active) {
                CoUninitialize();
            }
        }
    } cleanup{uninitialize};

    try {
        ComPtr<IWICImagingFactory> factory;
        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapDecoder> decoder;
        ComPtr<IWICBitmapFrameDecode> frame;
        ComPtr<IWICBitmapScaler> scaler;
        ComPtr<IWICFormatConverter> converter;
        if (FAILED(CoCreateInstance(
                CLSID_WICImagingFactory,
                nullptr,
                CLSCTX_INPROC_SERVER,
                IID_PPV_ARGS(&factory))) ||
            FAILED(factory->CreateStream(&stream)) ||
            FAILED(stream->InitializeFromMemory(
                const_cast<BYTE*>(
                    static_cast<const BYTE*>(bytes)),
                static_cast<DWORD>(byte_count))) ||
            FAILED(factory->CreateDecoderFromStream(
                stream.Get(),
                nullptr,
                WICDecodeMetadataCacheOnLoad,
                &decoder)) ||
            FAILED(decoder->GetFrame(0, &frame))) {
            return false;
        }

        UINT source_width = 0;
        UINT source_height = 0;
        if (FAILED(frame->GetSize(
                &source_width, &source_height))) {
            return false;
        }
        const auto target = safety::bounded_media_bitmap_size(
            source_width, source_height);
        if (!target.valid() ||
            FAILED(factory->CreateBitmapScaler(&scaler)) ||
            FAILED(scaler->Initialize(
                frame.Get(),
                target.width,
                target.height,
                WICBitmapInterpolationModeFant)) ||
            FAILED(factory->CreateFormatConverter(&converter)) ||
            FAILED(converter->Initialize(
                scaler.Get(),
                GUID_WICPixelFormat32bppPBGRA,
                WICBitmapDitherTypeNone,
                nullptr,
                0.0,
                WICBitmapPaletteTypeCustom))) {
            return false;
        }

        std::size_t pixel_bytes = 0;
        if (!safety::checked_media_frame_bytes(
                target.width, target.height, pixel_bytes) ||
            pixel_bytes > std::numeric_limits<UINT>::max()) {
            return false;
        }
        const UINT stride = target.width * 4U;
        std::vector<BYTE> pixels(pixel_bytes);
        if (FAILED(converter->CopyPixels(
                nullptr,
                stride,
                static_cast<UINT>(pixels.size()),
                pixels.data()))) {
            return false;
        }

        auto decoded = std::make_unique<Gdiplus::Bitmap>(
            target.width,
            target.height,
            PixelFormat32bppPARGB);
        if (!decoded ||
            decoded->GetLastStatus() != Gdiplus::Ok) {
            return false;
        }
        Gdiplus::BitmapData locked{};
        Gdiplus::Rect rectangle(
            0,
            0,
            static_cast<INT>(target.width),
            static_cast<INT>(target.height));
        if (decoded->LockBits(
                &rectangle,
                Gdiplus::ImageLockModeWrite,
                PixelFormat32bppPARGB,
                &locked) != Gdiplus::Ok ||
            !locked.Scan0) {
            return false;
        }
        const std::size_t row_bytes =
            static_cast<std::size_t>(stride);
        const std::size_t destination_stride =
            static_cast<std::size_t>(
                locked.Stride < 0 ? -locked.Stride : locked.Stride);
        if (destination_stride < row_bytes) {
            decoded->UnlockBits(&locked);
            return false;
        }
        auto* destination =
            static_cast<BYTE*>(locked.Scan0);
        for (UINT y = 0; y < target.height; ++y) {
            BYTE* row =
                locked.Stride >= 0
                    ? destination +
                          static_cast<std::size_t>(y) *
                              destination_stride
                    : destination +
                          static_cast<std::size_t>(
                              target.height - 1U - y) *
                              destination_stride;
            std::memcpy(
                row,
                pixels.data() +
                    static_cast<std::size_t>(y) * row_bytes,
                row_bytes);
        }
        decoded->UnlockBits(&locked);
        output = std::move(decoded);
        return output &&
               output->GetLastStatus() == Gdiplus::Ok;
    } catch (...) {
        output.reset();
        return false;
    }
}

std::uint64_t unsigned_metadata_value(
    const PROPVARIANT& value) noexcept {
    switch (value.vt) {
    case VT_UI1:
        return value.bVal;
    case VT_UI2:
        return value.uiVal;
    case VT_UI4:
        return value.ulVal;
    case VT_UI8:
        return value.uhVal.QuadPart;
    case VT_I1:
        return value.cVal > 0
                   ? static_cast<std::uint64_t>(value.cVal)
                   : 0U;
    case VT_I2:
        return value.iVal > 0
                   ? static_cast<std::uint64_t>(value.iVal)
                   : 0U;
    case VT_I4:
        return value.lVal > 0
                   ? static_cast<std::uint64_t>(value.lVal)
                   : 0U;
    case VT_I8:
        return value.hVal.QuadPart > 0
                   ? static_cast<std::uint64_t>(
                         value.hVal.QuadPart)
                   : 0U;
    default:
        return 0U;
    }
}

UINT wic_frame_delay_ms(
    IWICBitmapFrameDecode* frame) noexcept {
    constexpr UINT fallback_delay_ms = 100U;
    if (!frame) {
        return fallback_delay_ms;
    }
    ComPtr<IWICMetadataBlockReader> blocks;
    if (FAILED(frame->QueryInterface(IID_PPV_ARGS(&blocks)))) {
        return fallback_delay_ms;
    }
    UINT block_count = 0U;
    if (FAILED(blocks->GetCount(&block_count)) ||
        block_count > 64U) {
        return fallback_delay_ms;
    }
    for (UINT block_index = 0U;
         block_index < block_count;
         ++block_index) {
        ComPtr<IWICMetadataReader> metadata;
        if (FAILED(blocks->GetReaderByIndex(
                block_index, &metadata))) {
            continue;
        }
        GUID format{};
        if (FAILED(metadata->GetMetadataFormat(&format)) ||
            !IsEqualGUID(format, GUID_MetadataFormatWebpANMF)) {
            continue;
        }
        UINT item_count = 0U;
        if (FAILED(metadata->GetCount(&item_count)) ||
            item_count > 64U) {
            continue;
        }
        for (UINT item_index = 0U;
             item_index < item_count;
             ++item_index) {
            PROPVARIANT schema{};
            PROPVARIANT id{};
            PROPVARIANT value{};
            PropVariantInit(&schema);
            PropVariantInit(&id);
            PropVariantInit(&value);
            const HRESULT status = metadata->GetValueByIndex(
                item_index, &schema, &id, &value);
            const bool is_duration =
                SUCCEEDED(status) &&
                id.vt == VT_LPWSTR &&
                id.pwszVal != nullptr &&
                _wcsicmp(id.pwszVal, L"FrameDuration") == 0;
            const std::uint64_t milliseconds =
                is_duration
                    ? unsigned_metadata_value(value)
                    : 0U;
            PropVariantClear(&schema);
            PropVariantClear(&id);
            PropVariantClear(&value);
            if (milliseconds > 0U) {
                return safety::normalize_animation_delay_ms(
                    milliseconds);
            }
        }
    }
    return fallback_delay_ms;
}

bool decode_wic_frame(
    IWICImagingFactory* factory,
    IWICBitmapFrameDecode* frame,
    const safety::SurfaceSize& target,
    std::unique_ptr<Gdiplus::Bitmap>& output) {
    output.reset();
    if (!factory || !frame || !target.valid()) {
        return false;
    }
    ComPtr<IWICBitmapScaler> scaler;
    ComPtr<IWICFormatConverter> converter;
    if (FAILED(factory->CreateBitmapScaler(&scaler)) ||
        FAILED(scaler->Initialize(
            frame,
            target.width,
            target.height,
            WICBitmapInterpolationModeFant)) ||
        FAILED(factory->CreateFormatConverter(&converter)) ||
        FAILED(converter->Initialize(
            scaler.Get(),
            GUID_WICPixelFormat32bppPBGRA,
            WICBitmapDitherTypeNone,
            nullptr,
            0.0,
            WICBitmapPaletteTypeCustom))) {
        return false;
    }
    std::size_t pixel_bytes = 0U;
    if (!safety::checked_media_frame_bytes(
            target.width, target.height, pixel_bytes) ||
        pixel_bytes > std::numeric_limits<UINT>::max()) {
        return false;
    }
    const UINT stride = target.width * 4U;
    std::vector<BYTE> pixels(pixel_bytes);
    if (FAILED(converter->CopyPixels(
            nullptr,
            stride,
            static_cast<UINT>(pixels.size()),
            pixels.data()))) {
        return false;
    }

    auto decoded = std::make_unique<Gdiplus::Bitmap>(
        target.width,
        target.height,
        PixelFormat32bppPARGB);
    if (!decoded ||
        decoded->GetLastStatus() != Gdiplus::Ok) {
        return false;
    }
    Gdiplus::BitmapData locked{};
    Gdiplus::Rect rectangle(
        0,
        0,
        static_cast<INT>(target.width),
        static_cast<INT>(target.height));
    if (decoded->LockBits(
            &rectangle,
            Gdiplus::ImageLockModeWrite,
            PixelFormat32bppPARGB,
            &locked) != Gdiplus::Ok ||
        !locked.Scan0) {
        return false;
    }
    const std::size_t row_bytes =
        static_cast<std::size_t>(stride);
    const std::size_t destination_stride =
        static_cast<std::size_t>(
            locked.Stride < 0 ? -locked.Stride : locked.Stride);
    if (destination_stride < row_bytes) {
        decoded->UnlockBits(&locked);
        return false;
    }
    auto* destination = static_cast<BYTE*>(locked.Scan0);
    for (UINT y = 0U; y < target.height; ++y) {
        BYTE* row =
            locked.Stride >= 0
                ? destination +
                      static_cast<std::size_t>(y) *
                          destination_stride
                : destination +
                      static_cast<std::size_t>(
                          target.height - 1U - y) *
                          destination_stride;
        std::memcpy(
            row,
            pixels.data() +
                static_cast<std::size_t>(y) * row_bytes,
            row_bytes);
    }
    decoded->UnlockBits(&locked);
    output = std::move(decoded);
    return output &&
           output->GetLastStatus() == Gdiplus::Ok;
}

enum class ApngDecodeStatus {
    not_apng,
    decoded,
    invalid,
};

struct ApngFrameSource {
    UINT width = 0U;
    UINT height = 0U;
    UINT x = 0U;
    UINT y = 0U;
    UINT delay_ms = 100U;
    BYTE dispose = 0U;
    BYTE blend = 0U;
    bool uses_default_image = false;
    std::vector<BYTE> compressed;
};

std::uint32_t read_big_endian_u32(const BYTE* bytes) noexcept {
    return
        (static_cast<std::uint32_t>(bytes[0]) << 24U) |
        (static_cast<std::uint32_t>(bytes[1]) << 16U) |
        (static_cast<std::uint32_t>(bytes[2]) << 8U) |
        static_cast<std::uint32_t>(bytes[3]);
}

std::uint16_t read_big_endian_u16(const BYTE* bytes) noexcept {
    return static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(bytes[0]) << 8U) |
        static_cast<std::uint16_t>(bytes[1]));
}

void append_big_endian_u32(
    std::vector<BYTE>& output,
    std::uint32_t value) {
    output.push_back(static_cast<BYTE>(value >> 24U));
    output.push_back(static_cast<BYTE>(value >> 16U));
    output.push_back(static_cast<BYTE>(value >> 8U));
    output.push_back(static_cast<BYTE>(value));
}

std::uint32_t png_crc32(
    const BYTE* bytes,
    std::size_t byte_count) noexcept {
    std::uint32_t crc = 0xFFFFFFFFU;
    for (std::size_t index = 0U; index < byte_count; ++index) {
        crc ^= bytes[index];
        for (unsigned bit = 0U; bit < 8U; ++bit) {
            crc = (crc >> 1U) ^
                  ((crc & 1U) != 0U ? 0xEDB88320U : 0U);
        }
    }
    return crc ^ 0xFFFFFFFFU;
}

bool append_png_chunk(
    std::vector<BYTE>& output,
    const char (&type)[5],
    const BYTE* payload,
    std::size_t payload_size) {
    if ((!payload && payload_size != 0U) ||
        payload_size > std::numeric_limits<std::uint32_t>::max() ||
        payload_size >
            safety::k_max_image_source_bytes - 12U ||
        output.size() >
            safety::k_max_image_source_bytes -
                payload_size - 12U) {
        return false;
    }
    append_big_endian_u32(
        output, static_cast<std::uint32_t>(payload_size));
    const std::size_t crc_start = output.size();
    output.insert(
        output.end(),
        reinterpret_cast<const BYTE*>(type),
        reinterpret_cast<const BYTE*>(type) + 4U);
    if (payload_size != 0U) {
        output.insert(
            output.end(), payload, payload + payload_size);
    }
    append_big_endian_u32(
        output,
        png_crc32(
            output.data() + crc_start,
            4U + payload_size));
    return true;
}

std::unique_ptr<Gdiplus::Bitmap> clone_bitmap(
    Gdiplus::Bitmap& source) {
    if (source.GetLastStatus() != Gdiplus::Ok ||
        source.GetWidth() == 0U || source.GetHeight() == 0U) {
        return {};
    }
    auto clone = std::unique_ptr<Gdiplus::Bitmap>(
        source.Clone(
            0,
            0,
            static_cast<INT>(source.GetWidth()),
            static_cast<INT>(source.GetHeight()),
            PixelFormat32bppPARGB));
    return clone &&
                   clone->GetLastStatus() == Gdiplus::Ok
               ? std::move(clone)
               : std::unique_ptr<Gdiplus::Bitmap>{};
}

bool scaled_apng_rectangle(
    const ApngFrameSource& frame,
    UINT canvas_width,
    UINT canvas_height,
    const safety::SurfaceSize& target,
    Gdiplus::Rect& rectangle) noexcept {
    if (frame.width == 0U || frame.height == 0U ||
        canvas_width == 0U || canvas_height == 0U ||
        !target.valid()) {
        return false;
    }
    const auto scaled_floor = [](
                                  std::uint64_t value,
                                  std::uint64_t target_extent,
                                  std::uint64_t source_extent) noexcept {
        return value * target_extent / source_extent;
    };
    const auto scaled_ceil = [](
                                 std::uint64_t value,
                                 std::uint64_t target_extent,
                                 std::uint64_t source_extent) noexcept {
        return (value * target_extent + source_extent - 1U) /
               source_extent;
    };
    const std::uint64_t left =
        scaled_floor(frame.x, target.width, canvas_width);
    const std::uint64_t top =
        scaled_floor(frame.y, target.height, canvas_height);
    const std::uint64_t right =
        scaled_ceil(
            static_cast<std::uint64_t>(frame.x) + frame.width,
            target.width,
            canvas_width);
    const std::uint64_t bottom =
        scaled_ceil(
            static_cast<std::uint64_t>(frame.y) + frame.height,
            target.height,
            canvas_height);
    if (right <= left || bottom <= top ||
        right > target.width || bottom > target.height ||
        right - left >
            static_cast<std::uint64_t>(
                std::numeric_limits<INT>::max()) ||
        bottom - top >
            static_cast<std::uint64_t>(
                std::numeric_limits<INT>::max())) {
        return false;
    }
    rectangle = Gdiplus::Rect(
        static_cast<INT>(left),
        static_cast<INT>(top),
        static_cast<INT>(right - left),
        static_cast<INT>(bottom - top));
    return true;
}

bool build_standalone_png(
    const std::array<BYTE, 13U>& ihdr,
    const std::vector<BYTE>& global_chunks,
    const ApngFrameSource& frame,
    std::vector<BYTE>& output) {
    static constexpr BYTE signature[8] = {
        0x89U, 'P', 'N', 'G', 0x0DU, 0x0AU, 0x1AU, 0x0AU};
    output.clear();
    if (frame.compressed.empty() ||
        frame.width == 0U || frame.height == 0U) {
        return false;
    }
    try {
        output.reserve(
            8U + 25U + global_chunks.size() +
            12U + frame.compressed.size() + 12U);
        output.insert(
            output.end(),
            std::begin(signature),
            std::end(signature));
        auto frame_ihdr = ihdr;
        frame_ihdr[0] = static_cast<BYTE>(frame.width >> 24U);
        frame_ihdr[1] = static_cast<BYTE>(frame.width >> 16U);
        frame_ihdr[2] = static_cast<BYTE>(frame.width >> 8U);
        frame_ihdr[3] = static_cast<BYTE>(frame.width);
        frame_ihdr[4] = static_cast<BYTE>(frame.height >> 24U);
        frame_ihdr[5] = static_cast<BYTE>(frame.height >> 16U);
        frame_ihdr[6] = static_cast<BYTE>(frame.height >> 8U);
        frame_ihdr[7] = static_cast<BYTE>(frame.height);
        if (!append_png_chunk(
                output,
                "IHDR",
                frame_ihdr.data(),
                frame_ihdr.size())) {
            return false;
        }
        output.insert(
            output.end(),
            global_chunks.begin(),
            global_chunks.end());
        if (!append_png_chunk(
                output,
                "IDAT",
                frame.compressed.data(),
                frame.compressed.size()) ||
            !append_png_chunk(output, "IEND", nullptr, 0U)) {
            return false;
        }
        return safety::valid_image_source_bytes(output.size());
    } catch (...) {
        output.clear();
        return false;
    }
}

ApngDecodeStatus decode_apng_sequence(
    const void* source_bytes,
    std::size_t byte_count,
    std::vector<std::unique_ptr<Gdiplus::Bitmap>>& output_frames,
    std::vector<UINT>& output_delays) {
    static constexpr BYTE signature[8] = {
        0x89U, 'P', 'N', 'G', 0x0DU, 0x0AU, 0x1AU, 0x0AU};
    output_frames.clear();
    output_delays.clear();
    if (!source_bytes || byte_count < sizeof(signature) ||
        std::memcmp(source_bytes, signature, sizeof(signature)) != 0) {
        return ApngDecodeStatus::not_apng;
    }
    const auto* bytes = static_cast<const BYTE*>(source_bytes);
    std::array<BYTE, 13U> ihdr{};
    UINT canvas_width = 0U;
    UINT canvas_height = 0U;
    UINT declared_frames = 0U;
    bool saw_ihdr = false;
    bool saw_animation_control = false;
    bool saw_idat = false;
    bool saw_iend = false;
    bool have_sequence = false;
    std::uint32_t expected_sequence = 0U;
    std::vector<BYTE> global_chunks;
    std::vector<ApngFrameSource> sources;
    ApngFrameSource current;
    bool have_current = false;

    const auto finalize_current = [&]() -> bool {
        if (!have_current) {
            return true;
        }
        if (current.compressed.empty() ||
            sources.size() >= safety::k_max_gif_frames) {
            return false;
        }
        sources.push_back(std::move(current));
        current = {};
        have_current = false;
        return true;
    };

    try {
        std::size_t offset = sizeof(signature);
        while (offset < byte_count) {
            if (byte_count - offset < 12U) {
                return ApngDecodeStatus::invalid;
            }
            const std::uint32_t length =
                read_big_endian_u32(bytes + offset);
            if (static_cast<std::uint64_t>(length) + 12ULL >
                static_cast<std::uint64_t>(byte_count - offset)) {
                return ApngDecodeStatus::invalid;
            }
            const BYTE* type = bytes + offset + 4U;
            const BYTE* payload = type + 4U;
            const BYTE* stored_crc = payload + length;
            const std::uint32_t expected_crc =
                read_big_endian_u32(stored_crc);
            if (png_crc32(type, 4U + length) != expected_crc) {
                return ApngDecodeStatus::invalid;
            }
            const bool is_ihdr =
                std::memcmp(type, "IHDR", 4U) == 0;
            const bool is_actl =
                std::memcmp(type, "acTL", 4U) == 0;
            const bool is_fctl =
                std::memcmp(type, "fcTL", 4U) == 0;
            const bool is_idat =
                std::memcmp(type, "IDAT", 4U) == 0;
            const bool is_fdat =
                std::memcmp(type, "fdAT", 4U) == 0;
            const bool is_iend =
                std::memcmp(type, "IEND", 4U) == 0;

            if (is_ihdr) {
                if (saw_ihdr || offset != sizeof(signature) ||
                    length != ihdr.size()) {
                    return ApngDecodeStatus::invalid;
                }
                std::memcpy(ihdr.data(), payload, ihdr.size());
                canvas_width = read_big_endian_u32(payload);
                canvas_height = read_big_endian_u32(payload + 4U);
                std::size_t canvas_bytes = 0U;
                if (!safety::checked_media_frame_bytes(
                        canvas_width, canvas_height, canvas_bytes)) {
                    return ApngDecodeStatus::invalid;
                }
                saw_ihdr = true;
            } else if (is_actl) {
                if (!saw_ihdr || saw_animation_control ||
                    saw_idat || length != 8U) {
                    return ApngDecodeStatus::invalid;
                }
                declared_frames =
                    read_big_endian_u32(payload);
                if (declared_frames == 0U ||
                    declared_frames > safety::k_max_gif_frames) {
                    return ApngDecodeStatus::invalid;
                }
                saw_animation_control = true;
            } else if (is_fctl) {
                if (!saw_animation_control || length != 26U ||
                    !finalize_current()) {
                    return ApngDecodeStatus::invalid;
                }
                const std::uint32_t sequence =
                    read_big_endian_u32(payload);
                if ((have_sequence &&
                     sequence != expected_sequence) ||
                    (!have_sequence && sequence != 0U)) {
                    return ApngDecodeStatus::invalid;
                }
                have_sequence = true;
                expected_sequence = sequence + 1U;
                current.width =
                    read_big_endian_u32(payload + 4U);
                current.height =
                    read_big_endian_u32(payload + 8U);
                current.x =
                    read_big_endian_u32(payload + 12U);
                current.y =
                    read_big_endian_u32(payload + 16U);
                const std::uint16_t numerator =
                    read_big_endian_u16(payload + 20U);
                std::uint16_t denominator =
                    read_big_endian_u16(payload + 22U);
                denominator = denominator == 0U ? 100U : denominator;
                const std::uint64_t delay =
                    (static_cast<std::uint64_t>(numerator) * 1000ULL +
                     denominator / 2U) /
                    denominator;
                current.delay_ms =
                    safety::normalize_animation_delay_ms(delay);
                current.dispose = payload[24U];
                current.blend = payload[25U];
                current.uses_default_image = !saw_idat;
                if (current.width == 0U || current.height == 0U ||
                    current.x > canvas_width ||
                    current.y > canvas_height ||
                    current.width > canvas_width - current.x ||
                    current.height > canvas_height - current.y ||
                    current.dispose > 2U ||
                    current.blend > 1U) {
                    return ApngDecodeStatus::invalid;
                }
                have_current = true;
            } else if (is_idat) {
                saw_idat = true;
                if (have_current && current.uses_default_image) {
                    current.compressed.insert(
                        current.compressed.end(),
                        payload,
                        payload + length);
                }
            } else if (is_fdat) {
                if (!have_current || length < 4U) {
                    return ApngDecodeStatus::invalid;
                }
                const std::uint32_t sequence =
                    read_big_endian_u32(payload);
                if (!have_sequence ||
                    sequence != expected_sequence) {
                    return ApngDecodeStatus::invalid;
                }
                expected_sequence = sequence + 1U;
                current.compressed.insert(
                    current.compressed.end(),
                    payload + 4U,
                    payload + length);
            } else if (is_iend) {
                if (length != 0U || !finalize_current()) {
                    return ApngDecodeStatus::invalid;
                }
                saw_iend = true;
                offset += 12U;
                if (offset != byte_count) {
                    return ApngDecodeStatus::invalid;
                }
                break;
            } else if (!saw_idat && !is_actl && !is_fctl) {
                // Preserve global palette/transparency/color chunks exactly
                // when rebuilding each independently decodable PNG frame.
                global_chunks.insert(
                    global_chunks.end(),
                    bytes + offset,
                    bytes + offset + 12U + length);
            }
            offset += 12U + length;
        }
    } catch (...) {
        return ApngDecodeStatus::invalid;
    }

    if (!saw_animation_control) {
        return ApngDecodeStatus::not_apng;
    }
    if (!saw_ihdr || !saw_iend ||
        declared_frames != sources.size() ||
        sources.empty()) {
        return ApngDecodeStatus::invalid;
    }
    const auto target = safety::bounded_media_bitmap_size(
        canvas_width, canvas_height);
    std::size_t retained_bytes = 0U;
    if (!target.valid() ||
        !safety::checked_gif_retained_bytes(
            target.width,
            target.height,
            sources.size(),
            retained_bytes)) {
        return ApngDecodeStatus::invalid;
    }

    auto canvas = std::make_unique<Gdiplus::Bitmap>(
        target.width,
        target.height,
        PixelFormat32bppPARGB);
    if (!canvas ||
        canvas->GetLastStatus() != Gdiplus::Ok) {
        return ApngDecodeStatus::invalid;
    }
    {
        Gdiplus::Graphics clear(canvas.get());
        clear.SetCompositingMode(
            Gdiplus::CompositingModeSourceCopy);
        clear.Clear(Gdiplus::Color(0, 0, 0, 0));
    }

    std::vector<std::unique_ptr<Gdiplus::Bitmap>> decoded_frames;
    std::vector<UINT> delays;
    decoded_frames.reserve(sources.size());
    delays.reserve(sources.size());
    for (const auto& source : sources) {
        std::vector<BYTE> standalone;
        std::unique_ptr<Gdiplus::Bitmap> partial;
        Gdiplus::Rect destination;
        if (!build_standalone_png(
                ihdr,
                global_chunks,
                source,
                standalone) ||
            !decode_wic_first_frame(
                standalone.data(),
                standalone.size(),
                partial) ||
            !partial ||
            !scaled_apng_rectangle(
                source,
                canvas_width,
                canvas_height,
                target,
                destination)) {
            return ApngDecodeStatus::invalid;
        }
        auto previous =
            source.dispose == 2U
                ? clone_bitmap(*canvas)
                : std::unique_ptr<Gdiplus::Bitmap>{};
        if (source.dispose == 2U && !previous) {
            return ApngDecodeStatus::invalid;
        }
        {
            Gdiplus::Graphics compositor(canvas.get());
            compositor.SetInterpolationMode(
                Gdiplus::InterpolationModeHighQualityBicubic);
            compositor.SetPixelOffsetMode(
                Gdiplus::PixelOffsetModeHighQuality);
            compositor.SetCompositingMode(
                source.blend == 0U
                    ? Gdiplus::CompositingModeSourceCopy
                    : Gdiplus::CompositingModeSourceOver);
            if (compositor.DrawImage(
                    partial.get(),
                    destination,
                    0,
                    0,
                    static_cast<INT>(partial->GetWidth()),
                    static_cast<INT>(partial->GetHeight()),
                    Gdiplus::UnitPixel) != Gdiplus::Ok) {
                return ApngDecodeStatus::invalid;
            }
        }
        auto displayed = clone_bitmap(*canvas);
        if (!displayed ||
            displayed->GetLastStatus() != Gdiplus::Ok) {
            return ApngDecodeStatus::invalid;
        }
        decoded_frames.push_back(std::move(displayed));
        delays.push_back(source.delay_ms);

        if (source.dispose == 1U) {
            Gdiplus::Graphics disposer(canvas.get());
            disposer.SetCompositingMode(
                Gdiplus::CompositingModeSourceCopy);
            Gdiplus::SolidBrush transparent(
                Gdiplus::Color(0, 0, 0, 0));
            if (disposer.FillRectangle(
                    &transparent,
                    destination) != Gdiplus::Ok) {
                return ApngDecodeStatus::invalid;
            }
        } else if (source.dispose == 2U) {
            canvas = std::move(previous);
        }
    }
    output_frames = std::move(decoded_frames);
    output_delays = std::move(delays);
    return ApngDecodeStatus::decoded;
}

} // namespace

BackgroundMediaType probe_background_media_file(
    const std::wstring& path) noexcept {
    return probe_background_media_file(
        open_stable_local_media_file(path), nullptr);
}

BackgroundMediaType probe_background_media_file(
    const StableMediaFileRef& file,
    std::vector<BYTE>* retained_raster_bytes) noexcept {
    if (retained_raster_bytes) {
        retained_raster_bytes->clear();
    }
    std::array<std::uint8_t, k_signature_probe_bytes> signature{};
    std::size_t received = 0U;
    if (!file || !read_media_file_prefix(
                     file,
                     signature.data(),
                     signature.size(),
                     received)) {
        return BackgroundMediaType::unsupported;
    }
    const auto detected = classify_background_media_signature(
        signature.data(), received);
    if (detected == BackgroundMediaType::video) {
        return detected;
    }

    std::vector<BYTE> local_bytes;
    auto& raster_bytes = retained_raster_bytes
                             ? *retained_raster_bytes
                             : local_bytes;
    if (is_supported_background_media(detected)) {
        if (retained_raster_bytes &&
            !read_bounded_image_file(file, raster_bytes)) {
            return BackgroundMediaType::unsupported;
        }
        return detected;
    }
    if (!safety::valid_image_source_bytes(file->size()) ||
        !read_bounded_image_file(file, raster_bytes)) {
        return BackgroundMediaType::unsupported;
    }
    if (probe_wic_capability(raster_bytes)) {
        return select_background_decoder_with_fallback(
            detected, true, false);
    }
    // Unknown inputs may use the bounded WIC raster fallback. Never perform a
    // synchronous Media Foundation capability probe here: an arbitrary codec
    // can block that call. Advertised video containers are routed from their
    // byte signatures into the capped raw Media Foundation lane.
    return select_background_decoder_with_fallback(
        detected, false, false);
}

struct LoopingVideoBackground::PublishedVideoFrame {
    std::vector<BYTE> bytes;
    std::unique_ptr<Gdiplus::Bitmap> bitmap;
    UINT width = 0;
    UINT height = 0;
    std::uint64_t sequence = 0U;
};

struct LoopingVideoBackground::State {
    // Cross-thread lifecycle predicates. Atomics are used only for inexpensive
    // observations; state transitions that pair with callbacks use the mutex.
    std::atomic<bool> stop_requested{false};
    std::atomic<bool> active{false};
    std::atomic<bool> running{false};
    std::atomic<bool> failed{false};
    std::atomic<bool> notification_pending{false};
    std::atomic<bool> worker_exited{false};
    std::atomic<bool> quarantined{false};
    // A visible replacement always publishes one coherent poster, even when
    // motion is disabled. Subsequent reads remain parked until active=true.
    std::atomic<bool> poster_pending{true};

    // Resolver and Source Reader callback mailbox. Only the MTA worker calls
    // reader methods; callbacks publish one result and signal this mailbox.
    std::mutex control_mutex;
    std::condition_variable control_changed;
    bool accept_open_result = true;
    bool open_ready = false;
    HRESULT open_status = E_PENDING;
    MF_OBJECT_TYPE open_object_type = MF_OBJECT_INVALID;
    Microsoft::WRL::ComPtr<IUnknown> open_object;
    bool accept_reader_result = true;
    bool sample_ready = false;
    HRESULT sample_status = S_OK;
    DWORD sample_flags = 0;
    LONGLONG sample_timestamp = 0;
    Microsoft::WRL::ComPtr<IMFSample> sample;
    bool flush_complete = false;

    // Immutable complete frame publication. Paint either sees the previous
    // frame or the next complete frame, never partially copied pixels.
    mutable std::mutex frame_mutex;
    std::shared_ptr<const PublishedVideoFrame> frame;
    std::array<
        std::shared_ptr<PublishedVideoFrame>,
        k_video_frame_pool_slots> frame_pool;
    std::uint64_t next_frame_sequence = 1U;
    std::atomic<std::uint64_t> frame_slot_allocations{0U};
    std::atomic<std::uint64_t> frame_slot_reuses{0U};
    std::atomic<std::uint64_t> frame_buffer_allocations{0U};
    std::atomic<std::uint64_t> frame_buffer_reuses{0U};
    std::atomic<std::uint64_t> frame_bitmap_allocations{0U};
    std::atomic<std::uint64_t> frame_bitmap_reuses{0U};
    std::atomic<std::uint64_t> frame_pool_exhaustion_drops{0U};
    std::atomic<std::uint32_t> frame_pool_live_slots{0U};
    std::atomic<std::uint32_t> frame_pool_live_high_water{0U};
    State* retirement_next = nullptr;
#if defined(SAMUEL_MEDIA_FIXTURE_TEST)
    std::uint64_t fixture_retirement_id = 0U;
#endif

    // The HWND is revoked before bounded teardown. The generation token keeps
    // queued messages from acknowledging a replacement session.
    std::mutex notification_mutex;
    HWND notification_window = nullptr;
    UINT notification_message = 0;
    UINT_PTR notification_token = 0;
};

struct LoopingVideoBackground::Scheduler {
    struct Pending {
        std::shared_ptr<State> state;
        StableMediaFileRef file;
        std::chrono::steady_clock::time_point admission_deadline{};
    };

    std::mutex mutex;
    std::deque<Pending> pending;
    std::size_t live_sessions = 0;
    std::once_flag retirement_once;
    std::atomic<State*> retirement_head{nullptr};
    HANDLE retirement_event = nullptr;
    HANDLE retirement_thread = nullptr;
    bool retirement_ready = false;
};

class LoopingVideoBackground::OpenCallback final : public IMFAsyncCallback {
public:
    OpenCallback(
        std::shared_ptr<State> state,
        IMFSourceResolver* resolver)
        : state_(std::move(state)), resolver_(resolver) {}

    STDMETHODIMP QueryInterface(REFIID iid, void** object) override {
        if (!object) {
            return E_POINTER;
        }
        *object = nullptr;
        if (iid == IID_IUnknown || iid == __uuidof(IMFAsyncCallback)) {
            *object = static_cast<IMFAsyncCallback*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }

    STDMETHODIMP_(ULONG) AddRef() override {
        return references_.fetch_add(1) + 1;
    }

    STDMETHODIMP_(ULONG) Release() override {
        const ULONG remaining = references_.fetch_sub(1) - 1;
        if (remaining == 0) {
            delete this;
        }
        return remaining;
    }

    STDMETHODIMP GetParameters(DWORD*, DWORD*) override {
        return E_NOTIMPL;
    }

    STDMETHODIMP Invoke(IMFAsyncResult* result) override {
        MF_OBJECT_TYPE object_type = MF_OBJECT_INVALID;
        Microsoft::WRL::ComPtr<IUnknown> object;
        const HRESULT status =
            resolver_
                ? resolver_->EndCreateObjectFromURL(
                      result, &object_type, &object)
                : E_UNEXPECTED;
        {
            std::lock_guard<std::mutex> lock(state_->control_mutex);
            if (state_->accept_open_result) {
                state_->open_status = status;
                state_->open_object_type = object_type;
                state_->open_object = std::move(object);
            }
            state_->open_ready = true;
        }
        resolver_.Reset();
        state_->control_changed.notify_all();
        return S_OK;
    }

private:
    ~OpenCallback() = default;

    std::atomic<ULONG> references_{1};
    std::shared_ptr<State> state_;
    Microsoft::WRL::ComPtr<IMFSourceResolver> resolver_;
};

class LoopingVideoBackground::ReaderCallback final
    : public IMFSourceReaderCallback {
public:
    explicit ReaderCallback(std::shared_ptr<State> state)
        : state_(std::move(state)) {}

    STDMETHODIMP QueryInterface(REFIID iid, void** object) override {
        if (!object) {
            return E_POINTER;
        }
        *object = nullptr;
        if (iid == IID_IUnknown ||
            iid == __uuidof(IMFSourceReaderCallback)) {
            *object = static_cast<IMFSourceReaderCallback*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }

    STDMETHODIMP_(ULONG) AddRef() override {
        return references_.fetch_add(1) + 1;
    }

    STDMETHODIMP_(ULONG) Release() override {
        const ULONG remaining = references_.fetch_sub(1) - 1;
        if (remaining == 0) {
            delete this;
        }
        return remaining;
    }

    STDMETHODIMP OnReadSample(
        HRESULT status,
        DWORD,
        DWORD flags,
        LONGLONG timestamp,
        IMFSample* sample) override {
        {
            std::lock_guard<std::mutex> lock(state_->control_mutex);
            if (state_->accept_reader_result) {
                state_->sample_status = status;
                state_->sample_flags = flags;
                state_->sample_timestamp = timestamp;
                state_->sample = sample;
            }
            state_->sample_ready = true;
        }
        state_->control_changed.notify_all();
        return S_OK;
    }

    STDMETHODIMP OnFlush(DWORD) override {
        {
            std::lock_guard<std::mutex> lock(state_->control_mutex);
            if (state_->accept_reader_result) {
                state_->flush_complete = true;
            }
        }
        state_->control_changed.notify_all();
        return S_OK;
    }

    STDMETHODIMP OnEvent(DWORD, IMFMediaEvent*) override {
        return S_OK;
    }

private:
    ~ReaderCallback() = default;

    std::atomic<ULONG> references_{1};
    std::shared_ptr<State> state_;
};

bool StillImageBackground::load(const std::wstring& path) {
    clear();
    std::vector<BYTE> bytes;
    if (!read_bounded_image_file(path, bytes)) {
        return false;
    }
    return load_memory(bytes.data(), bytes.size());
}

bool StillImageBackground::load_memory(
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
        if (!source || source->GetLastStatus() != Gdiplus::Ok) {
            std::unique_ptr<Gdiplus::Bitmap> wic_frame;
            if (!decode_wic_first_frame(
                    bytes, byte_count, wic_frame)) {
                return false;
            }
            bitmap_ = std::move(wic_frame);
            return valid();
        }
        const auto target = safety::bounded_media_bitmap_size(
            source->GetWidth(), source->GetHeight());
        if (!target.valid()) {
            return false;
        }
        auto decoded = std::make_unique<Gdiplus::Bitmap>(
            target.width, target.height, PixelFormat32bppPARGB);
        if (decoded->GetLastStatus() != Gdiplus::Ok) {
            return false;
        }
        Gdiplus::Graphics graphics(decoded.get());
        graphics.SetCompositingMode(
            Gdiplus::CompositingModeSourceCopy);
        graphics.SetInterpolationMode(
            Gdiplus::InterpolationModeHighQualityBicubic);
        if (graphics.DrawImage(
                source.get(),
                Gdiplus::Rect(
                    0,
                    0,
                    static_cast<INT>(target.width),
                    static_cast<INT>(target.height)),
                0,
                0,
                static_cast<INT>(source->GetWidth()),
                static_cast<INT>(source->GetHeight()),
                Gdiplus::UnitPixel) != Gdiplus::Ok) {
            return false;
        }
        bitmap_ = std::move(decoded);
        return valid();
    } catch (...) {
        clear();
        return false;
    }
}

void StillImageBackground::clear() noexcept {
    bitmap_.reset();
}

bool StillImageBackground::valid() const noexcept {
    return bitmap_ && bitmap_->GetLastStatus() == Gdiplus::Ok &&
           bitmap_->GetWidth() > 0 && bitmap_->GetHeight() > 0;
}

const Gdiplus::Bitmap*
StillImageBackground::current_bitmap() const noexcept {
    return valid() ? bitmap_.get() : nullptr;
}

void StillImageBackground::draw(
    Gdiplus::Graphics& graphics,
    const Gdiplus::RectF& bounds) const {
    if (valid()) {
        draw_aspect_fill(graphics, *bitmap_, bounds);
    }
}

bool AnimatedWicBackground::load(const std::wstring& path) {
    clear();
    std::vector<BYTE> bytes;
    if (!read_bounded_image_file(path, bytes)) {
        return false;
    }
    return load_memory(bytes.data(), bytes.size());
}

bool AnimatedWicBackground::load_memory(
    const void* bytes,
    std::size_t byte_count) {
    clear();
    if (!bytes ||
        !safety::valid_image_source_bytes(byte_count) ||
        byte_count > std::numeric_limits<DWORD>::max()) {
        return false;
    }
    // The platform PNG codec implements PNG 1.2 and commonly exposes only
    // APNG's default image. Parse and composite APNG explicitly so an
    // accepted animated PNG can never degrade silently to a frozen poster.
    std::vector<std::unique_ptr<Gdiplus::Bitmap>> apng_frames;
    std::vector<UINT> apng_delays;
    const auto apng_status = decode_apng_sequence(
        bytes, byte_count, apng_frames, apng_delays);
    if (apng_status == ApngDecodeStatus::decoded) {
        frames_ = std::move(apng_frames);
        delays_ms_ = std::move(apng_delays);
        current_frame_ = 0U;
        return valid();
    }
    if (apng_status == ApngDecodeStatus::invalid) {
        return false;
    }
    const HRESULT apartment_status =
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool uninitialize = SUCCEEDED(apartment_status);
    if (FAILED(apartment_status) &&
        apartment_status != RPC_E_CHANGED_MODE) {
        return false;
    }
    struct ApartmentCleanup {
        bool active;
        ~ApartmentCleanup() {
            if (active) {
                CoUninitialize();
            }
        }
    } cleanup{uninitialize};

    try {
        ComPtr<IWICImagingFactory> factory;
        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapDecoder> decoder;
        HRESULT status = CoCreateInstance(
            CLSID_WICImagingFactory2,
            nullptr,
            CLSCTX_INPROC_SERVER,
            IID_PPV_ARGS(&factory));
        if (FAILED(status)) {
            status = CoCreateInstance(
                CLSID_WICImagingFactory,
                nullptr,
                CLSCTX_INPROC_SERVER,
                IID_PPV_ARGS(&factory));
        }
        if (FAILED(status) ||
            FAILED(factory->CreateStream(&stream)) ||
            FAILED(stream->InitializeFromMemory(
                const_cast<BYTE*>(
                    static_cast<const BYTE*>(bytes)),
                static_cast<DWORD>(byte_count))) ||
            FAILED(factory->CreateDecoderFromStream(
                stream.Get(),
                nullptr,
                WICDecodeMetadataCacheOnLoad,
                &decoder))) {
            return false;
        }
        UINT frame_count = 0U;
        ComPtr<IWICBitmapFrameDecode> first_frame;
        UINT source_width = 0U;
        UINT source_height = 0U;
        if (FAILED(decoder->GetFrameCount(&frame_count)) ||
            frame_count == 0U ||
            frame_count > safety::k_max_gif_frames ||
            FAILED(decoder->GetFrame(0U, &first_frame)) ||
            FAILED(first_frame->GetSize(
                &source_width, &source_height))) {
            return false;
        }
        const auto target = safety::bounded_media_bitmap_size(
            source_width, source_height);
        std::size_t retained_bytes = 0U;
        if (!target.valid() ||
            !safety::checked_gif_retained_bytes(
                target.width,
                target.height,
                frame_count,
                retained_bytes)) {
            return false;
        }

        std::vector<std::unique_ptr<Gdiplus::Bitmap>> frames;
        std::vector<UINT> delays;
        frames.reserve(frame_count);
        delays.reserve(frame_count);
        for (UINT index = 0U; index < frame_count; ++index) {
            ComPtr<IWICBitmapFrameDecode> frame;
            UINT width = 0U;
            UINT height = 0U;
            std::unique_ptr<Gdiplus::Bitmap> decoded;
            if (FAILED(decoder->GetFrame(index, &frame)) ||
                FAILED(frame->GetSize(&width, &height)) ||
                width != source_width ||
                height != source_height ||
                !decode_wic_frame(
                    factory.Get(),
                    frame.Get(),
                    target,
                    decoded)) {
                return false;
            }
            delays.push_back(wic_frame_delay_ms(frame.Get()));
            frames.push_back(std::move(decoded));
        }
        frames_ = std::move(frames);
        delays_ms_ = std::move(delays);
        current_frame_ = 0U;
        return valid();
    } catch (...) {
        clear();
        return false;
    }
}

void AnimatedWicBackground::clear() noexcept {
    frames_.clear();
    delays_ms_.clear();
    current_frame_ = 0U;
}

bool AnimatedWicBackground::valid() const noexcept {
    return !frames_.empty() &&
           current_frame_ < frames_.size() &&
           frames_[current_frame_] &&
           frames_[current_frame_]->GetLastStatus() == Gdiplus::Ok;
}

UINT AnimatedWicBackground::frame_count() const noexcept {
    return static_cast<UINT>(
        std::min<std::size_t>(
            frames_.size(),
            std::numeric_limits<UINT>::max()));
}

UINT AnimatedWicBackground::current_frame() const noexcept {
    return current_frame_;
}

UINT AnimatedWicBackground::frame_delay_ms(
    UINT frame) const noexcept {
    if (delays_ms_.empty()) {
        return 100U;
    }
    return delays_ms_[std::min<std::size_t>(
        frame, delays_ms_.size() - 1U)];
}

UINT AnimatedWicBackground::current_delay_ms() const noexcept {
    return frame_delay_ms(current_frame_);
}

bool AnimatedWicBackground::advance_by(
    UINT frame_count_value) noexcept {
    if (!valid()) {
        return false;
    }
    const auto count = static_cast<UINT>(frames_.size());
    current_frame_ =
        (current_frame_ + frame_count_value % count) % count;
    return true;
}

const Gdiplus::Bitmap*
AnimatedWicBackground::current_bitmap() const noexcept {
    return valid() ? frames_[current_frame_].get() : nullptr;
}

void AnimatedWicBackground::draw(
    Gdiplus::Graphics& graphics,
    const Gdiplus::RectF& bounds) const {
    if (!valid()) {
        return;
    }
    draw_aspect_fill(
        graphics,
        *frames_[current_frame_],
        bounds);
}

LoopingVideoBackground::~LoopingVideoBackground() {
    stop();
}

LoopingVideoBackground::Scheduler&
LoopingVideoBackground::video_scheduler() noexcept {
    // The scheduler intentionally has process lifetime. Its raw decoder
    // threads and late Media Foundation callbacks are protected by the same
    // permanent module pin, so static-destruction order is never involved.
    alignas(Scheduler)
        static unsigned char storage[sizeof(Scheduler)];
    static Scheduler* value =
        ::new (static_cast<void*>(storage)) Scheduler();
    return *value;
}

bool LoopingVideoBackground::ensure_state_retirement_lane() noexcept {
    try {
        auto& scheduler = video_scheduler();
        std::call_once(scheduler.retirement_once, [&scheduler] {
            scheduler.retirement_event =
                CreateEventW(nullptr, FALSE, FALSE, nullptr);
            if (!scheduler.retirement_event) {
                return;
            }
            scheduler.retirement_thread = CreateThread(
                nullptr,
                0,
                &LoopingVideoBackground::state_retirement_thread,
                nullptr,
                0,
                nullptr);
            if (!scheduler.retirement_thread) {
                CloseHandle(scheduler.retirement_event);
                scheduler.retirement_event = nullptr;
                return;
            }
            scheduler.retirement_ready = true;
        });
        return scheduler.retirement_ready;
    } catch (...) {
        return false;
    }
}

DWORD WINAPI LoopingVideoBackground::state_retirement_thread(
    void*) noexcept {
    auto& scheduler = video_scheduler();
    for (;;) {
        if (!scheduler.retirement_event) {
            return 0U;
        }
        const DWORD wait_status = WaitForSingleObject(
            scheduler.retirement_event,
            k_state_retirement_poll_ms);
        if (wait_status != WAIT_OBJECT_0 &&
            wait_status != WAIT_TIMEOUT) {
            Sleep(k_state_retirement_poll_ms);
        }
        expire_pending_sessions(std::chrono::steady_clock::now());
        State* retired = scheduler.retirement_head.exchange(
            nullptr, std::memory_order_acquire);
        while (retired) {
            State* next = retired->retirement_next;
            retired->retirement_next = nullptr;
#if defined(SAMUEL_MEDIA_FIXTURE_TEST)
            const auto fixture_retirement_id =
                retired->fixture_retirement_id;
#endif
            delete retired;
#if defined(SAMUEL_MEDIA_FIXTURE_TEST)
            observe_video_fixture_state_retirement(
                fixture_retirement_id,
                GetCurrentThreadId());
#endif
            retired = next;
        }
    }
}

void LoopingVideoBackground::retire_state(State* state) noexcept {
    if (!state) {
        return;
    }
    auto& scheduler = video_scheduler();
    State* head = scheduler.retirement_head.load(
        std::memory_order_relaxed);
    do {
        state->retirement_next = head;
    } while (!scheduler.retirement_head.compare_exchange_weak(
        head,
        state,
        std::memory_order_release,
        std::memory_order_relaxed));
    bool signal_worker = true;
#if defined(SAMUEL_MEDIA_FIXTURE_TEST)
    signal_worker =
        !consume_video_fixture_retirement_wake_failure();
#endif
    if (signal_worker && scheduler.retirement_event) {
        SetEvent(scheduler.retirement_event);
    }
}

void LoopingVideoBackground::expire_pending_sessions(
    std::chrono::steady_clock::time_point now) noexcept {
    std::array<
        std::shared_ptr<State>,
        k_max_pending_video_sessions> expired_states;
    std::size_t expired_count = 0U;
    try {
        auto& scheduler = video_scheduler();
        {
            std::lock_guard<std::mutex> lock(scheduler.mutex);
            for (auto current = scheduler.pending.begin();
                 current != scheduler.pending.end() &&
                 expired_count < expired_states.size();) {
                if (current->admission_deadline <= now) {
                    expired_states[expired_count++] =
                        std::move(current->state);
                    current = scheduler.pending.erase(current);
                } else {
                    ++current;
                }
            }
        }
    } catch (...) {
        return;
    }

    // Never call a window API or release the queue's final State owner while
    // holding the scheduler mutex. The fixed array is also the exact upper
    // bound imposed by k_max_pending_video_sessions.
    for (std::size_t index = 0U; index < expired_count; ++index) {
        const auto& state = expired_states[index];
        if (!state) {
            continue;
        }
        state->running.store(false);
        state->worker_exited.store(true);
        state->failed.store(true);
        try {
            post_notification(state);
        } catch (...) {
        }
    }
}

bool LoopingVideoBackground::launch_worker(
    std::shared_ptr<State> state,
    StableMediaFileRef file) noexcept {
    try {
        std::thread(
            [state = std::move(state),
             file = std::move(file)]() mutable {
                LoopingVideoBackground::worker_main(
                    std::move(state), std::move(file));
                LoopingVideoBackground::worker_finished();
            })
            .detach();
        return true;
    } catch (...) {
        return false;
    }
}

bool LoopingVideoBackground::schedule_worker(
    const std::shared_ptr<State>& state,
    StableMediaFileRef file) noexcept {
    if (!state || !file) {
        return false;
    }
    const auto now = std::chrono::steady_clock::now();
    expire_pending_sessions(now);
    bool launch_now = false;
    try {
        auto& scheduler = video_scheduler();
        {
            std::lock_guard<std::mutex> lock(scheduler.mutex);
            for (auto current = scheduler.pending.begin();
                 current != scheduler.pending.end();) {
                if (!current->state ||
                    current->state->stop_requested.load()) {
                    if (current->state) {
                        current->state->running.store(false);
                        current->state->worker_exited.store(true);
                    }
                    current = scheduler.pending.erase(current);
                } else {
                    ++current;
                }
            }
            if (scheduler.live_sessions <
                k_max_live_video_sessions) {
                ++scheduler.live_sessions;
                launch_now = true;
            } else {
                if (scheduler.pending.size() >=
                    k_max_pending_video_sessions) {
                    return false;
                }
                scheduler.pending.push_back(
                    Scheduler::Pending{
                        state,
                        std::move(file),
                        now + k_pending_video_admission_timeout});
                return true;
            }
        }
        if (launch_now && launch_worker(state, std::move(file))) {
            return true;
        }
    } catch (...) {
    }

    state->running.store(false);
    state->worker_exited.store(true);
    state->failed.store(true);
    post_notification(state);
    if (launch_now) {
        worker_finished();
    }
    return false;
}

void LoopingVideoBackground::cancel_queued_worker(
    const std::shared_ptr<State>& state) noexcept {
    if (!state) {
        return;
    }
    try {
        auto& scheduler = video_scheduler();
        std::lock_guard<std::mutex> lock(scheduler.mutex);
        const auto found = std::find_if(
            scheduler.pending.begin(),
            scheduler.pending.end(),
            [&state](const Scheduler::Pending& pending) {
                return pending.state == state;
            });
        if (found != scheduler.pending.end()) {
            scheduler.pending.erase(found);
            state->running.store(false);
            state->worker_exited.store(true);
        }
    } catch (...) {
    }
}

void LoopingVideoBackground::worker_finished() noexcept {
    expire_pending_sessions(std::chrono::steady_clock::now());
    for (;;) {
        Scheduler::Pending next;
        bool have_next = false;
        try {
            auto& scheduler = video_scheduler();
            {
                std::lock_guard<std::mutex> lock(scheduler.mutex);
                if (scheduler.live_sessions > 0U) {
                    --scheduler.live_sessions;
                }
                while (!scheduler.pending.empty()) {
                    next = std::move(scheduler.pending.back());
                    scheduler.pending.pop_back();
                    if (next.state &&
                        !next.state->stop_requested.load()) {
                        ++scheduler.live_sessions;
                        have_next = true;
                        break;
                    }
                    if (next.state) {
                        next.state->running.store(false);
                        next.state->worker_exited.store(true);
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
        if (launch_worker(next.state, std::move(next.file))) {
            return;
        }
        if (next.state) {
            next.state->running.store(false);
            next.state->worker_exited.store(true);
            next.state->failed.store(true);
            post_notification(next.state);
        }
        // The failed launch consumed no raw thread. Release that reserved
        // slot and attempt the next newest bounded request.
    }
}

bool LoopingVideoBackground::start(
    const std::wstring& path,
    HWND notification_window,
    UINT notification_message) {
    return start(
        open_stable_local_media_file(path),
        notification_window,
        notification_message);
}

bool LoopingVideoBackground::start(
    StableMediaFileRef file,
    HWND notification_window,
    UINT notification_message) {
    stop();
    if (!file || !notification_window || !IsWindow(notification_window) ||
        notification_message == 0 ||
        !pin_current_module_for_process() ||
        !ensure_state_retirement_lane()) {
        return false;
    }
    try {
        auto state = std::shared_ptr<State>(
            new State(),
            &LoopingVideoBackground::retire_state);
#if defined(SAMUEL_MEDIA_FIXTURE_TEST)
        state->fixture_retirement_id =
            g_next_fixture_retirement_state_id.fetch_add(1U);
#endif
        state->notification_window = notification_window;
        state->notification_message = notification_message;
        state->notification_token = next_notification_token();
        state->running.store(true);
        state_ = state;
        if (!schedule_worker(state, std::move(file))) {
            state_.reset();
            return false;
        }
    } catch (...) {
        if (state_) {
            state_->running.store(false);
        }
        state_.reset();
        return false;
    }
    return true;
}

void LoopingVideoBackground::stop() noexcept {
    auto state = std::move(state_);
    if (state) {
        {
            std::lock_guard<std::mutex> lock(state->control_mutex);
            state->stop_requested.store(true);
            state->active.store(false);
        }
        {
            std::lock_guard<std::mutex> lock(state->notification_mutex);
            state->notification_window = nullptr;
            state->notification_message = 0;
        }
        {
            std::lock_guard<std::mutex> lock(state->frame_mutex);
            ui_frame_.reset();
            state->frame.reset();
        }
        state->control_changed.notify_all();
        cancel_queued_worker(state);
    } else {
        ui_frame_.reset();
    }
}

void LoopingVideoBackground::set_active(bool active) noexcept {
    const auto state = state_;
    if (!state) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(state->control_mutex);
        if (state->stop_requested.load()) {
            return;
        }
        state->active.store(active);
    }
    state->control_changed.notify_all();
}

bool LoopingVideoBackground::acknowledge_notification(
    UINT_PTR token) noexcept {
    const auto state = state_;
    if (state && safety::notification_token_matches(
                     state->notification_token, token)) {
        state->notification_pending.store(false);
        commit_latest_frame(state);
        return true;
    }
    return false;
}

bool LoopingVideoBackground::consume_current_notification() noexcept {
    const auto state = state_;
    if (!state) {
        return false;
    }
    const bool was_pending =
        state->notification_pending.exchange(false);
    const bool frame_changed = commit_latest_frame(state);
    return was_pending || frame_changed ||
           state->failed.load() || !state->running.load();
}

bool LoopingVideoBackground::commit_latest_frame(
    const std::shared_ptr<State>& state) noexcept {
    if (!state) {
        return false;
    }
    std::lock_guard<std::mutex> lock(state->frame_mutex);
    if (!state->frame || state->frame == ui_frame_) {
        return false;
    }
    ui_frame_ = state->frame;
    return true;
}

bool LoopingVideoBackground::running() const noexcept {
    const auto state = state_;
    return state && state->running.load();
}

bool LoopingVideoBackground::has_frame() const noexcept {
    const auto state = state_;
    if (!state) {
        return false;
    }
    std::lock_guard<std::mutex> lock(state->frame_mutex);
    return state->frame && !state->frame->bytes.empty() &&
           state->frame->width > 0 && state->frame->height > 0;
}

bool LoopingVideoBackground::failed() const noexcept {
    const auto state = state_;
    return state && state->failed.load();
}

const Gdiplus::Bitmap*
LoopingVideoBackground::current_bitmap() const noexcept {
    const auto& frame = ui_frame_;
    return frame && frame->bitmap &&
                   frame->bitmap->GetLastStatus() == Gdiplus::Ok
               ? frame->bitmap.get()
               : nullptr;
}

std::uint64_t
LoopingVideoBackground::current_bitmap_revision() const noexcept {
    const auto& frame = ui_frame_;
    return frame ? frame->sequence : 0U;
}

VideoFramePoolDiagnostics
LoopingVideoBackground::frame_pool_diagnostics() const noexcept {
    VideoFramePoolDiagnostics diagnostics;
    const auto state = state_;
    if (!state) {
        return diagnostics;
    }
    diagnostics.slot_allocations =
        state->frame_slot_allocations.load();
    diagnostics.slot_reuses =
        state->frame_slot_reuses.load();
    diagnostics.buffer_allocations =
        state->frame_buffer_allocations.load();
    diagnostics.buffer_reuses =
        state->frame_buffer_reuses.load();
    diagnostics.bitmap_allocations =
        state->frame_bitmap_allocations.load();
    diagnostics.bitmap_reuses =
        state->frame_bitmap_reuses.load();
    diagnostics.exhaustion_drops =
        state->frame_pool_exhaustion_drops.load();
    diagnostics.live_slots =
        state->frame_pool_live_slots.load();
    diagnostics.live_high_water =
        state->frame_pool_live_high_water.load();
    return diagnostics;
}

#if defined(SAMUEL_MEDIA_FIXTURE_TEST)
bool LoopingVideoBackground::
    run_pending_admission_deadline_self_test() noexcept {
    std::shared_ptr<State> state;
    auto& scheduler = video_scheduler();
    bool inserted = false;
    try {
        state = std::make_shared<State>();
        state->running.store(true);
        state->worker_exited.store(false);
        state->failed.store(false);
        {
            std::lock_guard<std::mutex> lock(scheduler.mutex);
            if (scheduler.live_sessions != 0U ||
                !scheduler.pending.empty()) {
                return false;
            }
            scheduler.pending.push_back(Scheduler::Pending{
                state,
                {},
                std::chrono::steady_clock::now() -
                    std::chrono::milliseconds(1)});
            scheduler.live_sessions =
                k_max_live_video_sessions;
            inserted = true;
        }

        expire_pending_sessions(
            std::chrono::steady_clock::now());
        bool queue_terminal = false;
        {
            std::lock_guard<std::mutex> lock(scheduler.mutex);
            queue_terminal =
                scheduler.pending.empty() &&
                scheduler.live_sessions ==
                    k_max_live_video_sessions;
            scheduler.live_sessions = 0U;
            scheduler.pending.clear();
            inserted = false;
        }
        return queue_terminal &&
               !state->running.load() &&
               state->worker_exited.load() &&
               state->failed.load();
    } catch (...) {
        if (inserted) {
            try {
                std::lock_guard<std::mutex> lock(scheduler.mutex);
                scheduler.pending.clear();
                scheduler.live_sessions = 0U;
            } catch (...) {
            }
        }
        return false;
    }
}

VideoFramePoolSelfTestResult
LoopingVideoBackground::run_frame_pool_self_test() noexcept {
    VideoFramePoolSelfTestResult result;
    try {
        const auto state = std::make_shared<State>();
        auto first = acquire_frame_slot(state, 8U, 8U);
        auto second = acquire_frame_slot(state, 8U, 8U);
        auto third = acquire_frame_slot(state, 8U, 8U);
        if (!first || !second || !third) {
            return result;
        }
        const auto exhausted =
            acquire_frame_slot(state, 8U, 8U);
        result.exhaustion_dropped = !exhausted;
        first.reset();
        second.reset();
        third.reset();

        auto prepared = acquire_frame_slot(state, 16U, 16U);
        if (!prepared) {
            return result;
        }
        std::fill(
            prepared->bytes.begin(),
            prepared->bytes.end(),
            static_cast<BYTE>(0x31U));
        const auto* recycled_slot = prepared.get();
        if (!publish_frame(state, prepared, 16U, 16U) ||
            !prepared->bitmap ||
            prepared->bitmap->GetLastStatus() != Gdiplus::Ok) {
            return result;
        }
        prepared.reset();
        {
            std::lock_guard<std::mutex> lock(state->frame_mutex);
            state->frame.reset();
        }

        bool every_injected_resize_failed = true;
        for (unsigned attempt = 0U; attempt < 3U; ++attempt) {
            g_fail_next_frame_pool_resize.store(true);
            every_injected_resize_failed =
                every_injected_resize_failed &&
                !acquire_frame_slot(state, 8U, 32U);
        }
        auto recovered = acquire_frame_slot(state, 8U, 32U);
        if (recovered) {
            std::fill(
                recovered->bytes.begin(),
                recovered->bytes.end(),
                static_cast<BYTE>(0x7BU));
        }
        const bool recovered_published =
            recovered &&
            publish_frame(state, recovered, 8U, 32U);
        result.dynamic_resolution_reused =
            recovered_published &&
            recovered.get() == recycled_slot &&
            recovered->width == 8U &&
            recovered->height == 32U &&
            recovered->bitmap &&
            recovered->bitmap->GetLastStatus() == Gdiplus::Ok;
        result.allocation_failure_recovered =
            every_injected_resize_failed &&
            recovered_published;

        result.diagnostics.slot_allocations =
            state->frame_slot_allocations.load();
        result.diagnostics.slot_reuses =
            state->frame_slot_reuses.load();
        result.diagnostics.buffer_allocations =
            state->frame_buffer_allocations.load();
        result.diagnostics.buffer_reuses =
            state->frame_buffer_reuses.load();
        result.diagnostics.bitmap_allocations =
            state->frame_bitmap_allocations.load();
        result.diagnostics.bitmap_reuses =
            state->frame_bitmap_reuses.load();
        result.diagnostics.exhaustion_drops =
            state->frame_pool_exhaustion_drops.load();
        result.diagnostics.live_slots =
            state->frame_pool_live_slots.load();
        result.diagnostics.live_high_water =
            state->frame_pool_live_high_water.load();
        result.passed =
            result.exhaustion_dropped &&
            result.dynamic_resolution_reused &&
            result.allocation_failure_recovered &&
            result.diagnostics.slot_allocations == 3U &&
            result.diagnostics.slot_reuses > 0U &&
            result.diagnostics.bitmap_allocations >= 2U &&
            result.diagnostics.exhaustion_drops == 1U &&
            result.diagnostics.live_slots == 3U &&
            result.diagnostics.live_high_water == 3U;
    } catch (...) {
        result.passed = false;
    }
    g_fail_next_frame_pool_resize.store(false);
    return result;
}
#endif

void LoopingVideoBackground::draw(
    Gdiplus::Graphics& graphics,
    const Gdiplus::RectF& bounds) const {
    const auto& frame = ui_frame_;
    if (!frame || frame->bytes.empty() ||
        frame->width == 0 || frame->height == 0 ||
        !frame->bitmap ||
        !std::isfinite(bounds.X) || !std::isfinite(bounds.Y) ||
        !std::isfinite(bounds.Width) || !std::isfinite(bounds.Height) ||
        bounds.Width <= 0.0f || bounds.Height <= 0.0f) {
        return;
    }
    std::size_t expected = 0;
    if (!safety::checked_media_frame_bytes(
            frame->width, frame->height, expected) ||
        frame->bytes.size() != expected) {
        return;
    }
    if (frame->bitmap->GetLastStatus() == Gdiplus::Ok) {
        draw_aspect_fill(graphics, *frame->bitmap, bounds);
    }
}

bool LoopingVideoBackground::wait_until_active(
    const std::shared_ptr<State>& state) {
    std::unique_lock<std::mutex> lock(state->control_mutex);
    state->control_changed.wait(lock, [&state] {
        return state->stop_requested.load() ||
               state->active.load() ||
               state->poster_pending.load();
    });
    return !state->stop_requested.load();
}

bool LoopingVideoBackground::wait_until_frame_time(
    const std::shared_ptr<State>& state,
    std::chrono::steady_clock::time_point due) {
    std::unique_lock<std::mutex> lock(state->control_mutex);
    state->control_changed.wait_until(lock, due, [&state] {
        return state->stop_requested.load() || !state->active.load();
    });
    return !state->stop_requested.load();
}

std::shared_ptr<LoopingVideoBackground::PublishedVideoFrame>
LoopingVideoBackground::acquire_frame_slot(
    const std::shared_ptr<State>& state,
    UINT width,
    UINT height) noexcept {
    std::size_t expected = 0;
    if (!state || state->stop_requested.load() ||
        !safety::checked_media_frame_bytes(width, height, expected) ||
        expected == 0U) {
        return {};
    }
    try {
        std::shared_ptr<PublishedVideoFrame> selected;
        {
            std::lock_guard<std::mutex> lock(state->frame_mutex);
            for (auto& slot : state->frame_pool) {
                if (slot && slot.use_count() == 1U) {
                    selected = slot;
                    state->frame_slot_reuses.fetch_add(1U);
                    break;
                }
            }
            if (!selected) {
                const auto empty = std::find(
                    state->frame_pool.begin(),
                    state->frame_pool.end(),
                    nullptr);
                if (empty == state->frame_pool.end()) {
                    state->frame_pool_exhaustion_drops.fetch_add(1U);
                    return {};
                }
                selected = std::make_shared<PublishedVideoFrame>();
                *empty = selected;
                state->frame_slot_allocations.fetch_add(1U);
                const auto live =
                    state->frame_pool_live_slots.fetch_add(1U) + 1U;
                auto high_water =
                    state->frame_pool_live_high_water.load();
                while (high_water < live &&
                       !state->frame_pool_live_high_water
                            .compare_exchange_weak(high_water, live)) {
                }
            }
        }
        const bool same_dimensions =
            selected->width == width && selected->height == height;
        if (!same_dimensions || selected->bytes.size() != expected) {
            selected->bitmap.reset();
        }
        const auto* previous_data = selected->bytes.data();
#if defined(SAMUEL_MEDIA_FIXTURE_TEST)
        if (g_fail_next_frame_pool_resize.exchange(false)) {
            throw std::bad_alloc();
        }
#endif
        selected->bytes.resize(expected);
        if (previous_data != selected->bytes.data()) {
            state->frame_buffer_allocations.fetch_add(1U);
        } else {
            state->frame_buffer_reuses.fetch_add(1U);
        }
        return selected;
    } catch (...) {
        return {};
    }
}

bool LoopingVideoBackground::publish_frame(
    const std::shared_ptr<State>& state,
    std::shared_ptr<PublishedVideoFrame> published,
    UINT width,
    UINT height) noexcept {
    std::size_t expected = 0;
    if (!state || !published || state->stop_requested.load() ||
        !safety::checked_media_frame_bytes(width, height, expected) ||
        published->bytes.size() != expected) {
        return false;
    }
    try {
        if (!published->bitmap ||
            published->width != width ||
            published->height != height) {
            published->bitmap.reset();
            published->bitmap = std::make_unique<Gdiplus::Bitmap>(
                width,
                height,
                static_cast<INT>(width * 4U),
                PixelFormat32bppRGB,
                published->bytes.data());
            if (!published->bitmap ||
                published->bitmap->GetLastStatus() != Gdiplus::Ok) {
                published->bitmap.reset();
                return false;
            }
            published->width = width;
            published->height = height;
            state->frame_bitmap_allocations.fetch_add(1U);
        } else {
            state->frame_bitmap_reuses.fetch_add(1U);
        }
        {
            std::lock_guard<std::mutex> lock(state->frame_mutex);
            if (state->stop_requested.load()) {
                return false;
            }
            published->sequence = state->next_frame_sequence++;
            if (state->next_frame_sequence == 0U) {
                state->next_frame_sequence = 1U;
            }
            state->frame = std::move(published);
            state->poster_pending.store(false);
        }
    } catch (...) {
        return false;
    }
    post_notification(state);
    return true;
}

void LoopingVideoBackground::post_notification(
    const std::shared_ptr<State>& state) {
    if (state->stop_requested.load() ||
        state->notification_pending.exchange(true)) {
        return;
    }
    HWND fallback_window = nullptr;
    {
        std::lock_guard<std::mutex> lock(state->notification_mutex);
        if (!state->stop_requested.load() &&
            state->notification_window &&
            IsWindow(state->notification_window)) {
            fallback_window = state->notification_window;
            if (PostMessageW(
                    state->notification_window,
                    state->notification_message,
                    state->notification_token,
                    0)) {
                return;
            }
        }
    }
    state->notification_pending.store(false);
    if (fallback_window) {
        // A saturated message queue must not strand the only poster frame or
        // a terminal failure. WM_PAINT consumes the current object's mailbox
        // without trusting an external token.
        InvalidateRect(fallback_window, nullptr, FALSE);
    }
}

void LoopingVideoBackground::worker_main(
    std::shared_ptr<State> state,
    StableMediaFileRef file) noexcept {
    const std::wstring path = file
                                  ? media_foundation_url_from_path(file->path())
                                  : std::wstring{};
    const HRESULT com_status =
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool uninitialize_com = SUCCEEDED(com_status);
    bool media_foundation_started = false;
    ComPtr<IMFSourceResolver> resolver;
    ComPtr<IUnknown> cancel_cookie;
    ComPtr<IMFMediaSource> media_source;
    ComPtr<IMFSourceReader> reader;
    ComPtr<OpenCallback> open_callback;
    ComPtr<ReaderCallback> reader_callback;
    ComPtr<IUnknown> resolved_object;
    bool open_outstanding = false;
    bool read_outstanding = false;
    bool quarantine_required = false;
    bool terminal_published = false;

    const auto frame_available = [&state]() noexcept {
        std::lock_guard<std::mutex> lock(state->frame_mutex);
        return state->frame && !state->frame->bytes.empty();
    };
    const auto publish_terminal = [&]() noexcept {
        if (terminal_published) {
            return;
        }
        if (!state->stop_requested.load()) {
            state->failed.store(!frame_available());
        }
        state->running.store(false);
        post_notification(state);
        terminal_published = true;
    };
    const auto release_publication = [&state]() noexcept {
        {
            std::lock_guard<std::mutex> lock(state->frame_mutex);
            if (state->stop_requested.load()) {
                state->frame.reset();
            }
        }
    };

    try {
        do {
            if (FAILED(com_status) && com_status != RPC_E_CHANGED_MODE) {
                break;
            }
            if (FAILED(MFStartup(MF_VERSION, MFSTARTUP_FULL))) {
                break;
            }
            media_foundation_started = true;

            if (FAILED(MFCreateSourceResolver(&resolver))) {
                break;
            }
            open_callback.Attach(
                new OpenCallback(state, resolver.Get()));
            if (FAILED(resolver->BeginCreateObjectFromURL(
                    path.c_str(),
                    MF_RESOLUTION_MEDIASOURCE,
                    nullptr,
                    &cancel_cookie,
                    open_callback.Get(),
                    nullptr))) {
                break;
            }
            open_outstanding = true;

            bool opening_completed = false;
            bool opening_aborted = false;
            {
                std::unique_lock<std::mutex> lock(state->control_mutex);
                state->control_changed.wait_until(
                    lock,
                    std::chrono::steady_clock::now() +
                        k_video_open_timeout,
                    [&state] {
                        return state->stop_requested.load() ||
                               state->open_ready;
                    });
                opening_completed = state->open_ready;
                opening_aborted =
                    state->stop_requested.load() ||
                    !opening_completed;
            }
            if (opening_aborted) {
                publish_terminal();
                if (!opening_completed) {
                    const HRESULT cancel_status =
                        cancel_cookie
                            ? resolver->CancelObjectCreation(
                                  cancel_cookie.Get())
                            : E_UNEXPECTED;
                    bool cancel_completed = false;
                    if (SUCCEEDED(cancel_status)) {
                        std::unique_lock<std::mutex> lock(
                            state->control_mutex);
                        state->control_changed.wait_until(
                            lock,
                            std::chrono::steady_clock::now() +
                                k_video_cancel_grace,
                            [&state] {
                                return state->open_ready;
                            });
                        cancel_completed = state->open_ready;
                    }
                    if (!cancel_completed) {
                        quarantine_required = true;
                        break;
                    }
                }
            }

            HRESULT open_status = E_PENDING;
            MF_OBJECT_TYPE object_type = MF_OBJECT_INVALID;
            {
                std::lock_guard<std::mutex> lock(state->control_mutex);
                open_status = state->open_status;
                object_type = state->open_object_type;
                resolved_object = std::move(state->open_object);
            }
            open_outstanding = false;
            if (opening_aborted) {
                break;
            }
            if (FAILED(open_status) ||
                object_type != MF_OBJECT_MEDIASOURCE ||
                FAILED(resolved_object.As(&media_source)) ||
                state->stop_requested.load()) {
                break;
            }

            reader_callback.Attach(new ReaderCallback(state));
            ComPtr<IMFAttributes> attributes;
            if (FAILED(MFCreateAttributes(&attributes, 3)) ||
                FAILED(attributes->SetUnknown(
                    MF_SOURCE_READER_ASYNC_CALLBACK,
                    reader_callback.Get())) ||
                FAILED(attributes->SetUINT32(
                    MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE)) ||
                FAILED(attributes->SetUINT32(
                    MF_SOURCE_READER_DISABLE_DXVA, FALSE)) ||
                FAILED(MFCreateSourceReaderFromMediaSource(
                    media_source.Get(), attributes.Get(), &reader))) {
                break;
            }

            UINT width = 0;
            UINT height = 0;
            LONG fallback_stride = 0;
            LONGLONG frame_duration =
                safety::normalize_frame_duration_hns(333333);
            if (!configure_video_reader(
                    reader.Get(),
                    width,
                    height,
                    fallback_stride,
                    frame_duration)) {
                break;
            }

            LONGLONG loop_origin_timestamp = -1;
            LONGLONG last_timestamp = -1;
            auto loop_origin_clock = std::chrono::steady_clock::now();
            while (!state->stop_requested.load()) {
                if (!wait_until_active(state)) {
                    break;
                }

                ComPtr<IMFSample> stale_sample;
                {
                    std::lock_guard<std::mutex> lock(state->control_mutex);
                    if (state->stop_requested.load()) {
                        break;
                    }
                    state->sample_ready = false;
                    stale_sample = std::move(state->sample);
                    state->flush_complete = false;
                    // Publish the outstanding state before ReadSample because
                    // an asynchronous callback may race the method's return.
                    read_outstanding = true;
                }
                stale_sample.Reset();
                const HRESULT request_status = reader->ReadSample(
                    k_video_stream,
                    0,
                    nullptr,
                    nullptr,
                    nullptr,
                    nullptr);
                if (FAILED(request_status)) {
                    read_outstanding = false;
                    break;
                }

                HRESULT sample_status = S_OK;
                DWORD flags = 0;
                LONGLONG timestamp = 0;
                ComPtr<IMFSample> sample;
                bool sample_completed = false;
                {
                    std::unique_lock<std::mutex> lock(state->control_mutex);
                    state->control_changed.wait_until(
                        lock,
                        std::chrono::steady_clock::now() +
                            k_video_sample_timeout,
                        [&state] {
                            return state->stop_requested.load() ||
                                   state->sample_ready;
                        });
                    sample_completed = state->sample_ready;
                    if (sample_completed) {
                        sample_status = state->sample_status;
                        flags = state->sample_flags;
                        timestamp = state->sample_timestamp;
                        sample = std::move(state->sample);
                        state->sample_ready = false;
                        read_outstanding = false;
                    }
                }
                if (!sample_completed) {
                    // Mark the logical operation terminal before invoking a
                    // third-party Flush implementation, which may itself
                    // block. The raw, capped session can be sacrificed; the
                    // panel and foobar2000 shutdown never wait for it.
                    publish_terminal();
                    bool flush_completed = false;
                    const HRESULT flush_status =
                        reader->Flush(k_all_streams);
                    if (SUCCEEDED(flush_status)) {
                        std::unique_lock<std::mutex> lock(
                            state->control_mutex);
                        state->control_changed.wait_until(
                            lock,
                            std::chrono::steady_clock::now() +
                                k_video_cancel_grace,
                            [&state] {
                                return state->flush_complete;
                            });
                        flush_completed = state->flush_complete;
                    }
                    if (flush_completed) {
                        read_outstanding = false;
                    } else {
                        quarantine_required = true;
                    }
                    break;
                }
                if (state->stop_requested.load()) {
                    break;
                }
                if (FAILED(sample_status)) {
                    break;
                }
                if ((flags &
                     MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) != 0) {
                    // The reader has already committed the new output type.
                    // Re-selecting streams or calling SetCurrentMediaType
                    // here restarts some MP4 sources after their first
                    // decoded sample. Refresh only the negotiated geometry
                    // and timing attributes.
                    if (!refresh_video_reader_format(
                            reader.Get(),
                            width,
                            height,
                            fallback_stride,
                            frame_duration)) {
                        break;
                    }
                    loop_origin_timestamp = -1;
                }
                if ((flags & MF_SOURCE_READERF_ENDOFSTREAM) != 0) {
                    if (last_timestamp >= loop_origin_timestamp &&
                        loop_origin_timestamp >= 0) {
                        const LONGLONG relative =
                            safety::relative_timestamp_hns(
                                last_timestamp, loop_origin_timestamp);
                        const LONGLONG duration =
                            safety::normalize_frame_duration_hns(
                                frame_duration);
                        const LONGLONG bounded =
                            safety::saturated_schedule_sum_hns(
                                relative, duration);
                        const auto final_due =
                            loop_origin_clock +
                            std::chrono::nanoseconds(
                                safety::hns_to_nanoseconds(bounded));
                        if (!wait_until_frame_time(state, final_due)) {
                            break;
                        }
                    }
                    PROPVARIANT position;
                    PropVariantInit(&position);
                    position.vt = VT_I8;
                    position.hVal.QuadPart = 0;
                    const HRESULT seek_status =
                        reader->SetCurrentPosition(GUID_NULL, position);
                    PropVariantClear(&position);
                    if (FAILED(seek_status)) {
                        break;
                    }
                    loop_origin_timestamp = -1;
                    last_timestamp = -1;
                    continue;
                }
                if (!sample) {
                    continue;
                }

                if (loop_origin_timestamp < 0) {
                    loop_origin_timestamp = timestamp;
                    loop_origin_clock = std::chrono::steady_clock::now();
                }
                const LONGLONG relative =
                    safety::relative_timestamp_hns(
                        timestamp, loop_origin_timestamp);
                const auto due =
                    loop_origin_clock +
                    std::chrono::nanoseconds(
                        safety::hns_to_nanoseconds(relative));
                if (!wait_until_frame_time(state, due)) {
                    break;
                }
                if (!state->active.load() &&
                    !state->poster_pending.load()) {
                    loop_origin_timestamp = timestamp;
                    loop_origin_clock = std::chrono::steady_clock::now();
                    continue;
                }

                auto frame =
                    acquire_frame_slot(state, width, height);
                if (frame && copy_video_frame(
                        sample.Get(),
                        width,
                        height,
                        fallback_stride,
                        frame->bytes)) {
#if defined(SAMUEL_MEDIA_FIXTURE_TEST)
                    observe_video_fixture_sample(
                        timestamp,
                        frame->bytes.data(),
                        frame->bytes.size());
#endif
                    if (publish_frame(
                            state,
                            std::move(frame),
                            width,
                            height)) {
                        last_timestamp = timestamp;
                    }
                }
            }
        } while (false);
    } catch (...) {
        // A malformed or oversized source must fail closed, never allow an
        // exception to escape a std::thread entry and terminate foobar2000.
    }

    if (open_outstanding && resolver) {
        publish_terminal();
        bool cancel_completed = false;
        if (cancel_cookie) {
            const HRESULT status =
                resolver->CancelObjectCreation(cancel_cookie.Get());
            if (SUCCEEDED(status)) {
                std::unique_lock<std::mutex> lock(
                    state->control_mutex);
                state->control_changed.wait_until(
                    lock,
                    std::chrono::steady_clock::now() +
                        k_video_cancel_grace,
                    [&state] {
                        return state->open_ready;
                    });
                cancel_completed = state->open_ready;
            }
        }
        if (cancel_completed) {
            open_outstanding = false;
        } else {
            quarantine_required = true;
        }
    }
    if (!quarantine_required && reader && read_outstanding) {
        publish_terminal();
        {
            std::lock_guard<std::mutex> lock(state->control_mutex);
            state->flush_complete = false;
        }
        bool flush_completed = false;
        const HRESULT status = reader->Flush(k_all_streams);
        if (SUCCEEDED(status)) {
            std::unique_lock<std::mutex> lock(state->control_mutex);
            state->control_changed.wait_until(
                lock,
                std::chrono::steady_clock::now() +
                    k_video_cancel_grace,
                [&state] {
                    return state->flush_complete;
                });
            flush_completed = state->flush_complete;
        }
        if (flush_completed) {
            read_outstanding = false;
        } else {
            quarantine_required = true;
        }
    }

    if (quarantine_required) {
        {
            std::lock_guard<std::mutex> lock(state->control_mutex);
            state->accept_reader_result = false;
            state->accept_open_result = false;
        }
        state->quarantined.store(true);
        publish_terminal();

        // Do not release an incomplete Media Foundation graph or uninitialize
        // its apartment. Late callbacks may still use every object above.
        // This process-pinned raw thread permanently consumes one of the two
        // bounded hazardous slots, but holds no foobar async_task_manager
        // reference. It also continues to retire panel-owned frames on stop.
        for (;;) {
            release_publication();
            std::unique_lock<std::mutex> lock(state->control_mutex);
            state->control_changed.wait(lock);
        }
    }

    publish_terminal();
    ComPtr<IMFSample> mailbox_sample;
    ComPtr<IUnknown> mailbox_open_object;
    {
        std::lock_guard<std::mutex> lock(state->control_mutex);
        state->accept_reader_result = false;
        state->accept_open_result = false;
        mailbox_sample = std::move(state->sample);
        mailbox_open_object = std::move(state->open_object);
    }
    release_publication();

    // All potentially expensive or third-party destruction is intentionally
    // after the logical terminal notification and outside component locks.
    mailbox_sample.Reset();
    mailbox_open_object.Reset();
    resolved_object.Reset();
    reader.Reset();
    reader_callback.Reset();
    if (media_source) {
        media_source->Shutdown();
    }
    media_source.Reset();
    cancel_cookie.Reset();
    resolver.Reset();
    open_callback.Reset();

    if (media_foundation_started) {
        MFShutdown();
    }
    if (uninitialize_com) {
        CoUninitialize();
    }
    state->worker_exited.store(true);
}

} // namespace samuel::library_visualizer
