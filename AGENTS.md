# Coding-agent instructions

This repository contains one native foobar2000 2.x Default UI component.

## Start here

Read `README.md`, `CONTRIBUTING.md`, and `docs/architecture.md`. Inspect the
working tree, preserve unrelated work, use `rg`, and run tests before handing
off changes.

## Invariants

- Preserve `foo_library_visualizer.dll`, project GUID, and Default UI GUID.
- Configuration is append-only and normalized at every boundary.
- Build snapshots off the main thread and publish immutable shared pointers.
- Evaluate native Media Library metadata in complete 4,096-handle
  `metadb_v2::queryMulti_` windows. Check cancellation between windows, reject
  missing/duplicate/out-of-range callbacks, and consume each complete window
  in original source order before grouping; never publish a tempting partial
  album from incompletely hydrated metadata.
- Never enumerate the Media Library, sort, search, or decode artwork in paint.
- Render only virtual rows and bounded cover working sets. Navigation/reveal
  count complete rows; once one complete row fits, paint and hit testing may
  admit at most one clipped trailing row to consume the fractional viewport
  remainder. Never turn that fixed +1 bound into overscan.
- Keep both vertical region-splitter previews O(1) and frame-coalesced.
  Search-surface pointer motion may repaint only toolbar/virtual-row geometry;
  the full-width seam stays visually empty, and the field starts below the
  actual DPI-scaled hit strip. Persist once and refresh the bounded artwork
  working set once on release.
  Column-separator drag stays table-only and commits one compact width profile
  without artwork, library, projection, media, budget, or timer work.
- Keep GPU artwork admission and lookup inside the fixed 512-entry frame
  budget. The member-owned epoch index must remain allocation-free at frame
  reset, distinguish row/render-class keys, canonicalize one revision per
  shared bitmap, and preserve the coherent CPU fallback on any rejection.
- Establish retained-target size and contents before selecting the effective
  dirty region. A created, recreated, or resized target expands a partial
  invalidation to the full client; a stable same-size target preserves bounded
  partial work. Exact backdrop identity preflight remains before bitmap/text
  preparation and `BeginDraw`.
- Performance, continuity, responsiveness, and visual fidelity are correctness
  requirements. Never keep a change that makes a supported user path slower,
  visibly less smooth, blank, placeholder-prone, or lower quality. Reproduced
  experience regressions require hard production-linked release gates.
- After a usable GPU resource domain is lost, permit at most one immediate
  full-client, full-quality retry in that paint. The steady path remains one
  attempt; the retry may not loop, arm a timer, expand budgets, lower sampling
  quality, or reuse partial-target assumptions. If that forced-full retry
  fails, render the original bounded dirty region through the full-quality CPU
  path. Classify recovery from the original `BeginPaint` HDC clip: only a simple
  clip covering the client is complete; complex/disjoint clips queue one full-
  client no-erase recovery paint. A logically incomplete scene must use
  `end_frame(false)` to balance `EndDraw` and discard the complete target domain;
  never retain partial or uninitialized target pixels.
- A paint plan without stage work must perform zero custom-media selection, GPU
  admission, cache mutation, or drawing.
- Retain previous coherent immutable library/projection publications while
  asynchronous replacements run. Backdrop and palette authority changes reject
  the old authority immediately and use the clean fallback. Foreground Single
  Cover alone may retain one render-class-0 owner from the same library
  generation while the exact selected owner is pending; a library change or
  Mosaic presentation clears it.
- After normalizing a committed nonempty projection, hand its focused album
  back to the authoritative selected row before external follow, backdrop sync,
  or artwork scheduling. Initial display must be coherent without manufacturing
  a keyboard or pointer repair input.
- Runtime source, unique-album, and per-album-track caps accept the exact
  boundary. The first item over a cap rejects the complete replacement with no
  prefix snapshot, album map, track lookup, or partial selection. Keep the
  previous coherent index and its fixed refresh-unavailable header state until
  the latest requested generation is coherently published.
