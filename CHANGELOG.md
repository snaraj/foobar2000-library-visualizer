# Changelog

## 0.3.2 - artwork clarity and direct table control

- Added seven display-only Single Cover sizes: six smaller choices from 40% to
  90% plus the existing 100% maximum. The configured size changes only draw and
  hit-test geometry; artwork decoding, cache keys, render classes, and request
  budgets continue to use the established maximum target.
- Added bounded artwork-frame controls for border weight, cast-shadow depth,
  and border tone. CPU and Direct2D paths resolve the same constant-cost frame
  plan without effect surfaces or size-dependent paint work.
- Made adjacent visible album-table columns directly resizable from their
  header separators. One compact packed preference profile preserves hidden
  responsive-column preferences and commits without library, projection,
  background-media, artwork-generation, or timer work.
- Added one overflow-only title marquee. A hovered album/track title takes
  precedence; otherwise the visible highlighted album or focused expanded
  track owns it. It waits 800 ms by default, includes a direct 1.1-second
  preset, measures the conservative DirectWrite/GDI+ extent once per coalesced
  owner change, and invalidates only that row.
- Extended the append-only Default UI configuration: v8 appends Single Cover
  size and frame values; v9 appends the packed column-width profile and title
  title dwell. Versions 1-8 retain automatic legacy column geometry and the
  800 ms marquee default.
- Made Artwork blur endpoints exact. Zero percent returns before bitmap locking
  or working-vector allocation, 1-99% retains the bounded three-pass box blur,
  and 100% performs one bounded average-color diffusion that removes all
  spatial detail.
- Fixed Album artwork source activation when the SDK's optional `sourceData()`
  is absent. Stable render-class-0 resident identity is authoritative; encoded
  bytes are preferred and probed once per owner, while one settled bounded
  pixel capture supplies the worker fallback. Blur 0 directly reuses the exact
  resident bitmap and blur 100 uses its uniform mean.
- Prevented rapid-navigation blank Single Cover frames. The fixed 64 ms handoff
  now requests only the newest selected cover while palette and full prefetch
  remain on the 240 ms settled boundary. One same-library foreground cover may
  remain visible until the exact owner is resident; library changes and Mosaic
  presentation clear it immediately without adding decode or GPU-budget work.
- Flattened the selected-item context commands into root **Add selected...**,
  root **Play selected...**, then a separated root **foobar2000 actions...**
  launcher. Removed the **Media** flyout while retaining captured track/album
  targeting, direct queue/play utility behavior, command effect
  classification, and lazy native-action construction.
- Added one bounded full-client same-paint GPU retry only after an exact
  usable-to-unavailable device-domain transition. It adds no loop, timer,
  invalidation, work-budget change, or quality reduction; the full-quality CPU
  renderer remains the final path only when that retry also fails.
- Established retained-target size and contents before effective dirty-region
  selection. Initial, recreated, and resized targets now expand a partial
  invalidation to a complete client redraw, while stable same-size targets keep
  bounded partial work. Exact backdrop preflight still precedes bitmap/text
  preparation and `BeginDraw`; a failed forced-full attempt renders the
  original partial region through the full-quality CPU path and, when the
  original `BeginPaint` clip is partial, queues one full-client no-erase paint.
- Rejected every logically incomplete GPU scene through `end_frame(false)`.
  Direct2D still receives its matched `EndDraw`, then the complete target domain
  is discarded so partial scene content can never become the retained frame.
- Based exhausted-retry recovery on the original `BeginPaint` HDC clip. Only a
  simple full-client clip suppresses the queued no-erase recovery; complex or
  disjoint update regions remain partial and request complete recovery.
- Made non-stage paints perform zero custom-media selection, GPU admission, or
  drawing, preserving bounded browser-only repaint work during interaction.
- Made a newly committed nonempty projection hand normalized focus back to the
  authoritative selected row before follow, backdrop, and artwork scheduling,
  so cold start renders the first coherent album without repair input.
- Kept the full-width toolbar resize seam visually empty at every DPI and let
  paint/hit testing admit at most one clipped trailing row, removing the
  fractional black remainder without changing complete-row navigation.
- Preflighted the exact blur-0 backdrop identity immediately after bounded
  stage-art collection and before row collection, resource preparation, or
  `BeginDraw`. A rare identity/admission miss now enters the full-quality CPU
  path without first presenting a palette-only GPU frame or double-rendering
  the scene.
- Added production-linked recovery evidence that forces two successful
  same-paint retries and one exhausted retry. The exhausted case must render
  one sampled nonblank AntiAlias/HighQualityBicubic CPU frame with zero quality
  downgrades, then return to GPU presentation on the next frame.
- Released the retained encoded backdrop owner immediately when library,
  selection, album, or source authority is revoked. A failed shared
  animation/marquee `SetTimer` arm now receives at most one posted wake with a
  paint fallback; the recovery attempt cannot repost or loop, and the coherent
  frame remains visible.
- Hardened the standalone live-test installer: it refuses a running host,
  proves the resolved x64 destination remains under a non-reparse profile
  chain, rejects nested active x64 layouts, hash-verifies an exact existing-DLL
  backup, no-ops an identical installed hash, and verifies the replacement
  hash.
