// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include "library_types.h"

#include <atomic>
#include <array>
#include <memory>
#include <vector>

namespace samuel::library_visualizer {

class LibrarySnapshot;

struct LibraryBuildResult {
    std::shared_ptr<const LibrarySnapshot> snapshot;
    BuildReport report;
};

class LibrarySnapshot final {
public:
    static LibraryBuildResult build(
        const std::vector<AlbumInput>& input,
        const std::atomic_bool* cancelled = nullptr) noexcept;

    std::size_t size() const noexcept { return albums_.size(); }
    bool empty() const noexcept { return albums_.empty(); }
    const AlbumRecord* album(std::size_t index) const noexcept;
    const std::vector<std::size_t>& order(
        LibraryViewMode mode) const noexcept;
    QueryResult query(
        const LibraryQuery& value,
        const std::atomic_bool* cancelled = nullptr) const noexcept;

private:
    std::vector<AlbumRecord> albums_;
    std::array<
        std::vector<std::size_t>,
        library_view_mode_count>
        orders_;
};

} // namespace samuel::library_visualizer