- **Album artwork backdrop** is the default source and may derive only from the
  stable admission token of the exact render-class-0 resident. Encoded
  `sourceData()` is probed once per stable resident token and is preferred but
  optional. Blur 0 directly reuses that accepted resident, and blur 100 draws
  the uniform mean already derived from its accepted palette; neither endpoint
  prepares a derivative or adds a GPU identity. Validate the exact blur-0 GPU
  identity after stage-artwork collection but before row collection, resource
  preparation, or `BeginDraw`; a miss must enter the full-quality CPU path with
  no partial GPU presentation or double render. Blur 1-99 may take exactly one
  only at a settled or explicit boundary, then scale and blur only on the
  latest-only worker at an at-most-768-edge working size. Encoded preparation
  failure may route once to that pixel path; it may not loop, request host
  artwork again, decode in paint, or add another artwork/GPU identity. Scrolling
  and resize do not restart unchanged authority. A blur-only replacement may
  retain the prior derivative only while the exact same-authority replacement
  is pending or visibility-deferred; every library, selection, album, resident-
  token, or source-authority change rejects it immediately. Accepted artwork
  draws at full alpha before bounded tint/Glass.
- Explicit custom static/animated/video media remains a separate source. Invalid
  or failed custom media uses the clean fallback and must not switch sources.
- Custom media accepts drive-qualified regular local files only. Reject UNC,
  device namespaces, remote drives, alternate streams, and every reparse path
  component. Raster classification and decode use the same retained bytes;
  video retains stable path authority for the complete worker lifetime.
- Normalize and classify every externally supplied configuration before
  applying it. Identical values are a true no-op. Applicable composition-only
  changes invalidate at most the stage; scalars irrelevant to the active source
  cause no render work. Applicable blur-only changes may reprepare only from the
  accepted owner and must not request host artwork/custom media, alter the art
  budget, rebuild projection/library/layout, or change timers. Split-only
  changes may update layout/artwork target only and must not rebuild
  projection/library, reload media, change budgets, or alter timer policy.
  Combined changes execute
  exactly the union of required work.
- Current presentation state contains only Single Cover and Mosaic Wall; legacy
  serialized values normalize through the sparse compatibility map. Mosaic
  window planning remains allocation-free, selected-last for draw, hit-first for
  input, and inside the existing cover/decode/cache budgets.
- Single Cover size presets are display-only. The previous 100% maximum remains
  the decode/cache target, and frame presets may change only scalar geometry,
  alpha, and tone in the existing fixed primitive budget.
- One title-marquee owner may exist. A pointer-owned album or expanded-track
  title has precedence; otherwise the visible highlighted album or focused
  expanded track is eligible. Only overflow scrolls, after the normalized
  configurable dwell (800 ms default, with 1,100 ms exposed directly).
  Owner acquisition is coalesced outside paint and records the maximum of one
  DirectWrite and one GDI+ extent for Unicode/backend consistency. Motion shares
  the existing animation timer, and only the owning virtual row is invalidated.
- A failed shared animation/marquee `SetTimer` arm may request at most one
  UI-message wake with an invalidation fallback. The recovery attempt may not
  repost, loop, add a timer, or discard the currently coherent media/title
  frame.
- Rapid navigation requests only the selected cover on the fixed 64 ms handoff.
  Palette and the complete prefetch set remain on the trailing 240 ms settle.
- Splitter preview is direct, clamped, and cached-bitmap-only. Commit one
  normalized split and one final artwork target on release; never perform media,
  projection, library, cache-budget, or timer work per pointer move.
- Forward unknown/modified keys to foobar2000 shortcuts.
- The test installer must prove normalized destination and backup containment,
  reject a reparse point anywhere in each directory chain, and refuse a nested
  active `x64` tree. It hashes the exact existing DLL; an identical source is a
  no-op, while a replacement first copies and hash-verifies that DLL in its
  contained backup directory, then copies and hash-verifies the installed DLL.
- Do not add a webview, scripting runtime, network, or database dependency.
- Preserve:
  `Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>`.

## Verification

```powershell
.\scripts\test-layouts.ps1 -Configuration Release
.\scripts\build-and-package.ps1 -Configuration Release -Clean -SkipTests
.\scripts\audit-package.ps1
```

The explicit test command owns the full test phase in this sequence, so clean
packaging uses `-SkipTests` rather than running it twice. The packaging script
without `-SkipTests` remains a standalone-capable gate.