- Revalidated **80,210,519 deterministic policy assertions**, all **123**
  real-HWND GPU bridge/profile checks, all **18** 2/4/8-owner aggregate
  scalability checks, and the still/GIF/APNG/WebP/MP4 production media probes.
  The clean maximum-realistic profile reported 13 visible, 14 painted, and 142
  rendered rows; 25 resident thumbnails; 42 GPU cache entries/bitmap creates;
  0.012315 ms preparation and 1.32323 ms presentation p95; zero 120 Hz misses;
  and zero warmed uploads or allocations.
  The audited x64 package SHA-256 is
  `202894F2D82815BCB6B5C2A32119565A10DC6611EDEF6938738EB0BBD772F7C2`.


## 0.3.1 — direct search-surface sizing

- Made the full-width search surface 36 DIP by default and gave its top edge a
  direct up/down resize gesture. The normalized height is persisted as the sole
  append-only configuration-v7 field; v1–v6 payloads retain the 36-DIP default.
- Kept pointer-move preview O(1): clamped arithmetic updates cached preview state
  and coalesces a browser-only repaint on the existing non-restarting 16 ms
  frame boundary. Motion does not invalidate the artwork stage or start
  artwork, library, projection, background-media, cache-budget, or timer work.
- Release commits the final normalized height once and performs one artwork
  working-set refresh for the changed browser viewport. Rapid back-and-forth
  input therefore remains inside the existing virtualization and artwork caps.
- Kept search sizing as direct manipulation only; no context-menu command,
  numeric submenu, or second user-facing setting was added.

## 0.3.0 — focused artwork stage and direct layout control

- Reduced the current presentation surface to **Single Cover** and **Mosaic
  Wall**. Historical serialized presentation values still decode through a
  sparse compatibility map. Removed presentations and settings are no longer
  represented in runtime or user-facing configuration, shown, or executed;
  fixed codec-only bytes remain at their historical wire offsets.
- Added a direct draggable divider between the artwork stage and album browser.
  Its bounded preview scales the coherent cached bitmap, captures pointer input,
  and commits one normalized artwork-region percentage on release. It schedules
  one artwork-request recalculation, reuses an existing quantized bucket when
  possible, and never rebuilds the library/projection, restarts background media,
  changes cache budgets, or creates an input-driven timer storm.
- Made accepted selected-album artwork the default clean backdrop, drawn at full
  alpha with bounded **Tint**, **Artwork blur**, and **Glass strength** controls.
  Removed the
  decorative bars/bands and heavy border. Existing signature-routed static,
  animated, and video custom media remains available; an invalid explicit
  custom source now uses the clean fallback rather than changing source.
- Replaced the heavy artwork frame with bounded ambient/contact shadows, a
  minimal edge, a selected-cover halo, and selected-Mosaic lift. Mosaic keeps a
  stable visible window, advances by minimum whole rows, draws selection last,
  and hit-tests it
  first without adding a render class, decode path, or artwork-budget entry.
- Appended normalized Glass to configuration v6 while consuming and discarding
  historical wire slots that no longer represent user-facing settings. Added
  quoted-source and packaged ASCII/UTF-16 vocabulary audits so retired UI labels
  cannot return outside the preserved historical changelog.

## 0.2.27 — cancellable hydration and indexed GPU artwork

- Split the bounded Media Library snapshot into complete 4,096-handle
  `metadb_v2::queryMulti_` windows. Cancellation is checked between native
  calls and during source-order consumption; unavailable, duplicate, or
  out-of-range callbacks reject the generation instead of publishing a
  plausible partial album.
- Replaced linear row/artwork lookup and quadratic unique-bitmap preflight with
  one member-owned, fixed-storage frame index. Epoch reset performs no
  allocation, row/render-class keys remain distinct, shared bitmaps use one
  canonical revision per frame, and the existing 512-entry/CPU-fallback
  boundary is unchanged.
- Revalidated **72,080,085 deterministic policy assertions**, all **88**
  real-HWND GPU bridge/profile checks, and the still/GIF/APNG/animated-WebP/MP4
  production media probes. The representative 4K/120 hardware profile reported
  zero missed synthetic frames, about 0.94 ms p95 presentation, and zero
  post-warm-up bitmap uploads or resource allocations.
- Corrected clean-clone and GitHub Actions dependency restoration by using
  7-Zip for the LZMA-compressed SDK instead of the inbox Windows `tar.exe`.
  Version tags now rebuild and audit before attaching the installable component
  and checksum directly to a GitHub Release.

## 0.2.26 — direct queue access and release hardening

- Promoted **Add selected track/album to playback queue** to the first
  right-click command. **Media** now contains Play and the lazily constructed
  native foobar2000 action list, so the most frequent selected-item action is
  available without opening a submenu.
- Preserved the existing command ID, captured track-versus-album target, native
  playback-queue call, state-only effect classification, and all rendering,
  selection, artwork, and large-library work budgets. Added production-source
  guards that reject moving queue back under Media.
- Tightened package cleanup containment to a path-segment-aware repository
  boundary. The package audit extracts the archive, compares its DLL with the
  current build, verifies `SHA256SUMS.txt`, and reports a missing `tar.exe`
  prerequisite explicitly; release documentation now matches those automated
  guarantees.
- Revalidated **72,080,076 deterministic policy assertions**, **88 real-HWND
  GPU bridge/profile checks**, and the still/GIF/APNG/MP4 production media
  probes. The component remains a UI-only library viewer and registers no
  decoder, DSP, output, resampler, or audio-data processing service.

## 0.2.25 — consistent background-source grouping

