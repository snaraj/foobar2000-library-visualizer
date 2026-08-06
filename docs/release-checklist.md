# Release checklist

## Automated release gate

- [x] A clean 0.3.2 `Release|x64` rebuild succeeds
- [x] All five current policy-suite counts and their clean total are recorded
- [x] All policy suites build with `/W4 /WX`; all 123 GPU bridge/profile checks
  and all three named performance profiles pass
- [x] The clean maximum-realistic record reports 13 complete-visible, 14
  painted, and 142 rendered rows; 25 resident thumbnails; 42 GPU cache
  entries/bitmap creates; 0.012315 ms prepare p95; 1.32323 ms present p95; zero
  120 Hz misses; and zero warmed uploads or allocations
- [x] All 18 aggregate multi-panel checks and strict 2/4/8-owner records pass
- [x] Production still/GIF/APNG/optional-WebP/MP4 fixtures pass
- [x] Package contains only `x64/foo_library_visualizer.dll`
- [x] Package DLL hash equals the audited build DLL
- [x] The test installer refuses a running host, proves profile/component/backup
  containment, rejects every reparse chain and nested active x64 layout,
  hash-verifies the exact existing-DLL backup, no-ops identical installs, and
  hash-verifies the replacement
- [x] `SHA256SUMS.txt` matches the final `.fb2k-component`
- [x] `foobar2000_get_interface` is exported
- [x] No unexpected runtime dependency is present
- [x] The packaged DLL retains high-entropy ASLR, dynamic base, DEP, and a
  compiler security cookie
- [x] Version is `0.3.2` in component metadata and changelog
- [x] Quoted-source plus packaged ASCII/UTF-16 UI-string audits reject retired
  current-facing presentation/settings labels while preserving historical
  changelog facts
- [x] The tag workflow emits GitHub build-provenance attestations for the
  audited component and checksum manifest and never clobbers release assets
- [x] Every tracked binary media fixture has recorded source, generator,
  redistribution license, and hash, or has been replaced by a reproducibly
  generated repository-owned fixture
- [ ] A protected code-signing identity signs the packaged DLL and its
  Authenticode signature verifies before public stable release

## Identity and compatibility

- [x] Component DLL name, project GUID, and Default UI element GUID are unchanged
- [x] Existing v1–v8 configuration payloads decode; historical presentation and
  composition slots are consumed but cannot reappear as user-facing settings
- [x] v6 appends normalized Glass without reordering or repurposing prior bytes
- [x] v7 appends normalized search-surface height with a 36-DIP default; v1–v6
  payloads migrate without shifting or repurposing earlier bytes
- [x] v8 appends seven normalized Single Cover sizes and bounded border-weight,
  cast-shadow, and border-tone values without changing preceding wire offsets
- [x] v9 appends one packed five-column preference profile and one normalized
  title-scroll dwell; v1–v8 payloads retain automatic columns and receive the
  800 ms default
- [x] Legacy presentation values normalize only to Single Cover or Mosaic Wall
- [x] Legacy default/material background values normalize to Album artwork;
  valid stored custom media remains independently selectable

## Menu and exact work classification

- [x] Root Add, root Play, a separator, then root **foobar2000 actions...**
  appear in that order; no Media flyout remains, and the broader SDK list is
  built only after its root launcher is selected
- [x] Browse, Appearance, Background, Maintenance, and Diagnostics remain
  coherently grouped with correct radio/check/disabled semantics
- [x] Artwork presentation exposes only **Single Cover** and **Mosaic Wall**;
  `Ctrl+1`/`Ctrl+2` select them and other modified number keys reach foobar2000
- [x] Background source exposes only **Album artwork** and **Custom image or
  video**, with one clear choose/replace action and no redundant or ambiguous
  visual settings
- [x] Search-surface height has no menu command or numeric submenu; only direct
  top-edge drag changes the persisted value
- [x] Appearance exposes seven Single Cover sizes and bounded border-weight,
  cast-shadow, border-tone, and title-scroll dwell choices with correct direct
  radio state
- [x] Column widths are changed only by direct header-separator drag; responsive
  hiding does not discard the stored five-column preference profile
- [x] Reselecting an active radio/direct value and reapplying identical
  configuration perform zero projection, artwork-generation, timer, or repaint
  work
- [x] Applicable Tint/Glass/scrim-only changes invalidate at most the stage;
  scalars irrelevant to the active source cause no render work
- [x] Applicable blur-only changes reuse the accepted render-class-0 resident authority with
  strict backdrop/palette authority and no host-art or custom-media request,
  art-budget change, projection/library/layout rebuild, or timer change
- [x] Single Cover size and frame changes perform only bounded stage work when
  applicable; they do not add a decode size, render class, cache identity,
  artwork request, or timer
