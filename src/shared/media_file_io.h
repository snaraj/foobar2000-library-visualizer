// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include <Windows.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace samuel::library_visualizer {

// Exact local-file authority acquired once on the bounded media worker. Every
// path component and the final regular file remain locked against rename or
// replacement for this object's lifetime. Reparse components are rejected,
// which deliberately trades local symlink/junction support for a simple,
// auditable guarantee that a custom-media path cannot redirect to a network.
class StableMediaFile final {
public:
    ~StableMediaFile();

    StableMediaFile(StableMediaFile&&) noexcept;
    StableMediaFile& operator=(StableMediaFile&&) noexcept;
    StableMediaFile(const StableMediaFile&) = delete;
    StableMediaFile& operator=(const StableMediaFile&) = delete;

    const std::wstring& path() const noexcept;
    std::uint64_t size() const noexcept;

private:
    struct Impl;
    explicit StableMediaFile(std::unique_ptr<Impl> impl) noexcept;

    std::unique_ptr<Impl> impl_;

    friend std::shared_ptr<StableMediaFile>
    open_stable_local_media_file(const std::wstring&) noexcept;
    friend bool read_media_file_prefix(
        const std::shared_ptr<StableMediaFile>&,
        void*,
        std::size_t,
        std::size_t&) noexcept;
    friend bool read_bounded_image_file(
        const std::shared_ptr<StableMediaFile>&,
        std::vector<BYTE>&) noexcept;
};

using StableMediaFileRef = std::shared_ptr<StableMediaFile>;

// Accepts only a drive-qualified local path. The open walks each component
// without following reparse points, holds ancestor handles without delete
// sharing, and opens the final disk file read-only without write/delete share.
StableMediaFileRef open_stable_local_media_file(
    const std::wstring& path) noexcept;

bool read_media_file_prefix(
    const StableMediaFileRef& file,
    void* destination,
    std::size_t capacity,
    std::size_t& received) noexcept;

// These helpers are the sole whole-file I/O boundary for decoded raster
// backgrounds. They preserve long/non-ASCII Windows paths and reject files
// outside the central media-source budget before allocating retained memory.
bool image_file_is_within_source_budget(
    const std::wstring& path) noexcept;
bool read_bounded_image_file(
    const std::wstring& path,
    std::vector<BYTE>& bytes) noexcept;
bool read_bounded_image_file(
    const StableMediaFileRef& file,
    std::vector<BYTE>& bytes) noexcept;

} // namespace samuel::library_visualizer