- Moved the three mutually exclusive background sources and custom-media
  chooser into **Background → Source**. **Artwork blur** and **Artwork
  opacity** now appear once, directly under Background, and remain disabled
  until **Album artwork backdrop** is active.
- Preserved every command ID, persisted value, selected-album owner,
  invalidation effect, preparation worker, and renderer path. This release is
  menu-only; active radio and numeric selections retain their exact no-op
  behavior and all large-library work budgets remain unchanged.

## 0.2.24 — selected-album artwork backdrop and exact live configuration effects

- Added opt-in **Background → Source → Album artwork backdrop** while retaining
  the existing album-derived material as the default and the stored custom
  media source independently. Direct 0–100% blur and opacity presets default
  to 40% and 50%.
- Reused the authoritative encoded owner already accepted by render class 0
  for the selected cover. No second host-art request is made. A process-pinned,
  latest-only worker decodes, aspect-scales, and blurs a bounded derivative off
  paint: at most 64 MiB encoded, 16,384 pixels per source edge, 64 million
  source pixels, and a 768-pixel working edge.
- Keyed acceptance to exact library generation, selected-album generation,
  album identity, artwork-source identity, and blur. Scrolling and resize do
  not restart an unchanged selected album; initial, missing, failed, or stale
  owner work leaves the established album-derived material visible.
- Kept the last coherent same-album, same-encoded-owner derivative visible
  while a new blur is pending or hidden/deferred. Library, selection, album,
  and artwork-source identity reject that temporary handoff immediately on an
  authority change; failed/nonpending replacements return to album material.
- Classified normalized live configuration replacements before applying them.
  Identical settings now return without work; opacity-only changes invalidate
  the stage composition; blur-only changes reprepare from the already accepted
  owner without requesting media/artwork, changing the artwork budget,
  rebuilding the projection/library/layout, or altering a timer.
- Kept GPU and complete CPU rendering coherent, added maximum 4K,
  lightweight-static, and human-burst coverage, and removed the unused
  softened-background preparation path. The clean Release gate passes
  **72,080,076 deterministic policy assertions** plus **88 real-HWND GPU
  bridge/profile checks**.

## 0.2.23 — bounded selection handoff and native artwork frame

- Split navigation effects into immediate local identity, one bounded repaint
  per 16 ms frame, a fixed non-restarting 64 ms complete-album shared-selection
  handoff, and a trailing 240 ms palette/artwork settle. Continued input can no
  longer postpone every cross-component update, while heavy work still runs
  only for the final quiet target.
- Preserved the fixed 256-entry, stable-order album selection plan. Twenty
  inputs 150 ms apart now produce exactly twenty handoffs; 120 held inputs at
  8 ms produce fifteen handoffs; both sequences produce one heavy settle.
- Replaced the flat artwork outline with a DPI- and short-edge-bounded layered
  frame: offset depth, album-dark matte, palette glow, dark edge, selected
  accent, and directional highlight/depth. Tiny thumbnails suppress detail.
- Direct2D reuses the retained scene brush and CPU fallback reuses one
  panel-lifetime path plus cached brushes/pens; neither path creates frame
  bitmaps, textures, or frame resources during paint.
- Added hostile frame-geometry tests, deterministic fixed-deadline counters,
  production source guards, and Release profiles covering deliberate and held
  navigation.
- Verified the clean policy baseline at **72,080,028 assertions** plus
  **88 real-HWND GPU bridge/profile checks**.

## 0.2.22 — complete settled album selection

- Changed the focus-owned shared-selection handoff from one representative
  track to the selected album's complete existing sorted track list, allowing
  other selection-following panels to reconstruct the whole release.
- Kept navigation publication on the existing latest-wins 240 ms settled
  boundary; rapid row movement still updates local selection immediately
  without rebuilding and publishing a host handle list for every input.
- Added an allocation-free production selection plan that examines and
  publishes at most 256 tracks, preserves exact order, and skips invalid or
  duplicate handle identities.
- Added deterministic order, null, duplicate, empty, and upper-bound tests
  plus a Release-runner source guard that rejects representative-only or
  frame-commit publication regressions.
- Verified the clean Release gate with **72,073,586 policy assertions**,
  **88 real-HWND GPU bridge/profile checks**, all three performance profiles,
  and the complete production media fixture gate passing.

## 0.2.21 — native menu responsiveness

- Replaced the production foreground's full-size GDI+ scene raster and dirty
  `CopyFromMemory` upload with native Direct2D primitives and DirectWrite text.
  All five artwork presentations, transitions, toolbar/header, virtual album
  and track rows, scrollbar, and thumbnails now draw directly to the target.
  Decoded covers/media upload once into the bounded resident bitmap cache and
  subsequent navigation, scrolling, and animation frames transform/composite
  those identities without scene-layer uploads. The complete GDI+ renderer is
  retained only for Direct2D/device failure.
- Combined retained dirty contents with immediate Direct2D presentation. This
  prevents `EndDraw` refresh pacing from blocking foobar2000's UI thread while
  preserving clipped repaint correctness; adaptive-sync/window composition
  remains owned by Windows and the display driver.
- Added a target-generation token and a 32-entry DirectWrite format cache so a
  recreated target cannot reuse an obsolete brush. Any failed presentation
  drops the bridge target, bitmap cache, and native scene target resources for
  coherent recreation. Background request generations are also mixed into GPU
  bitmap revisions, preventing a retired GDI+ address from aliasing stale
  resident content if the allocator later reuses it.
