# Component integration layer

This directory registers and paints the native Default UI element. Keep SDK
callbacks thin and move dependency-free state/policy into `../shared`.

The live element integrates:

- `LibrarySnapshot::build()` on a worker;
- a cancellable, latest-wins immutable `ProjectionBundle` containing complete
  `LibraryQuery` results and stable-token maps;
- `SelectionFollowMode` for selection/now-playing sources;
- `render_mode_state` for Single Cover and Mosaic Wall;
- `LibraryConfiguration` version 9 for append-only persisted settings,
  including the draggable artwork/table split, bounded custom background-media
  configuration, default-off Console diagnostics, album-art blur, Glass, and
  the normalized 36-DIP search-surface height.
  Version 8 appends seven Single Cover display sizes and bounded border,
  shadow, and tone controls. Version 9 appends one packed five-column width
  profile and the title-scroll dwell; earlier payloads preserve legacy
  automatic columns and receive the 800 ms default.
  Historical presentation values remain decodable and normalize to Single Cover
  except raw Mosaic, which remains Mosaic Wall. Retired transition and opacity
  slots are consumed only by the codec and discarded at the configuration
  boundary.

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
- optimized `metadb_v2::queryMulti_` metadata windows of at most 4,096 handles,
  with cancellation between windows and indexed, complete callback coverage
  before any runtime snapshot can publish;
- a one-job projection worker for initial publication, search, view, and sort;
- a nonempty projection commit that hands normalized focus back to the
  authoritative selected row before follow, backdrop sync, and artwork
  scheduling, so cold start needs no repair input;
- a bounded, token-checked fallback bridge that recovers failed main-thread
  delivery without repeating completed library/projection work;
- allocation-safe track-to-album and projection-token lookups;
- a bounded asynchronous artwork cache with DPI-normalized request buckets;
- a fixed 64 ms selected-only artwork request paired with the existing complete
  album handoff, while palette and full prefetch remain trailing-settled at
  240 ms; Single Cover may retain one same-library render-class-0 owner until
  the exact image is resident, but library change and Mosaic clear it;
- a hardware-first Direct2D/DirectWrite scene with resident cover/media
  bitmaps, bounded target/text resources, retained immediate dirty
  presentation, and a lazy pixel-exact GDI+ fallback buffer/font cache;
- retained-target completion after exact backdrop preflight: preparation fixes
  target size/retention before effective dirty selection, promotes partial work
  to the full client for initial/recreated/resized targets, and preserves the
  bounded region for a stable target. Bitmap/text preparation and `BeginDraw`
  remain later; a failed forced-full GPU attempt receives a full-quality
  partial CPU render, and the original `BeginPaint` clip queues full no-erase
  recovery unless it was a simple full-client clip. `end_frame(false)` balances
  `EndDraw` then discards the target domain for any incomplete logical scene;
- zero custom-media selection, GPU admission, cache mutation, or draw work when
  the paint plan excludes the stage;
- a process-pinned, two-slot raw video scheduler whose signal-only stop path
  never waits on the panel thread, applies open/sample/cancel deadlines,
  quarantines a hostile codec on its original MTA, prepares immutable draw
  resources on its worker, retires old frames off-thread, and revokes HWND
  delivery before teardown;
- allocation-free stage hit testing for both presentations, with Mosaic's
  selected cell resolved first;
- a bounded, direct-manipulation stage/table splitter whose pointer moves
  coalesce full-layout previews from coherent cached art; release commits one
  normalized artwork-region percentage and schedules one artwork-request
  recalculation, reusing an existing quantized bucket when possible;
- a full-width search surface with a 36-DIP default and direct top-edge sizing;
  its invisible full-width hit seam uses actual DPI-scaled pixel clearance, so
  the field cannot overlap it. Complete-row capacity owns navigation/reveal;
  paint and hit testing may add at most one clipped trailing row after a
  complete row fits. O(1) pointer preview coalesces browser-only repaint on
  the non-restarting 16 ms frame boundary; release commits once and refreshes
  the bounded artwork working set once, with no duplicate menu setting;
- adjacent visible-column resizing through header separators, backed by one
  normalized packed profile and DPI minimums; responsive hiding preserves the
  stored preferences and drag/commit performs table-only work;
- one overflow-only title marquee. A hovered album or expanded-track title has
  precedence; otherwise the visible highlighted album or focused track owns
  it. The default dwell is 800 ms, direct choices include 1,100 ms, owner
  acquisition coalesces outside paint and stores the maximum of one DirectWrite
  and one GDI+ extent for Unicode/backend consistency. Motion uses the existing
  animation timer, and only the owning virtual row is invalidated;
- seven display-only Single Cover sizes whose 100% maximum remains the artwork
  decode/cache target, plus border-weight, cast-shadow, and border-tone controls
  resolved through one fixed-cost CPU/GPU frame plan;
- edit-like search routing that never leaks typed characters into foobar2000
  global shortcuts;
- a clean selected-album artwork backdrop authorized by the accepted class-0
  resident's stable admission token. Optional `sourceData()` is probed once per
  token and is preferred, not authoritative. Blur 0 reuses the existing GPU
  entry only after exact identity validation immediately after stage collection
  and before row/resource preparation or `BeginDraw`; a miss reaches one full-
  quality CPU render with no partial GPU presentation or double render. Blur
  100 uses the accepted palette mean and prepares no derivative.
  Blur 1-99 may take exactly one settled/explicit, at-most-2,048-edge PArgb copy
  when encoded bytes are absent or fail, then perform all scale/blur work at an
  at-most-768 edge on the latest-only worker. Encoded failure gets one pixel
  retry; the path cannot loop, re-request host artwork, decode in paint, or add
  another artwork/GPU identity. Bounded Tint/Glass composition and signature-
  routed cached custom media remain independent of the narrower foreground-
  cover retention rule;
- a fixed-memory, rate-limited, duplicate-coalescing Console diagnostic policy
  that is off by default, writes no files, and exposes no paths, tags, media
  contents, URLs, or credentials;
- a single O(1) visual-row coordinate system for album headers, expanded
  tracks, keyboard focus, hit testing, wheel reveal, and complete-row clipping;
- native foobar2000 context actions scoped to the focused track or selected
  album, with root Add followed by root Play, then a separator and root
  `foobar2000 actions...`; the broader SDK action list remains lazy and no
  Media flyout is created;
- dependency-free horizontal drilldown transitions: repeated `Right` collapses
  and advances, `Left` collapses before backtracking, and `Shift+Enter` queues
  only a valid focused track.

Keep hit geometry synchronized with paint geometry. New user-facing behavior
should first be expressed as a bounded policy under `../shared` when it can be
made SDK-independent, then covered by deterministic tests.

See the repository `README.md`, `docs/architecture.md`, and
`docs/testing-and-release.md` for installation, architecture, and release
gates.
