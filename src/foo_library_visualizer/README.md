# Component integration layer

This directory registers and paints the native Default UI element. Keep SDK
callbacks thin and move dependency-free state/policy into `../shared`.

The live element integrates:

- `LibrarySnapshot::build()` on a worker;
- a cancellable, latest-wins immutable `ProjectionBundle` containing complete
  `LibraryQuery` results and stable-token maps;
- `SelectionFollowMode` for selection/now-playing sources;
- `render_mode_state` for the five artwork presentations;
- `LibraryConfiguration` version 5 for persisted settings, including the
  cover-to-table gap, bounded optional background-media configuration, and
  default-off Console diagnostics plus album-art blur/opacity.

Never enumerate or sort the Media Library, perform text folding, decode
artwork, or allocate an unbounded bitmap inside paint.

The component DLL is `foo_library_visualizer.dll`. The reserved Default UI
element identity is defined once in `../shared/component_identity.h`.

The panel additionally owns:

- a cooperative, shutdown-guarded library-index worker;
- a non-restarting 1,100 ms creation/library-initialized timer separated from
  the 280 ms post-initialization Media Library mutation debounce, with
  `is_initialized()` admission and timer-delivery checks that keep early item
  batches from publishing a partial album/artwork generation;
- optimized `metadb_v2::queryMulti` metadata windows of at most 4,096 handles,
  with cancellation between windows and indexed, complete callback coverage
  before any runtime snapshot can publish;
- a one-job projection worker for initial publication, search, view, and sort;
- a bounded, token-checked fallback bridge that recovers failed main-thread
  delivery without repeating completed library/projection work;
- allocation-safe track-to-album and projection-token lookups;
- a bounded asynchronous artwork cache with DPI-normalized request buckets;
- a hardware-first Direct2D/DirectWrite scene with resident cover/media
  bitmaps, bounded target/text resources, retained immediate dirty
  presentation, and a lazy pixel-exact GDI+ fallback buffer/font cache;
- a process-pinned, two-slot raw video scheduler whose signal-only stop path
  never waits on the panel thread, applies open/sample/cancel deadlines,
  quarantines a hostile codec on its original MTA, prepares immutable draw
  resources on its worker, retires old frames off-thread, and revokes HWND
  delivery before teardown;
- allocation-free stage hit testing for every visible cover in all five modes;
- edit-like search routing that never leaks typed characters into foobar2000
  global shortcuts.
- a signature-routed, cached optional media backdrop whose decoders never run
  from paint;
- a fixed-memory, rate-limited, duplicate-coalescing Console diagnostic policy
  that is off by default, writes no files, and exposes no paths, tags, media
  contents, URLs, or credentials;
- a single O(1) visual-row coordinate system for album headers, expanded
  tracks, keyboard focus, hit testing, wheel reveal, and complete-row clipping;
- native foobar2000 context actions scoped to the focused track or selected
  album, with direct playback-queue access as the first root command and lazy
  construction of the broader SDK action list.
- dependency-free horizontal drilldown transitions: repeated `Right` collapses
  and advances, `Left` collapses before backtracking, and `Shift+Enter` queues
  only a valid focused track.

Keep hit geometry synchronized with paint geometry. New user-facing behavior
should first be expressed as a bounded policy under `../shared` when it can be
made SDK-independent, then covered by deterministic tests.

See the repository `README.md`, `docs/architecture.md`, and
`docs/testing-and-release.md` for installation, architecture, and release
gates.