- Deferred both panel creation and `on_library_initialized` enumeration through
  a distinct 1,100 ms cold-start debounce, so a large Media Library cannot
  delay the first paint or contend with earlier-starting visual components.
  Snapshot admission now also requires the SDK Media Library to report
  `is_initialized()`: add/remove/modify batches received during initialization
  remain folded into startup state and cannot preempt the startup deadline with
  an incomplete 280 ms enumeration. The timer callback rechecks readiness
  immediately before `get_all_items()`; once initialized, real mutations retain
  their independent responsive 280 ms debounce. The last complete
  library/projection/artwork generation remains visible throughout.
- Replaced zero-argument per-handle metadata-cache reads with one optimized
  `metadb_v2::queryMulti` database batch on the library worker. Cold sibling
  handles can no longer return dummy empty metadata and split a tagged release
  into one-track folder groups. Publication now requires exactly one usable
  callback record for every bounded source index, accepts arbitrary callback
  order, keeps valid empty records eligible for folder fallback, and retains the
  previous coherent generation if any record is unavailable, duplicated, or
  out of range.
- Replaced the synthetic single scene-bitmap performance profile with 12
  warm-up plus 120 measured 3840×2160 frames using the production 250,000-album
  layout, Mosaic covers, animated-media composition, native material,
  DirectWrite rows, and rapid selection/scroll changes. The gate reports
  preparation/presentation p50/p95/p99/max and explicit 120 Hz missed frames,
  while deterministically requiring zero post-warm-up bitmap uploads, bitmap
  allocations, target-resource allocations, and text-format allocations.
- The current Release run passes **72,073,323 deterministic policy
  assertions**, **88 real-HWND GPU checks**, and every production media fixture
  whose platform codec is available. GIF/APNG/MP4 are mandatory; WebP is
  explicitly conditional on the optional Windows WIC WebP codec.
  Its hardware 4K profile recorded zero missed 120 Hz frames, 1.20 ms
  presentation p95, and zero warmed uploads/resource allocations.
- Grouped the right-click UI into **Media**, **Browse**, **Appearance**,
  **Background**, **Maintenance**, and **Diagnostics**, with title-case labels,
  explicit Ascending/Descending radios, native radio/check semantics, and
  disabled inapplicable source/media actions.
- Replaced ambiguous numeric adjustments with direct bounded radio presets and
  current-value labels. Reselecting a current value returns without runtime
  work.
- Separated custom-background source state from choose/replace, preserved
  transactional stored-source reuse, and disabled motion for static media.
- Removed the catch-all post-command refresh. Play, queue, wrap, and
  diagnostics perform no rendering work; view/sort changes rebuild only the
  projection; appearance changes use command-specific stage/table/layout and
  artwork effects; library refresh uses the existing deferred path.
- Replaced eager native action-provider enumeration on every right-click with
  **Media → More foobar2000 actions...**. Selected track/album handles and the
  SDK context menu are collected and built only after that command is chosen.
- Moved command IDs, numeric ranges, item kinds, and visible group ownership
  into one typed production menu policy with compile-time uniqueness and
  disjoint-range checks. Added production-linked topology, lazy-native-action,
  and negative-work guards plus deterministic policy assertions.
- Kept explicit choose/replace actions refresh-capable even when the selected
  path is unchanged, so media overwritten in place can be reloaded. Exact
  no-op handling applies to state/radio selections, not explicit actions.

## 0.2.19 — recoverable retained GPU presentation

- Made library, search projection, and artwork scheduling visibility-aware.
  Hidden notifications now cancel/supersede active scans, retain the last
  coherent runtime, and collapse into one latest-state catch-up when the panel
  becomes visible instead of enumerating a 100k+ library off-screen.
- Capped timer-driven GIF/WIC presentation at 30 Hz with a 34 ms floor while
  preserving the source timeline. A delayed tick skips complete cycles in
  O(1), walks at most one frame table, uploads/invalidates only the final due
  frame, and dynamically returns the combined animation timer to 16 ms only
  while a navigation transition is active.
- The current Release gate passes **72,073,302 deterministic assertions** and
  **63 baseline real-HWND GPU bridge checks**, plus the production media
  fixtures.
- Made the dirty-rectangle Direct2D HWND target explicitly retain contents, so
  successive clipped paints preserve pixels outside the authoritative dirty
  region.
- Added a five-second hardware re-probe after transient software fallback.
  Failed probes keep the coherent software target and cache live; successful
  promotion starts a fresh hardware target-resource domain.
- Treat `CreateBitmap` and `CopyFromMemory` failures before `BeginDraw` as
  target-domain failures, releasing the target, brushes, effects, and cached
  bitmaps together before coherent recreation.
- Added production-linked failure injection, hidden-HWND fallback/promotion,
  retained partial-draw, upload-failure, and recovery checks, plus source
  guards for the presentation and resource-domain contracts.
- Added three repeatable, counter-based Direct2D performance profiles without
  changing component identity: maximum-realistic 4K media/Mosaic plus
  250,000-album virtualization, lightweight static/idle, and human burst
  navigation/source replacement. The Release runner now requires all three
  machine-readable profile records and uses no wall-clock-only threshold.

## 0.2.18 — renderer allocation snapshot

