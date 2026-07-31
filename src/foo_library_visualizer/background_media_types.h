// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include "../shared/runtime_safety.h"

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace samuel::library_visualizer {

enum class BackgroundMediaType {
    unsupported,
    animated_gif,
    still_image,
    // WIC owns both static and timed raster containers. Naming this route by
    // decoder behavior avoids trusting (or overfitting to) a file suffix.
    wic_image,
    // Compatibility alias for earlier pure-policy callers. It is not a
    // separate runtime state and must not appear as another switch case.
    webp_image = wic_image,
    video,
};

inline constexpr bool is_supported_background_media(
    BackgroundMediaType type) noexcept {
    return type == BackgroundMediaType::animated_gif ||
           type == BackgroundMediaType::still_image ||
           type == BackgroundMediaType::wic_image ||
           type == BackgroundMediaType::video;
}

inline wchar_t ascii_lower(wchar_t value) noexcept {
    return value >= L'A' && value <= L'Z' ? value - L'A' + L'a' : value;
}

inline bool extension_equals(
    std::wstring_view extension,
    std::wstring_view expected) noexcept {
    if (extension.size() != expected.size()) {
        return false;
    }
    for (size_t index = 0; index < extension.size(); ++index) {
        if (ascii_lower(extension[index]) != expected[index]) {
            return false;
        }
    }
    return true;
}

inline BackgroundMediaType classify_background_media(
    std::wstring_view path) noexcept {
    if (!safety::valid_media_path(path)) {
        return BackgroundMediaType::unsupported;
    }
    const auto slash = path.find_last_of(L"\\/");
    const auto dot = path.find_last_of(L'.');
    if (dot == std::wstring_view::npos ||
        (slash != std::wstring_view::npos && dot < slash)) {
        return BackgroundMediaType::unsupported;
    }
    const auto extension = path.substr(dot);
    if (extension_equals(extension, L".gif")) {
        return BackgroundMediaType::animated_gif;
    }
    if (extension_equals(extension, L".png") ||
        extension_equals(extension, L".apng") ||
        extension_equals(extension, L".webp") ||
        extension_equals(extension, L".tif") ||
        extension_equals(extension, L".tiff") ||
        extension_equals(extension, L".heic") ||
        extension_equals(extension, L".heif") ||
        extension_equals(extension, L".hif") ||
        extension_equals(extension, L".avif")) {
        return BackgroundMediaType::wic_image;
    }
    if (extension_equals(extension, L".jpg") ||
        extension_equals(extension, L".jpeg") ||
        extension_equals(extension, L".bmp")) {
        return BackgroundMediaType::still_image;
    }
    if (extension_equals(extension, L".mp4") ||
        extension_equals(extension, L".m4v") ||
        extension_equals(extension, L".mov") ||
        extension_equals(extension, L".avi") ||
        extension_equals(extension, L".asf") ||
        extension_equals(extension, L".wmv") ||
        extension_equals(extension, L".3g2") ||
        extension_equals(extension, L".3gp") ||
        extension_equals(extension, L".3gp2") ||
        extension_equals(extension, L".3gpp")) {
        return BackgroundMediaType::video;
    }
    return BackgroundMediaType::unsupported;
}

inline constexpr bool media_brand_equals(
    const std::uint8_t* brand,
    char first,
    char second,
    char third,
    char fourth) noexcept {
    return brand &&
           brand[0] == static_cast<std::uint8_t>(first) &&
           brand[1] == static_cast<std::uint8_t>(second) &&
           brand[2] == static_cast<std::uint8_t>(third) &&
           brand[3] == static_cast<std::uint8_t>(fourth);
}

// HEIF-family still containers and MP4/MOV share the ISO-BMFF `ftyp`
// envelope. Brands therefore have to be inspected before a generic ISO
// container can be offered to Media Foundation.
inline constexpr bool is_iso_still_image_brand(
    const std::uint8_t* brand) noexcept {
    return media_brand_equals(brand, 'a', 'v', 'i', 'f') ||
           media_brand_equals(brand, 'a', 'v', 'i', 's') ||
           media_brand_equals(brand, 'h', 'e', 'i', 'c') ||
           media_brand_equals(brand, 'h', 'e', 'i', 'x') ||
           media_brand_equals(brand, 'h', 'e', 'v', 'c') ||
           media_brand_equals(brand, 'h', 'e', 'v', 'x') ||
           media_brand_equals(brand, 'h', 'e', 'i', 'm') ||
           media_brand_equals(brand, 'h', 'e', 'i', 's') ||
           media_brand_equals(brand, 'h', 'e', 'v', 'm') ||
           media_brand_equals(brand, 'h', 'e', 'v', 's') ||
           media_brand_equals(brand, 'm', 'i', 'f', '1') ||
           media_brand_equals(brand, 'm', 's', 'f', '1');
}

inline constexpr bool is_iso_video_brand(
    const std::uint8_t* brand) noexcept {
    if (!brand) {
        return false;
    }
    const bool numbered_iso_brand =
        brand[0] == 'i' && brand[1] == 's' && brand[2] == 'o' &&
        brand[3] >= '2' && brand[3] <= '9';
    const bool three_gp_brand =
        brand[0] == '3' && brand[1] == 'g' &&
        (brand[2] == 'p' || brand[2] == '2');
    return media_brand_equals(brand, 'i', 's', 'o', 'm') ||
           numbered_iso_brand ||
           media_brand_equals(brand, 'a', 'v', 'c', '1') ||
           media_brand_equals(brand, 'm', 'p', '4', '1') ||
           media_brand_equals(brand, 'm', 'p', '4', '2') ||
           media_brand_equals(brand, 'M', '4', 'V', ' ') ||
           media_brand_equals(brand, 'M', '4', 'A', ' ') ||
           media_brand_equals(brand, 'M', '4', 'P', ' ') ||
           media_brand_equals(brand, 'q', 't', ' ', ' ') ||
           media_brand_equals(brand, 'd', 'a', 's', 'h') ||
           media_brand_equals(brand, 'c', 'm', 'f', 'c') ||
           media_brand_equals(brand, 'c', 'm', 'f', 's') ||
           three_gp_brand;
}

// Bytes are authoritative. This lets a GIF carrying a misleading .png suffix
// enter the GIF decoder while still preventing arbitrary renamed data from
// reaching GDI+ or Media Foundation.
inline BackgroundMediaType classify_background_media_signature(
    const std::uint8_t* bytes,
    std::size_t byte_count) noexcept {
    if (!bytes || byte_count < 2U) {
        return BackgroundMediaType::unsupported;
    }
    if (byte_count >= 6U &&
        bytes[0] == 'G' && bytes[1] == 'I' && bytes[2] == 'F' &&
        bytes[3] == '8' &&
        (bytes[4] == '7' || bytes[4] == '9') &&
        bytes[5] == 'a') {
        return BackgroundMediaType::animated_gif;
    }
    if (byte_count >= 8U &&
        bytes[0] == 0x89U && bytes[1] == 'P' &&
        bytes[2] == 'N' && bytes[3] == 'G' &&
        bytes[4] == 0x0DU && bytes[5] == 0x0AU &&
        bytes[6] == 0x1AU && bytes[7] == 0x0AU) {
        return BackgroundMediaType::wic_image;
    }
    if (byte_count >= 3U &&
        bytes[0] == 0xFFU && bytes[1] == 0xD8U &&
        bytes[2] == 0xFFU) {
        return BackgroundMediaType::still_image;
    }
    if (bytes[0] == 'B' && bytes[1] == 'M') {
        return BackgroundMediaType::still_image;
    }
    if (byte_count >= 4U) {
        const bool classic_tiff =
            (bytes[0] == 'I' && bytes[1] == 'I' &&
             bytes[2] == 0x2AU && bytes[3] == 0x00U) ||
            (bytes[0] == 'M' && bytes[1] == 'M' &&
             bytes[2] == 0x00U && bytes[3] == 0x2AU);
        const bool big_tiff =
            (bytes[0] == 'I' && bytes[1] == 'I' &&
             bytes[2] == 0x2BU && bytes[3] == 0x00U) ||
            (bytes[0] == 'M' && bytes[1] == 'M' &&
             bytes[2] == 0x00U && bytes[3] == 0x2BU);
        if (classic_tiff || big_tiff) {
            return BackgroundMediaType::wic_image;
        }
    }
    if (byte_count >= 12U &&
        bytes[0] == 'R' && bytes[1] == 'I' &&
        bytes[2] == 'F' && bytes[3] == 'F' &&
        bytes[8] == 'W' && bytes[9] == 'E' &&
        bytes[10] == 'B' && bytes[11] == 'P') {
        // Windows Imaging Component exposes the full frame sequence and ANMF
        // timing when available. Signature routing keeps renamed .png files
        // animated without introducing an external codec.
        return BackgroundMediaType::wic_image;
    }
    if (byte_count >= 12U &&
        bytes[0] == 'R' && bytes[1] == 'I' &&
        bytes[2] == 'F' && bytes[3] == 'F' &&
        bytes[8] == 'A' && bytes[9] == 'V' &&
        bytes[10] == 'I' && bytes[11] == ' ') {
        return BackgroundMediaType::video;
    }
    constexpr std::uint8_t asf_header_guid[16] = {
        0x30U, 0x26U, 0xB2U, 0x75U,
        0x8EU, 0x66U, 0xCFU, 0x11U,
        0xA6U, 0xD9U, 0x00U, 0xAAU,
        0x00U, 0x62U, 0xCEU, 0x6CU};
    if (byte_count >= sizeof(asf_header_guid)) {
        bool is_asf = true;
        for (std::size_t index = 0U;
             index < sizeof(asf_header_guid);
             ++index) {
            is_asf &= bytes[index] == asf_header_guid[index];
        }
        if (is_asf) {
            return BackgroundMediaType::video;
        }
    }

    // MP4/M4V, modern MOV, HEIF/HEIC, and AVIF are ISO base-media files whose
    // first atom is normally ftyp. Still-image brands take precedence over
    // compatible generic video brands so an AVIF carrying `isom` is never
    // sent to the video worker. Unknown ftyp brands remain unsupported here
    // and may be offered to bounded WIC/MF capability probes by the caller.
    if (byte_count >= 8U) {
        const std::uint32_t atom_size =
            (static_cast<std::uint32_t>(bytes[0]) << 24U) |
            (static_cast<std::uint32_t>(bytes[1]) << 16U) |
            (static_cast<std::uint32_t>(bytes[2]) << 8U) |
            static_cast<std::uint32_t>(bytes[3]);
        const bool plausible_atom = atom_size == 1U || atom_size >= 8U;
        const bool is_ftyp =
            bytes[4] == 'f' && bytes[5] == 't' &&
            bytes[6] == 'y' && bytes[7] == 'p';
        if (plausible_atom && is_ftyp && byte_count >= 12U) {
            const std::size_t declared_end =
                atom_size >= 16U
                    ? static_cast<std::size_t>(atom_size)
                    : byte_count;
            const std::size_t brand_end =
                declared_end < byte_count ? declared_end : byte_count;
            bool still_image = is_iso_still_image_brand(bytes + 8U);
            bool video = is_iso_video_brand(bytes + 8U);
            for (std::size_t offset = 16U;
                 offset + 4U <= brand_end;
                 offset += 4U) {
                still_image =
                    still_image || is_iso_still_image_brand(bytes + offset);
                video = video || is_iso_video_brand(bytes + offset);
            }
            if (still_image) {
                return BackgroundMediaType::wic_image;
            }
            if (video) {
                return BackgroundMediaType::video;
            }
            return BackgroundMediaType::unsupported;
        }
        const bool known_video_atom =
            (bytes[4] == 'm' && bytes[5] == 'o' &&
             bytes[6] == 'o' && bytes[7] == 'v') ||
            (bytes[4] == 'm' && bytes[5] == 'd' &&
             bytes[6] == 'a' && bytes[7] == 't') ||
            (bytes[4] == 'w' && bytes[5] == 'i' &&
             bytes[6] == 'd' && bytes[7] == 'e') ||
            (bytes[4] == 'f' && bytes[5] == 'r' &&
             bytes[6] == 'e' && bytes[7] == 'e') ||
            (bytes[4] == 's' && bytes[5] == 'k' &&
             bytes[6] == 'i' && bytes[7] == 'p');
        if (plausible_atom && known_video_atom) {
            return BackgroundMediaType::video;
        }
    }
    return BackgroundMediaType::unsupported;
}

// The decoder is selected by the file bytes, not by its suffix. The declared
// extension is intentionally retained as an argument so tests and callers
// make the trust boundary explicit: a GIF or WebP saved as ".png" must route
// to its real decoder, while arbitrary renamed bytes remain unsupported.
inline constexpr BackgroundMediaType select_background_decoder(
    BackgroundMediaType extension_type,
    BackgroundMediaType signature_type) noexcept {
    (void)extension_type;
    return is_supported_background_media(signature_type)
               ? signature_type
               : BackgroundMediaType::unsupported;
}

// Capability fallback is consulted only when no authoritative built-in
// signature matched. WIC wins because still-image containers such as ICO,
// JPEG XR, DDS, DNG, HEIF, and AVIF must not be mistaken for video by a
// permissive system source resolver. Callers perform the actual bounded
// decoder probes; this pure policy function keeps precedence directly tested.
inline constexpr BackgroundMediaType select_background_decoder_with_fallback(
    BackgroundMediaType signature_type,
    bool wic_decoder_available,
    bool media_foundation_video_available) noexcept {
    if (is_supported_background_media(signature_type)) {
        return signature_type;
    }
    if (wic_decoder_available) {
        return BackgroundMediaType::wic_image;
    }
    if (media_foundation_video_available) {
        return BackgroundMediaType::video;
    }
    return BackgroundMediaType::unsupported;
}

} // namespace samuel::library_visualizer
