// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#include "media_file_io.h"
#include "runtime_safety.h"

#include <algorithm>
#include <cstdint>
#include <cwctype>
#include <limits>
#include <memory>
#include <mutex>
#include <utility>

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

bool is_separator(wchar_t value) noexcept {
    return value == L'\\' || value == L'/';
}

bool normalize_absolute_local_path(
    const std::wstring& input,
    std::wstring& output) {
    output.clear();
    if (!safety::valid_media_path(input) || input.size() < 4U ||
        std::iswalpha(input[0]) == 0 || input[1] != L':' ||
        !is_separator(input[2])) {
        return false;
    }

    std::wstring candidate = input;
    std::replace(candidate.begin(), candidate.end(), L'/', L'\\');
    if (candidate.find(L':', 2U) != std::wstring::npos) {
        // Alternate data streams and additional drive designators are not
        // regular custom-media files.
        return false;
    }

    const std::wstring root{candidate[0], L':', L'\\'};
    const UINT drive_type = GetDriveTypeW(root.c_str());
    if (drive_type != DRIVE_FIXED && drive_type != DRIVE_REMOVABLE &&
        drive_type != DRIVE_CDROM && drive_type != DRIVE_RAMDISK) {
        return false;
    }

    const DWORD required = GetFullPathNameW(
        candidate.c_str(), 0U, nullptr, nullptr);
    if (required == 0U ||
        required > safety::k_max_media_path_characters + 1U) {
        return false;
    }
    std::vector<wchar_t> buffer(required, L'\0');
    const DWORD written = GetFullPathNameW(
        candidate.c_str(),
        static_cast<DWORD>(buffer.size()),
        buffer.data(),
        nullptr);
    if (written == 0U || written >= buffer.size()) {
        return false;
    }
    output.assign(buffer.data(), written);
    std::replace(output.begin(), output.end(), L'/', L'\\');
    return output.size() >= 4U && std::iswalpha(output[0]) != 0 &&
           output[1] == L':' && output[2] == L'\\' &&
           output.back() != L'\\' &&
           output.find(L':', 2U) == std::wstring::npos;
}