- Extended the manual, redacted Console snapshot with bounded GPU cache count,
  bitmap create/allocation count, same-size update count, and cumulative
  uploaded bytes using the bridge's existing fixed-size statistics.
- Kept backend transitions on the separate fixed-memory, rate-limited
  `renderer-backend` event; a manual snapshot neither consumes that event nor
  triggers repaint, decoding, library work, or renderer recreation.
- Added a source regression gate for every snapshot field and for separation
  from automatic events. The four policy suites remain at **72,073,293
  deterministic assertions**, the real-HWND bridge at **50 checks**, and the
  production media gate remains mandatory.

## 0.2.17 — preflighted GPU frames and lazy CPU fallback

- Added a two-phase Direct2D contract: the target, clear brush, complete unique
  source-bitmap working set, uploads, and optional compatible surface are
  prepared before `BeginDraw`; draw calls are now upload-free.
- Guarded each frame's aggregate unique bitmap count and bytes under the same
  512-entry/256 MiB limits as the LRU cache. Oversized combinations fail
  coherently without alternating eviction/re-upload churn.
- Discarded the complete target resource domain after every failed `EndDraw`,
  including unexpected Direct2D state failures, then verified coherent
  recreation on a real hidden HWND.
- Stopped eagerly allocating the duplicate full-size legacy CPU backbuffer.
  It is requested outside paint only after Direct2D fails and retired after
  hardware presentation recovers.
- Added a dedicated fixed-memory, rate-limited `renderer-backend` Console
  diagnostic event. The four policy suites pass **72,073,293 deterministic
  assertions**, the hardware bridge passes **50 checks**, and the production
  media gate remains mandatory.

## 0.2.16 — hardware-first retained composition

- Added an explicit hardware Direct2D window target with software Direct2D and
  complete CPU-renderer fallbacks. Device loss releases the target, brushes,
  effects, and bitmap cache as one resource domain.
- Split presentation into a stable stage/table/chrome layer and temporal
  still/GIF/WIC/video media. Animation-only invalidation now scales and
  composites the prepared frame on Direct2D without redrawing unchanged
  panel content.
- Preserved the existing staged Library dirty-paint plan end to end.
  Same-size stable-layer mutations use dirty `CopyFromMemory` uploads; unchanged
  revisions hit the GPU cache, obsolete video identities are discarded, and
  all retained GPU bitmaps remain under 512-entry/256 MiB limits.
- Kept Media Foundation DXVA enabled while preserving decoder and renderer CPU
  fallbacks. Console snapshots now expose hardware/software/unavailable
  renderer state with no per-frame logging.
- Added a real HWND hardware smoke/reuse executable with **24 checks**, plus
  source guards for fallback order, bounded reuse, DXVA, media-only
  invalidation, and absence of GDI interop. The four policy suites retain their
  **72,073,291 deterministic assertions** and the production media gate remains
  mandatory.

## 0.2.15 — settled rapid navigation

- Made every album/track selection authoritative on the input path while
  presenting its bounded row/stage update on one 16 ms frame commit. Removed
  the duplicate immediate row invalidation that previously preceded the same
  deferred repaint.
- Expanded the navigation burst policy to a 240 ms trailing quiet window.
  A second input received during an active transition snaps to the latest
  target; subsequent ~150 ms inputs cannot restart the configured 360 ms
  transition.
- Moved palette extraction, artwork-request recalculation, and shared-selection
  handoff to one latest-target settled commit. Twenty actions over three
  seconds therefore retain all twenty local selection mutations while
  performing derived heavy work only once after input becomes quiet.
- Added an explicit full-viewport dirty effect for virtual-origin changes and
  routed expanded-track and wheel focus movement through the same frame/settle
  transaction.
- Added deterministic 150 ms cadence, transition-retarget, settled-effect, and
  source-guard coverage. The Release suites pass **72,073,291 deterministic
  assertions**, including **96 interaction-performance assertions**.

## 0.2.14 — burst-resistant media and bounded diagnostics

- Moved custom-media signature routing and raster preparation off the window
  thread onto a process-pinned, two-worker lane with a bounded latest-first
  queue. Each completion is generation- and window-epoch checked; the current
  GIF or video remains active until a complete raster or first video poster is
  ready for an O(1) swap.
- Replaced noncancelable Media Foundation work on host tasks with a
  process-pinned two-session decoder. Resolver, sample, and cancellation waits
  have deadlines; a hostile codec is quarantined on its original MTA and
  permanently consumes its bounded slot instead of hanging foobar2000
  shutdown. Reduced motion decodes exactly one coherent poster.
- Added tokenless recovery when a frame/completion `PostMessage` fails,
  worker-side frame construction and retirement, an 80 ms resize debounce,
  retained backbuffer capacity reuse, and allocation-free row labels in paint.
- Removed the synchronous Media Foundation capability probe. Authoritative
  video signatures use the bounded decoder; unknown inputs receive only the
  off-thread bounded WIC path and otherwise fail closed.
- Kept rapid artwork input presentation-first: view-only generation changes
  retain useful in-flight work, visible requests displace the oldest stale or
  speculative entry at the 96-request cap, and speculative requests never
  displace presentation work.
- Added persisted, default-off **Diagnostics → Console diagnostics** and a
  manual redacted snapshot. Automatic output uses only foobar2000's in-memory
  Console, a four-record burst, one-token-per-five-second refill, ten-second
  duplicate coalescing, fixed-size counters, and allowlisted non-sensitive
  state; it never writes diagnostic files or logs paths, tags, artwork, or
  media contents.
