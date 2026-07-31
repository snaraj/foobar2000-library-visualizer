// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include <cstddef>

namespace samuel::library_visualizer::stage_policy {

// The stage is intentionally blank unless a real projected album is selected.
// Keeping this decision in the dependency-free core prevents placeholder text,
// random-album controls, or stale artwork from returning in future render modes.
constexpr bool should_render(
    std::size_t projection_count,
    std::size_t selected_row) noexcept {
    return projection_count > 0U &&
           selected_row < projection_count;
}

} // namespace samuel::library_visualizer::stage_policy
