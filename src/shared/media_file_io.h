// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include <Windows.h>

#include <string>
#include <vector>

namespace samuel::library_visualizer {

// These helpers are the sole whole-file I/O boundary for decoded raster
// backgrounds. They preserve long/non-ASCII Windows paths and reject files
// outside the central media-source budget before allocating retained memory.
bool image_file_is_within_source_budget(
    const std::wstring& path) noexcept;
bool read_bounded_image_file(
    const std::wstring& path,
    std::vector<BYTE>& bytes) noexcept;

} // namespace samuel::library_visualizer