- Hardened low-memory `noexcept` paths and configuration publication so
  allocation failure cannot terminate foobar2000.
- Passed **72,073,245 deterministic assertions**, the production media fixture
  gate, clean x64 SDK component build, and package audit.

## 0.2.13 — nonblocking media teardown

- Moved Media Foundation video sessions from a panel-owned `std::thread` to
  foobar2000's host-managed task pool. Decode callbacks and frames retain only
  reference-counted session state.
- Made `LoopingVideoBackground::stop()` signal-only: it revokes the HWND,
  requests cancellation, wakes the worker, and returns without a timed wait,
  join, or detach on the window thread.
- Prepared each immutable video frame's GDI+ bitmap on the decoder worker and
  returned replaced UI frames to worker-owned retirement slots. Animated paint
  no longer constructs a bitmap wrapper or frees its decoded pixel buffer.
- Replaced panel-scoped GDI+ shutdown with the SDK process-lifetime initializer
  so nonblocking host-managed cleanup cannot outlive graphics services.
- Moved retained panel-surface allocation to creation/resize handling.
  `WM_PAINT` now either updates a prepared coherent buffer or renders directly;
  it never allocates the 4K backbuffer.
- Removed the obsolete 150 ms join timeout and permanent DLL-pinning path.
  Resolver/read cancellation completion is now owned entirely by the worker.
- Added source contracts that reject panel-owned blocking video teardown,
  paint-time video/backbuffer construction, and a production media-fixture
  assertion that stop returns within 100 ms.
- Passed **71,953,475 deterministic assertions**, the production media fixture
  gate, clean x64 SDK component build, and package audit.

## 0.2.12 — recoverable asynchronous delivery

- Added a bounded, process-tokened window bridge for completed library and
  projection jobs. An exception from `fb2k::inMainThread()` now parks the
  immutable completion and wakes the owner instead of leaving its running flag
  latched forever.
- Retired successfully posted completions on a CPU worker when their panel
  bridge/window generation has expired, and retired stale/failed completions
  the same way, avoiding large runtime/projection destruction in the
  main-thread callback.
- Converted artwork receiver/notification post failures into a worker-safe
  failure-mailbox signal. Only the window thread clears the bounded pending
  set, retries the current visible generation, and repaints a resident cache
  hit whose notification was lost.
- Guarded artwork completion execution inside the SDK's `noexcept`
  main-thread wrapper, so an allocation or callback failure enters the same
  bounded recovery path rather than terminating foobar2000.
- Removed the two remaining project-listed album activation/keyboard policy
  headers after confirming that neither had a production or test caller.
- Passed **71,953,475 deterministic assertions**, the production media fixture
  gate, clean x64 SDK component build, and package audit.

## 0.2.11 — latest-wins projection and exact artwork work

- Moved initial publication, debounced search, and explicit view/sort
  projection queries plus stable-token maps onto one cancellable CPU job.
  Requests coalesce to the latest generation; a stale, cancelled, incomplete,
  or failed query cannot replace the prior coherent runtime/view.
- Removed the extra UI-thread copy after `get_all_items()`: the captured SDK
  handle list moves directly to the library worker. Runtime, projection, and
  token-map state now publish together and retire together off-thread.
- Added cancellation checkpoints to query/map scans, all six snapshot merge
  sorts, runtime group sort comparisons, and bounded per-release track sorts.
  Window destruction expires the callback bridge, clears restart state, bumps
  generations, and prevents cancelled completions from restarting work.
- Made retained partial paint palette-correct: every selected-palette clear or
  replacement invalidates the stage, toolbar, and bounded row viewport that
  consume it.
- Sized stage artwork from the maximum cover actually rendered by Spotlight,
  Binder, Flow, Shelf, or Mosaic. At the tested 3840x1080 Mosaic geometry the
  decode bucket falls from a full-stage 1536 pixels to a cell-sized 512
  pixels; disabled thumbnails submit no table-art requests.
- Aligned artwork-cache floors with configuration at 16 MiB and 8 entries,
  replaced repeated victim rescans with one deterministic LRU trim plan, and
  advanced/cancelled artwork generations even when the new projection is
  empty.
- Removed unused request-window, request-priority, queue-admission, synchronous
  search-rollback, RECT conversion, timer-state, and redundant deferred
  track-repaint paths.
- Passed **71,953,465 deterministic assertions**, the production media fixture
  gate, clean x64 SDK component build, and package audit.

## 0.2.10 — dirty-region rendering and burst cancellation

- Propagated `WM_PAINT`'s dirty rectangle through renderer-region dispatch,
  row enumeration, retained-buffer updates, and the final blit. Row-only
  invalidations no longer redraw the stage, toolbar, header, or full 4K
  surface, while full invalidations still produce one coherent frame.
- Reused the retained backbuffer across background frames and restricted
  animation/background/artwork completion invalidation to the affected stage
  or visible album row.
- Prevented held-key auto-repeat from restarting transitions indefinitely:
  the first isolated step may animate, while a continuing burst applies every
  authoritative selection without animation until the input becomes quiet.
- Cancelled superseded library workers at production checkpoints, kept their
  completion lifecycle coherent, and retired old runtime/projection/map
  storage on a CPU worker.