- [x] Column-width changes invalidate only bounded table geometry and rows, with
  no stage, artwork, library, projection, media, budget, or timer work
- [x] Marquee-dwell changes reset only the one hover/highlight title owner and
  perform no artwork, library, projection, media, budget, or timer-policy work
- [x] Split-only configuration performs only bounded layout/artwork-target work;
  it does not rebuild projection/library, reload media, change budgets, or alter
  timer policy
- [x] Combined configuration changes execute exactly the union of required work
- [x] Play, add-to-queue, wrap, and diagnostics remain state-only; view/sort
  rebuild only the latest projection
- [x] **foobar2000 actions...** preserves the captured track/album target and
  does not enumerate SDK action providers until selected; flattening does not
  change queue/play utility behavior or command effect classification
- [x] Library refresh starts through the deferred non-immediate path

## Direct resizing and responsive layout

- [ ] The full-width 8-DIP splitter hit band and 28×4 DIP grip are visually and
  interactively aligned at 100%, 150%, and 200% scale
- [ ] Hover/cursor, capture, drag outside the window, external-state cancellation,
  and release remain coherent
- [x] Drag preview clamps 20–85% with overflow-safe arithmetic and scales the
  coherent cached cover without decode, media, projection, or library work
- [x] Release commits one normalized split and one final artwork target; rapid
  back-and-forth drags do not create request or timer storms
- [x] Tiny, portrait, landscape, 4K, and 16K layouts preserve usable stage,
  toolbar, header, virtual rows, and configured cover-to-table padding

- [ ] The full-width search surface defaults to 36 DIP and its top-edge hit band,
  resize cursor, capture, and drag remain coherent across supported DPI values
- [x] The invisible full-width hit seam cannot overlap the search field at any
  supported DPI; navigation counts complete rows, while paint/hit testing adds
  at most one clipped trailing row to consume a fractional viewport remainder
- [x] Search-height preview uses clamped O(1) arithmetic and the existing
  non-restarting 16 ms frame boundary to repaint only the browser
- [x] Pointer motion does not invalidate the artwork stage or start artwork,
  library, projection, background-media, cache-budget, or timer-policy work
- [x] Release persists one normalized search height and performs one bounded
  artwork-working-set refresh for the changed browser viewport


- [ ] Every visible table-header separator has the correct resize cursor and
  hit band at 100%, 150%, and 200% scale; capture and outside-window release
  remain coherent
- [x] Adjacent-column preview clamps to DPI-scaled minimums with O(1), overflow-
  safe arithmetic and never schedules stage, artwork, media, or model work
- [x] Release commits one normalized packed width profile; hidden responsive
  columns preserve their preferences and restore them when visible
## Rendering and artwork

- [ ] Album artwork is the default backdrop and draws at full alpha before
  bounded tint and Glass; missing/stale/failed ownership uses the clean fallback
- [ ] No decorative bars, hard bands, ellipse, vignette, or geometric border
  remains in the clean stage composition
- [ ] Stable resident-token authority survives missing optional encoded bytes;
  no backdrop path starts another host artwork request or decodes during paint
- [ ] A pending/deferred blur may retain only the exact same-album/same-resident
  derivative; library, selection, album, resident-token, source, failure, or
  nonpending replacement rejects it immediately
- [ ] Artwork blur 0% directly reuses the exact accepted class-0 resident with
  no derivative/new GPU identity; 100% uses the accepted uniform palette mean;
  both remain coherent on Direct2D and CPU fallback. Exact GPU identity is
  preflighted before row/resource/`BeginDraw` work, so a miss cannot present a
  palette-only partial frame before CPU fallback
- [ ] Blur 1–99% prefers encoded bytes. Missing/failed encoded preparation may
  take exactly one at-most-2,048-edge PArgb copy only after a settled/explicit
  boundary, then perform only worker-side at-most-768-edge preparation. Encoded
  failure gets one pixel retry; no loop, host re-request, paint decode, render
  class, cache owner, or additional GPU identity appears
- [ ] While an exact selected cover is pending, Single Cover may display only
  one coherent render-class-0 owner from the same library generation; library
  change or Mosaic presentation clears it. Backdrop and palette never inherit
  this foreground exception
- [ ] One overflowing album/expanded-track title scrolls after its configured
  dwell. Hovered title has precedence; otherwise the visible highlighted album
  or focused track scrolls. Default 800 ms and direct 1,100 ms behavior resolves
  transitions immediately, measures the maximum bounded DirectWrite/GDI+ extent
  once per owner, uses the existing animation timer, and repaints only the
  owning virtual row
