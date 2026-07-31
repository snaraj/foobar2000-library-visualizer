// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include <array>
#include <string_view>

namespace samuel::library_visualizer::ui_text {

// Keep fixed Win32/GDI labels ASCII-only. This avoids source-code-page
// dependent mojibake when the native component is built on another machine.
// An empty search deliberately renders only the magnifier icon.
inline constexpr wchar_t unknown_year[] = L"-";
inline constexpr wchar_t track_details_separator[] = L" | ";

inline constexpr std::array<std::wstring_view, 2> fixed_labels{
    unknown_year,
    track_details_separator};

constexpr bool should_draw_search_text(
    std::wstring_view value) noexcept {
    return !value.empty();
}

constexpr bool is_ascii(std::wstring_view value) noexcept {
    for (const auto character : value) {
        if (character < 0 || character > 0x7F) {
            return false;
        }
    }
    return true;
}

constexpr bool all_fixed_labels_are_ascii() noexcept {
    for (const auto label : fixed_labels) {
        if (!is_ascii(label)) {
            return false;
        }
    }
    return true;
}

static_assert(
    all_fixed_labels_are_ascii(),
    "fixed Library Visualizer UI labels must remain ASCII");

} // namespace samuel::library_visualizer::ui_text