- Submitted visible stage and owner-data viewport artwork before speculative
  prefetch/overscan work, cleared stale pending operations on generation
  changes, and retained visible notification when requests coalesce.
- Added a constant-time artwork-cache admission path whenever no eviction is
  required, reserving LRU view construction and sorting for actual pressure.
- Removed four proven write-only panel state fields and added production-shared
  Release regressions for 4K one-row paint plans, burst animation gating,
  snapshot cancellation, and cache admission.
- Passed **72,073,859 deterministic assertions**, the production media fixture
  gate, the clean x64 SDK component build, and package audit.

## 0.2.9 — frame-bounded navigation and coherent filter clearing

- Kept every rapid `Up`/`Down` input authoritative and immediately updated the
  selected album or track, while coalescing palette recomputation, artwork
  scheduling, shared-selection handoff, and broader repaint work to at most
  one 16 ms frame.
- Kept viewport reveal synchronous, invalidated only old/new row bands while
  the virtual origin is stable, and invalidated the bounded row viewport when
  the origin moves so rapid navigation cannot leave stale rows.
- Made every transition to an empty query restore the full library projection
  immediately. Final-character `Backspace`, `Ctrl+A` then `Delete`, and `Esc`
  retain a valid anchor and expanded-album state instead of leaving stale
  filtered rows. A failed rebuild restores the prior coherent query, and a
  failed debounce timer applies the pending search synchronously.
- Passed the deterministic policy suites and the production
  still/GIF/APNG/WebP/MP4 decoder and loop fixtures.

## 0.2.8 — worker-built playback lookup

- Moved the bounded track-to-album playback/follow lookup into the cancellable
  CPU-worker build. The UI publication callback no longer walks or hashes up
  to one million retained track handles.
- Published the lookup only as part of the immutable, generation-matched
  runtime library. Partial, failed, cancelled, and stale indexes retain the
  previous coherent panel state.
- Added a deterministic one-million-entry lookup stress test with sampled
  constant-time resolution, duplicate identity policy, incomplete-build
  rejection, discard behavior, and stale-generation rejection.
- Passed **72,073,813 deterministic policy assertions** and the production
  still/GIF/APNG/WebP/MP4 decoder and loop fixtures.

## 0.2.7 — continuous keyboard drilldown

- Changed repeated `Right` inside an expanded album to collapse that group and
  advance to the next album; the final album respects the existing wrap
  setting. `Left` still collapses first, then backtracks on the next press.
- Added direct track queueing with `Shift+Enter` and renamed the focused-track
  top-level context action to **Queue selected track next**. Plain `Enter`
  remains playback.
- Added a subtle album-derived rail to every expanded track row, a stronger
  focused rail, and Semibold track titles so album and track navigation remain
  distinct without increasing row work.
- Added deterministic 50,000-step rapid traversal, viewport reveal,
  hostile-count, boundary, wrap, and modified-key tests.
- Passed **71,072,801 deterministic policy assertions** and the production
  still/GIF/APNG/WebP/MP4 decoder and loop fixtures.

## 0.2.6 — codec-aware byte routing

- Added TIFF and HEIF-family still-image routing, including compatible-brand
  AVIF/HEIC detection before generic ISO-BMFF video routing.
- Added bounded WIC-first and Media-Foundation-video-second probes for unknown
  signatures, preserving suffix independence and fail-closed behavior.
- Raised serialized configuration and background-path bounds to retain valid
  Windows extended-length paths.
- Added deterministic brand, fallback-order, and maximum-path round trips.
  The three policy suites pass **70,922,570 assertions**, and the production
  corpus gate passes ten GIF-family, three animated WIC, and two looping MP4
  fixtures.

## 0.2.5 — coherent drilldown and signature-routed media

- Counted, painted, and hit-tested only complete table rows, preventing the
  final album or track from being clipped beneath the fixed search toolbar.
- Re-anchored expanded albums so their header and the largest useful track
  window remain visible, including near the end of the library; wheel and
  keyboard focus now stay coherent in the same virtual-row coordinate system.
- Added distinct album-derived styling for expanded headers and focused tracks,
  brighter/larger bounded table typography, Unicode-surrogate repair, font
  fallback, and single-line ellipsis for hostile or symbol-heavy metadata.
- Added direct bounded numeric menus and native foobar2000 media-item context
  actions alongside the component's focused-track/album playback queue action.
- Routed optional still, animated, and video backgrounds by bounded file
  signature rather than extension, preserving the last coherent frame and the
  album-derived fallback.
- Reclaimed 85% of Spotlight-only surplus trailing stage space so the table
  rises closer to the artwork without shrinking the cover.
- Passed **70,922,566 deterministic policy assertions**, the self-contained
  production still/GIF/APNG/WebP/MP4 gate, and a supplied corpus of ten
  GIF/disguised-GIF files, three animated WebP files, and two looping MP4s.

## 0.2.4 — bounded optional stage media

- Added an optional local PNG, JPEG, BMP, or GIF stage backdrop while retaining
  the album-derived material as the default and failure fallback.
- Kept album artwork and all five presentation modes above the backdrop; custom
  media cannot replace the focal cover.
- Added bounded decode admission (64 MiB encoded, 8,192-pixel dimensions,
  256 frames, and 128 MiB retained) plus cached, memory-only paint/timer paths.
- Added album-palette tint, readability scrim, fixed-cost vignette, and a
  reduced-motion first-frame mode.