bool regular_local_handle(
    HANDLE handle,
    bool expect_directory,
    BY_HANDLE_FILE_INFORMATION& information) noexcept {
    if (!handle || handle == INVALID_HANDLE_VALUE ||
        GetFileType(handle) != FILE_TYPE_DISK ||
        !GetFileInformationByHandle(handle, &information) ||
        (information.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0U) {
        return false;
    }
    const bool directory =
        (information.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0U;
    return directory == expect_directory;
}

} // namespace

struct StableMediaFile::Impl {
    std::wstring path;
    std::uint64_t size = 0U;
    std::vector<UniqueHandle> ancestor_handles;
    UniqueHandle file;
    std::mutex read_mutex;
};

StableMediaFile::StableMediaFile(std::unique_ptr<Impl> impl) noexcept
    : impl_(std::move(impl)) {}

StableMediaFile::~StableMediaFile() = default;
StableMediaFile::StableMediaFile(StableMediaFile&&) noexcept = default;
StableMediaFile& StableMediaFile::operator=(StableMediaFile&&) noexcept =
    default;

const std::wstring& StableMediaFile::path() const noexcept {
    static const std::wstring empty;
    return impl_ ? impl_->path : empty;
}

std::uint64_t StableMediaFile::size() const noexcept {
    return impl_ ? impl_->size : 0U;
}

StableMediaFileRef open_stable_local_media_file(
    const std::wstring& path) noexcept {
    try {
        std::wstring normalized;
        if (!normalize_absolute_local_path(path, normalized)) {
            return {};
        }

        auto impl = std::make_unique<StableMediaFile::Impl>();
        impl->path = normalized;
        std::size_t component_begin = 3U;
        while (component_begin < normalized.size()) {
            const auto separator = normalized.find(L'\\', component_begin);
            const bool final = separator == std::wstring::npos;
            const auto component_end = final ? normalized.size() : separator;
            if (component_end == component_begin) {
                return {};
            }
            const std::wstring prefix = normalized.substr(0U, component_end);
            const DWORD access = final ? GENERIC_READ : FILE_READ_ATTRIBUTES;
            const DWORD share = final
                                    ? FILE_SHARE_READ
                                    : FILE_SHARE_READ | FILE_SHARE_WRITE;
            const DWORD flags = FILE_FLAG_OPEN_REPARSE_POINT |
                                (final ? FILE_FLAG_SEQUENTIAL_SCAN
                                       : FILE_FLAG_BACKUP_SEMANTICS);
            UniqueHandle handle(CreateFileW(
                prefix.c_str(),
                access,
                share,
                nullptr,
                OPEN_EXISTING,
                flags,
                nullptr));
            BY_HANDLE_FILE_INFORMATION information{};
            if (!handle || handle.get() == INVALID_HANDLE_VALUE ||
                !regular_local_handle(
                    handle.get(), !final, information)) {
                return {};
            }
            if (final) {
                LARGE_INTEGER length{};
                if (!GetFileSizeEx(handle.get(), &length) ||
                    length.QuadPart <= 0) {
                    return {};
                }
                impl->size = static_cast<std::uint64_t>(length.QuadPart);
                impl->file = std::move(handle);
                break;
            } else {
                impl->ancestor_handles.push_back(std::move(handle));
                component_begin = component_end + 1U;
            }
        }
        if (!impl->file) {
            return {};
        }
        return StableMediaFileRef(
            new StableMediaFile(std::move(impl)));
    } catch (...) {
        return {};
    }
}

bool read_media_file_prefix(
    const StableMediaFileRef& file,
    void* destination,
    std::size_t capacity,
    std::size_t& received) noexcept {
    received = 0U;
    if (!file || !file->impl_ || !file->impl_->file || !destination ||
        capacity == 0U) {
        return false;
    }
    try {
        std::lock_guard<std::mutex> lock(file->impl_->read_mutex);
        LARGE_INTEGER beginning{};
        if (!SetFilePointerEx(
                file->impl_->file.get(), beginning, nullptr, FILE_BEGIN)) {
            return false;
        }
        const DWORD request = static_cast<DWORD>(
            std::min<std::size_t>(
                capacity,
                static_cast<std::size_t>(
                    (std::numeric_limits<DWORD>::max)())));
        DWORD count = 0U;
        if (!ReadFile(
                file->impl_->file.get(),
                destination,
                request,
                &count,
                nullptr) ||
            count == 0U) {
            return false;
        }
        received = static_cast<std::size_t>(count);
        return true;
    } catch (...) {
        return false;
    }
}

bool image_file_is_within_source_budget(
    const std::wstring& path) noexcept {
    const auto file = open_stable_local_media_file(path);
    return file && safety::valid_image_source_bytes(file->size());
}

bool read_bounded_image_file(
    const std::wstring& path,
    std::vector<BYTE>& bytes) noexcept {
    return read_bounded_image_file(
        open_stable_local_media_file(path), bytes);
}

bool read_bounded_image_file(
    const StableMediaFileRef& file,
    std::vector<BYTE>& bytes) noexcept {
    bytes.clear();
    if (!file || !file->impl_ || !file->impl_->file ||
        !safety::valid_image_source_bytes(file->impl_->size) ||
        file->impl_->size > static_cast<std::uint64_t>(
            (std::numeric_limits<std::size_t>::max)())) {
        return false;
    }

    try {
        std::lock_guard<std::mutex> lock(file->impl_->read_mutex);
        LARGE_INTEGER beginning{};
        if (!SetFilePointerEx(
                file->impl_->file.get(), beginning, nullptr, FILE_BEGIN)) {
            return false;
        }
        bytes.resize(static_cast<std::size_t>(file->impl_->size));
        std::size_t offset = 0U;
        while (offset < bytes.size()) {
            const DWORD request = static_cast<DWORD>(
                std::min<std::size_t>(
                    bytes.size() - offset,
                    static_cast<std::size_t>(
                        (std::numeric_limits<DWORD>::max)())));
            DWORD received = 0U;
            if (!ReadFile(
                    file->impl_->file.get(),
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