- [ ] Explicit invalid custom media uses the clean fallback instead of silently
  switching source
- [ ] Signature-routed still/animated/video custom media stays behind both
  presentations; reduced motion and hidden-window parking pass
- [ ] Single Cover and Mosaic Wall survive rapid navigation and resize
- [ ] Mosaic keeps a stable window until selection exits, shifts by the minimum
  whole rows, draws the selected cell last, and hit-tests it first
- [ ] All seven Single Cover sizes preserve centered, top-biased hit/paint
  geometry; 100% remains the previous maximum and the unchanged decode target
- [ ] Every border-weight, cast-shadow, and border-tone choice remains inside the
  fixed primitive budget and is coherent across Direct2D and CPU paths
- [ ] Visible artwork submits before prefetch/overscan; Single Cover/Mosaic
  decode buckets continue to use their maximum cover/cell bounds
- [ ] GPU admission/lookup remains inside 512 identities and 256 MiB with fixed
  row/class and bitmap/revision indexes and coherent CPU rejection fallback
- [ ] Exact backdrop identity preflight precedes target/bitmap/text preparation
  and `BeginDraw`. Target size and retention are established before effective
  dirty selection: created, recreated, or resized targets expand partial work
  to the full client, while stable targets preserve the bounded dirty region
- [ ] A failed forced-full GPU attempt uses the full-quality CPU renderer for
  the original partial region. Its original `BeginPaint` HDC clip controls
  recovery: only a simple full-client clip is complete; complex/disjoint clips
  queue one full-client no-erase paint
- [ ] A logically incomplete scene reaches a matched `EndDraw` through
  `end_frame(false)`, then discards the complete target domain; no partial frame
  becomes retained content
- [ ] A paint plan without stage work performs zero custom-media selection, GPU
  admission, cache mutation, or drawing
- [ ] All frame resources are prepared before `BeginDraw`; a failed `EndDraw`
  discards every target-domain resource
- [ ] Hardware Direct2D, software Direct2D, and complete CPU fallback are coherent
- [ ] Media-only ticks do not redraw/upload stable chrome; same-size video
  revisions use bounded `CopyFromMemory`
- [ ] The 4K production profile reports p50/p95/p99/max and 120 Hz misses with
  zero post-warm-up bitmap uploads and bitmap/target/text allocations
- [ ] Media Foundation DXVA remains enabled and supplied looping MP4s pass

## Large-library and input safety

- [x] Startup waits on the non-restarting 1,100 ms initialization gate; normal
  post-initialization mutations retain the independent 280 ms debounce
- [x] A first nonempty projection hands normalized focus back to the
  authoritative selected row before follow, backdrop, and artwork scheduling;
  cold start renders coherently without keyboard or pointer repair input
- [x] Metadata hydration uses complete 4,096-handle indexed `metadb_v2::queryMulti_`
  windows, consumes complete windows in source order, and rejects incomplete,
  duplicate, or out-of-range callbacks without partial publication
- [x] Source, unique-album, and per-album-track caps accept the exact boundary;
  cap+1 rejects the complete replacement, retains the previous coherent index,
  and keeps the fixed **LIBRARY REFRESH UNAVAILABLE** header visible until the
  latest requested generation is coherently published
- [x] 100k-album build/search/virtual scroll remains responsive
- [x] One-row invalidation bypasses stage/toolbar/header rendering
- [x] Repeated `Right`/`Down` bursts land every local selection, keep viewport
  convergence bounded, publish complete albums and request only the selected
  cover at fixed 64 ms boundaries, then settle palette and the complete prefetch
  set once after 240 ms of quiet
- [x] Single Cover's one same-library foreground owner prevents transient blank
  frames without adding a request class or GPU-budget entry; library change and
  Mosaic clear it immediately
- [x] Superseded library/projection work cancels or retires without replacing the
  previous coherent immutable publication; changed artwork authority uses the
  clean fallback
- [x] Inline track expansion, repeated-Right advance, focus restoration,
  playback, `Shift+Enter`, and queue actions pass
- [ ] Empty state is clean, black, and non-interactive

## Final manual release

- [x] Console diagnostics default off, remain fixed-memory/rate-limited and
  privacy-safe, and trigger no expensive work when toggled
- [ ] Tested at 100%, 150%, and 200% scale with large real artwork/media inputs
- [ ] Installed into a clean foobar2000 2.x x64 profile
- [x] Samuel Naranjo attribution remains present
- [ ] Rapid `Right`/`Down` bursts never expose a blank/grey Single Cover and
  do not delay palette/full-prefetch settling beyond the bounded policy
- [ ] Column resizing and hover/highlight title marquee remain smooth during rapid
  navigation, search, splitter drag, and Media Library refresh