- Extended the append-only configuration to v3 while preserving v1 and v2
  payload decoding and hostile/truncated-input rejection.
- Passed **70,923,650 deterministic assertions**, compiled the native x64
  component against the pinned SDK, and produced an audited one-DLL package.

## 0.2.3 — virtual album drilldown

- Added an O(1) inline album drilldown: `Right` expands the selected album,
  `Up`/`Down` moves through its bounded tracks, `Enter` starts playback at the
  focused track, and `Left` collapses while restoring album-row focus.
- Captured track title and duration metadata in the immutable background-built
  runtime snapshot; paint and keyboard navigation never re-read file tags.
- Kept one virtual row coordinate system across painting, hit testing, wheel
  scrolling, reveal, scrollbar geometry, and bounded artwork requests.
- Added context actions that truthfully play or enqueue the focused track or
  selected album through foobar2000's native playback queue.
- Added deterministic boundary coverage for repeated `Left`/`Right`, empty
  albums, focus restoration, track limits, and 250,000-album mapping.
- Passed **70,923,527 deterministic assertions** and compiled the native x64
  component against the pinned foobar2000 SDK using MSVC v143.

## 0.2.2 — compact browser polish

- Reclaimed 65% of excess width-limited Spotlight trailing space so the album
  table rises substantially in tall panels without shrinking or moving the
  cover, changing alternate presentations, or discarding configured padding.
- Increased browser typography by roughly 6–8% and brightened primary,
  secondary, and column-header tones while retaining Segoe UI Semibold,
  ClearType, row-height bounds, and virtualized rendering.
- Made the empty search field icon-only; typed queries continue to use the
  existing loose, case/diacritic-insensitive indexed matching across artist,
  album, year, genre, and folder.
- Replaced the flat two-stop stage wash with a restrained album-derived
  material stack (diagonal base, soft palette glow, fixed-count satin lines,
  and edge falloff) rendered inside the existing flicker-free back buffer.
- Added deterministic artwork-cap, icon-only search, resize/reveal, tiny-client,
  hostile-input, and high-DPI regression coverage.

## 0.2.1 — visual-test patch

- Top-biased focal artwork by a DPI-aware, stage-bounded 8-DIP inset in all
  five presentations, keeping rendered and clickable cover geometry aligned.
- Added bounded 10% row breathing room plus brighter Segoe UI Semibold
  treatment for rows, headers, and the full-width search field.
- Made shared-selection publication focus-owned and republish the highlighted
  album when the panel acquires focus, so foobar2000/browser-following panels
  synchronize without an extra row change.
- Added exhaustive selection-handoff truth-table tests and production-linked
  visual-style coverage from zero/tiny clients through 16K-class surfaces at
  50–400% DPI, including hostile numeric inputs.
- Passed **70,878,780 deterministic assertions**: 67,012,833 responsive
  layout/style, 3,616,467 artwork-cache, and 249,480 core assertions.
- Compiled and packaged the native x64 panel with MSVC v143 `/W4 /WX` against
  the pinned foobar2000 SDK and WTL dependency set.

## 0.2.0 — visual-test release

- Removed duplicate title, artist, year, track-count, and presentation labels
  from the artwork stage; an unselected or empty stage is now completely
  blank.
- Replaced the toolbar grouping selector with one full-width search field;
  grouping remains available from the right-click menu.
- Added a persisted, bounded 0–96 DIP cover-to-table gap with v1 configuration
  compatibility.
- Added case- and common-Latin-diacritic-insensitive indexed search across
  artist, album, year, genre, and folder metadata.
- Coalesced rapid artwork-request recalculation to one 16 ms timer tick to keep
  wheel, resize, and selection bursts from synchronously flooding the cache.
- Standardized visible UI copy as clean UTF-8/ASCII-safe text and moved the
  panel to Segoe UI with ClearType rendering.
- Passed **67,006,557 layout assertions** plus **249,470 core assertions**,
  including tiny-to-16K clients, 50–400% DPI, hostile settings, a 100,000-album
  library, stable virtualization, and diacritic-insensitive multi-field search.
- Compiled the native panel translation unit with MSVC v143 `/W4 /WX` against
  the pinned foobar2000 SDK and WTL dependency set.

## 0.1.0 — release candidate

- Created the native x64 Default UI component workspace.
- Added a bounded immutable album snapshot for up to 250,000 albums.
- Added six precomputed view orders and allocation-bounded search/filter
  results.
- Added virtual row, surface, artwork-cache, and prefetch policies.
- Added Single Cover, CD Binder Flip, Cover Flow, Shelf, and Mosaic Wall state
  models.
- Added typed append-only v1 configuration and a hostile-input-safe codec.
- Added the live Default UI panel with virtualized rows, asynchronous artwork,
  five directly interactive cover presentations, search, shared-selection and
  now-playing follow modes, playback activation, and foobar2000 shortcut
  forwarding.
- Added cooperative worker cancellation, shutdown guarding, bounded artwork
  caching, DPI-correct surfaces, high-resolution wheel accumulation, and
  allocation-failure fallbacks that retain the last coherent library view.
- Added **67,915,427 deterministic assertions** across the core model,
  artwork-cache policy, and responsive live-layout policy, including a
  100,000-album model and hostile window/configuration inputs.
- Added a clean x64 build/package/audit pipeline that compares the packaged DLL
  with the build output, validates dependencies and exports, and verifies
  `SHA256SUMS.txt`.
