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
- Render only virtual rows and bounded cover working sets.
- Keep GPU artwork admission and lookup inside the fixed 512-entry frame
  budget. The member-owned epoch index must remain allocation-free at frame
  reset, distinguish row/render-class keys, canonicalize one revision per
  shared bitmap, and preserve the coherent CPU fallback on any rejection.
- Retain the previous coherent frame while asynchronous state changes.
- **Album artwork backdrop** is opt-in and may derive only from the
  authoritative encoded owner already accepted for render class 0. Its
  latest-only bounded derivative is prepared off paint; scrolling/resize do
  not restart unchanged ownership, and missing/stale work falls back to the
  album-derived material. A blur-only replacement may temporarily retain the
  last coherent derivative only while its exact same-album/same-owner target
  is pending or visibility-deferred; any library, selection, album, or source
  authority change must reject it immediately.
- Normalize and classify every externally supplied configuration before
  applying it. Identical values are a true no-op, opacity-only changes
  invalidate the stage only, and blur-only changes may reprepare only from the
  accepted owner. They must not request host artwork/custom media, alter the
  artwork budget, rebuild projection/library/layout, or change timers.
- Forward unknown/modified keys to foobar2000 shortcuts.
- Do not add a webview, scripting runtime, network, or database dependency.
- Preserve:
  `Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>`.

## Verification

```powershell
.\scripts\test-layouts.ps1 -Configuration Release
.\scripts\build-and-package.ps1 -Configuration Release -Clean
.\scripts\audit-package.ps1
```
