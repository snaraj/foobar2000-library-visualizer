// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include "../shared/library_model.h"
#include "../shared/runtime_track_index.h"

#include <Windows.h>
#include <mmsystem.h>

// The worker adapter needs metadata handles and the foobar2000 2.x batched
// metadb query. Prefer the SDK's lightweight umbrella to avoid pulling
// playlist, UI, OLE, title-format, and other main-thread-only APIs into this
// boundary.
#include <SDK/foobar2000-lite.h>

#include <cstddef>
#include <atomic>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

namespace samuel::library_visualizer {

struct RuntimeTrack {
    metadb_handle_ptr handle;
    std::wstring title;
    double length_seconds = 0.0;
};

struct RuntimeAlbum {
    std::uint64_t stable_token = 0;
    metadb_handle_ptr representative;
    std::vector<metadb_handle_ptr> tracks;
    // Display metadata is captured on the worker with the immutable library
    // snapshot. Paint and keyboard navigation never re-read file tags.
    std::vector<RuntimeTrack> track_rows;
};

struct RuntimeLibrary {
    std::uint64_t generation = 0;
    std::shared_ptr<const LibrarySnapshot> snapshot;
    std::vector<RuntimeAlbum> albums;
    std::unordered_map<std::uint64_t, std::size_t> token_to_runtime;
    // Constructed and completed on the same CPU worker as albums/snapshot,
    // then read through the immutable RuntimeLibrary published to the panel.
    RuntimeTrackIndex track_to_runtime;
    BuildReport report;
};

// The caller supplies the SDK handle-list snapshot acquired by get_all_items()
// on the main thread. Keeping that list intact avoids a second O(N) pointer
// copy on the UI thread. The CPU worker obtains one complete, DB-batched
// metadb_v2 record set; it never performs per-file metadata I/O or consults
// per-handle cache warmth. This function performs no library-manager or
// playlist-manager calls. A null return means cancellation or that the
// RuntimeLibrary object itself could not be allocated; malformed/incomplete
// metadata batches produce a non-null failed result.
std::shared_ptr<const RuntimeLibrary> build_runtime_library(
    const metadb_handle_list& handles,
    std::uint64_t generation,
    const std::atomic_bool* cancelled = nullptr) noexcept;

} // namespace samuel::library_visualizer
