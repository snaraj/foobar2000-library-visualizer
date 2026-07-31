# Release checklist

- [x] `Release|x64` builds from a clean tree
- [x] The clean 0.2.27 Release run records **72,080,085 policy assertions**
- [x] Four policy suites build with `/W4 /WX`; all **88** GPU bridge/profile
  checks and all three named performance profiles pass
- [x] Package contains only `x64/foo_library_visualizer.dll`
- [x] Package DLL hash equals the audited build DLL
- [x] `SHA256SUMS.txt` matches the final `.fb2k-component`
- [x] `foobar2000_get_interface` is exported
- [x] No new unexpected runtime dependency
- [x] Version is `0.2.27` in component metadata and changelog
- [ ] Default UI element GUID is unchanged
- [ ] Existing configuration still decodes
- [ ] Media, Browse, Appearance, Background, Maintenance, and Diagnostics are
  ordered and separated coherently; exclusive settings use radios,
  independent flags use checks, and inapplicable custom/static-media actions
  are disabled
- [ ] The selected track/album queue action is the first root command, uses the
  correct target-specific label, and does not appear inside **Media**
- [ ] Reselecting any active radio/direct value performs no projection,
      artwork-generation, timer, or repaint work
- [ ] Reapply an identical serialized configuration and confirm zero work.
      Apply album-art opacity-only and confirm stage-only invalidation. Apply
      blur-only and confirm derivative preparation reuses the accepted
      render-class-0 owner with no host-art/custom-media request, art-budget
      change, projection/library/layout rebuild, or timer change
- [ ] Play, add-to-queue, wrap, and diagnostics do not advance artwork or
  repaint; view/sort rebuild only the projection; appearance invalidates only
  its required stage/table/layout region
- [ ] **More foobar2000 actions...** preserves the right-clicked track/album
  target and no SDK action provider is enumerated until that command is chosen
- [ ] Refresh library index begins through the deferred non-immediate path
- [ ] Both panel creation and `on_library_initialized` defer Media Library
  enumeration to the non-restarting 1,100 ms startup timer; both scheduling
  and timer delivery reject enumeration until `is_initialized()` is true;
  pre-initialization item batches remain folded into startup state; normal
  post-initialization mutations retain the independent 280 ms debounce
- [ ] Runtime metadata uses complete 4,096-handle indexed
  `metadb_v2::queryMulti_` windows; arbitrary callback order cannot affect
  grouping, and any unavailable, duplicate, or out-of-range record retains the
  previous coherent generation
- [ ] 100k-album build, search, and virtual scroll remain responsive
- [ ] A one-row dirty invalidation bypasses stage/toolbar/header rendering and
  clips native Direct2D/DirectWrite work to that row
- [ ] Twenty inputs spaced 150 ms apart do not restart the first transition;
  every local selection lands, bounded repaint remains frame-coalesced, and
  complete selection hands off twenty times at fixed 64 ms deadlines while
  palette/artwork commits once after 240 ms of quiet
- [ ] The fixed shared-selection handoff publishes every valid unique track
  from the selected album in existing sorted order, never a representative-
  only singleton, examines at most 256 tracks, and is absent from the per-frame
  interaction commit
- [ ] Superseded library builds cancel and retain the previous coherent state
- [ ] Initial/search/view/sort projections publish only complete latest-worker
  bundles; failed or stale queries retain the prior coherent view
- [ ] Library/projection main-thread post failure parks and recovers the exact
  immutable completion without latching job ownership
- [ ] Artwork main-thread post failure is cleared/retried only on the window
  thread and cannot leave a same-key request permanently coalesced
- [ ] Video stop revokes notifications and returns without a timed wait, join,
  or detach on the window thread
- [ ] Video/cover frames and target/text resources are prepared before
  `BeginDraw`; replaced decoded frames retire off the window thread
- [ ] Hardware Direct2D, software Direct2D, and complete CPU fallback paths
  remain coherent; every failed `EndDraw` drops every target-domain resource
- [ ] Complete unique frame resources are admitted and uploaded before
  `BeginDraw`; aggregate over-budget sets cannot churn the LRU
- [ ] All five stages, toolbar/header, virtual rows, scrollbar, and text use
  native Direct2D/DirectWrite; no full-size GDI+ scene layer is uploaded
- [ ] The duplicate legacy CPU backbuffer remains absent under hardware
  presentation, allocates outside paint only after fallback, and retires on
  recovery
- [ ] Media-only animation ticks do not rasterize/upload panel chrome;
  covers/media remain resident and same-size video revisions use bounded
  `CopyFromMemory`
- [ ] The 4K production-scene profile reports preparation/presentation
  p50/p95/p99/max and 120 Hz misses, with zero post-warm-up bitmap uploads and
  bitmap/target/text resource allocations
- [ ] Media Foundation DXVA remains enabled and both supplied looping MP4s pass
- [ ] Visible artwork requests are submitted before prefetch/overscan
- [ ] Palette replacement updates stage, toolbar, and bounded rows together
- [ ] 4K stage decode buckets match per-mode cover/cell bounds; cache floors
  remain 16 MiB/8 entries and budget trim uses one plan
- [ ] All five render modes survive rapid navigation and resize
- [ ] Signature-routed still/animated/video background media remains behind all
      five cover modes
- [ ] Album artwork backdrop defaults to 40% blur/50% opacity, stays behind all
      five cover modes, falls back to album material for initial/missing/stale
      owner work, survives rapid selection, and does not restart on scrolling
      or resize alone
- [ ] Change blur once while visible and once while hidden. The previous
      same-album/same-owner derivative must remain visible until the exact
      replacement commits, but must disappear immediately after a library,
      selection, album, or accepted artwork-owner change and after a
      failed/nonpending replacement
- [ ] Reduced motion, hidden-window timer parking, and invalid-media fallback pass
- [ ] Console diagnostics default off, remain fixed-memory/rate-limited and
  in-memory only, expose no paths/tags/content/credentials, and do not trigger
  expensive panel work when toggled; renderer changes use the dedicated
  `renderer-backend` event, while the manual snapshot reports bounded GPU
  cache, bitmap-create, same-size-update, uploaded-byte, target/text resource,
  Direct2D primitive, and DirectWrite counters
- [ ] Inline track expansion, repeated-Right advance, focus restoration,
  playback, Shift+Enter, and queue actions pass
- [ ] Empty state is black and non-interactive
- [ ] Tested at 100%, 150%, and 200% scale
- [ ] Samuel Naranjo attribution remains present
