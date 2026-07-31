// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#include "media_file_io.h"
#include "runtime_safety.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <memory>

namespace samuel::library_visualizer {

namespace {

struct HandleCloser {
    void operator()(void* value) const noexcept {
        const HANDLE handle = static_cast<HANDLE>(value);
        if (handle && handle != INVALID_HANDLE_VALUE) {
            CloseHandle(handle);
        }
    }
};

using UniqueHandle = std::unique_ptr<void, HandleCloser>;

} // namespace

bool image_file_is_within_source_budget(
    const std::wstring& path) noexcept {
    if (!safety::valid_media_path(path)) {
        return false;
    }
    WIN32_FILE_ATTRIBUTE_DATA attributes{};
    if (!GetFileAttributesExW(
            path.c_str(),
            GetFileExInfoStandard,
            &attributes) ||
        (attributes.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0U) {
        return false;
    }
    const std::uint64_t bytes =
        (static_cast<std::uint64_t>(attributes.nFileSizeHigh) << 32U) |
        static_cast<std::uint64_t>(attributes.nFileSizeLow);
    return safety::valid_image_source_bytes(bytes);
}

bool read_bounded_image_file(
    const std::wstring& path,
    std::vector<BYTE>& bytes) noexcept {
    bytes.clear();
    if (!image_file_is_within_source_budget(path)) {
        return false;
    }

    UniqueHandle file(CreateFileW(
        path.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
        nullptr));
    if (!file || file.get() == INVALID_HANDLE_VALUE) {
        return false;
    }

    LARGE_INTEGER length{};
    if (!GetFileSizeEx(file.get(), &length) ||
        length.QuadPart <= 0 ||
        static_cast<std::uint64_t>(length.QuadPart) >
            safety::k_max_image_source_bytes ||
        static_cast<std::uint64_t>(length.QuadPart) >
            static_cast<std::uint64_t>(
                (std::numeric_limits<std::size_t>::max)())) {
        return false;
    }

    try {
        bytes.resize(static_cast<std::size_t>(length.QuadPart));
        std::size_t offset = 0U;
        while (offset < bytes.size()) {
            const DWORD request = static_cast<DWORD>(
                std::min<std::size_t>(
                    bytes.size() - offset,
                    static_cast<std::size_t>(
                        (std::numeric_limits<DWORD>::max)())));
            DWORD received = 0U;
            if (!ReadFile(
                    file.get(),
                    bytes.data() + offset,
                    request,
                    &received,
                    nullptr) ||
                received == 0U) {
                bytes.clear();
                return false;
            }
            offset += received;
        }
        return true;
    } catch (...) {
        bytes.clear();
        return false;
    }
}

} // namespace samuel::library_visualizer
