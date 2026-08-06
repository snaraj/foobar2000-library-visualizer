# Contributing and AI-agent guidance

Music Library Visualizer is a native, performance-bounded foobar2000 component.
Changes should make its behavior easier to verify without moving expensive work
into the UI thread or paint path.

## Before changing code

1. Read `README.md`, `docs/architecture.md`, and the existing component/test
   code that owns the behavior.
2. Inspect the working tree and preserve unrelated changes.
3. Keep the component native C++17 and Default UI compatible.
4. Identify which deterministic suite should prove the new or changed policy.

## Invariants

- Preserve `foo_library_visualizer.dll`, the component project GUID, and the
  Default UI element GUID after distribution.
- Preserve the copyright attribution:
  `Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>`.
- Configuration must remain append-only, size-bounded, and normalized at decode
  and encode boundaries.
- Build snapshots off the main thread; publish immutable snapshots only after a
  complete generation is ready.
- Hydrate library-wide metadata with complete, at-most-4,096-handle
  `metadb_v2::queryMulti_` windows. Observe cancellation between SDK calls,
  accept arbitrary callback order by local index, consume each complete window
  in original source order, and require full callback coverage before
  publication. Do not use zero-argument `get_info_ref()` /
  `get_full_info_ref()` cache reads or per-file metadata I/O for a library scan.
- Never enumerate the Media Library, sort, search/fold metadata, or decode
  artwork from paint.
- Decode optional stage media only at configuration/load boundaries. Paint and
  animation ticks may use cached coherent frames only, and album artwork must
  remain the foreground authority in every presentation mode. Route by bounded
  file signature, not extension.
- Render only virtual rows and the policy-bounded artwork working set.
- Keep both vertical region-splitter previews O(1) and frame-coalesced.
  Search-surface pointer motion may repaint only toolbar/virtual-row geometry;
  persistence, selection reveal, and one bounded artwork-working-set refresh
  happen on release. Column-separator drag is table-only, preserves responsive
  hidden-column preferences, and commits one bounded profile without artwork,
  library, projection, media, budget, or timer work.
- Keep GPU frame admission and lookup in the fixed-storage row/class,
  bitmap-identity, and bitmap/revision indexes. Do not reintroduce per-frame
  vector scans, quadratic bitmap deduplication, or paint-time map allocation.
- Retain coherent immutable library/projection state while asynchronous
  operations update. Backdrop and palette authority remain strict. Single Cover
  may retain exactly one same-library foreground owner until the selected cover
  is resident; library change or Mosaic presentation clears it without creating
  another decode, request class, or GPU-budget entry.
- Keep hovered-title marquee state to one overflowing album cell and one dirty
  row. Measure outside paint and park its timer immediately when ineligible.
- Forward unknown, Ctrl, Alt, and Shift key combinations to foobar2000's
  shortcut manager.
- Keep expanded-album header, focused track, virtual scroll origin, paint,
  hit-testing, and keyboard reveal in one visual-row coordinate system.
- Treat every keyboard selection as authoritative immediately.
  Coalesce bounded dirty-region presentation on the frame scheduler and
  publish the latest complete album on the fixed, non-restarting 64 ms handoff
  boundary. Request only the latest selected cover on that same boundary. Keep
  palette and the complete artwork-prefetch set on the latest-wins 240 ms
  settled-navigation boundary; never discard input to make a burst appear
  faster or expose a blank Single Cover.
- An empty search query is the full-library identity projection. Final
  `Backspace`, `Ctrl+A` then `Delete`, `Esc`, and programmatic clear paths must
  bypass debounce, restore a stable anchor, and preserve only a still-valid
  expanded album.
- Use direct bounded values for numeric context-menu settings; avoid
  unbounded repeated increment/decrement commands.
- Match menu semantics to state: radio groups for exclusive values, checks for
  independent flags, separate chooser actions, disabled inapplicable items,
  and exact no-op handling for a reselected value.
- Give every menu command an explicit minimal effect set. Do not append a
  common projection/artwork/timer/repaint tail, and do not enumerate native
  foobar2000 action providers until the user requests that secondary menu.
- Do not introduce a webview, JavaScript/scripting runtime, database, network
  service, or unpinned dependency.

## Required evidence for a change

- Add or update deterministic tests in the production shared-policy suites.
- Exercise narrow, wide, short, tall, and high-DPI layout behavior when UI
  geometry changes.
- For cache/artwork changes, test byte budget, entry budget, request priority,
  stale generations, and missing artwork.
- For configuration changes, preserve every supported prior version, document
  the append-only migration, and test truncated/hostile payloads.
- For visual behavior, provide screenshots and manual verification sizes/scales.
- For interaction changes, cover sustained rapid `Up`/`Down` bursts, immediate
  selection identity, bounded viewport convergence, and empty-query restoration
  through every supported clear gesture.
- For media behavior, prove production decoders with self-contained tiny
  fixtures and optionally rerun the fixture script against a local real-media
  corpus. A changed extension is not evidence of a changed format.
- Regenerate bundled media only with `scripts/generate-media-fixtures.ps1` and
  its pinned LGPL FFmpeg build. Review the generator, `SHA256SUMS.txt`, byte
  sizes, provenance note, and production media gate as one atomic change.
- For a dependency or asset, include licensing and explain why the existing
  native dependency policy is insufficient.

## Before review or release

```powershell
.\scripts\test-layouts.ps1 -Configuration Release
.\scripts\test-media-fixtures.ps1 -Configuration Release `
  -FixtureDirectory C:\path\to\media
.\scripts\build-and-package.ps1 -Configuration Release -Clean -SkipTests
.\scripts\audit-package.ps1 -Configuration Release
```

The explicit fixture directory is an optional supplemental gate; the default
test runner already exercises self-contained production media fixtures.
`-SkipTests` prevents the clean packaging phase from rerunning the complete
suite that the first command already passed; omit it only when invoking the
package script as a standalone build-and-test entry point.
Include command output, the assertion totals from the actual run, manual
foobar2000 test sizes/scales, package SHA-256, and any remaining known release
exceptions. Review the package-audit caveats in `docs/testing-and-release.md`.

## Guidance for AI agents

- Treat source, vendored SDKs, GUIDs, configuration wire format, and package
  layout as compatibility-sensitive.
- Read repository instructions first; use focused searches before editing.
- Do not invent UI controls or claim a feature is exposed merely because the
  shared core can support it. Document the boundary explicitly.
- Keep changes minimal and localized. Avoid mechanical reformatting, generated
  binary edits, or unrequested build artifacts.
- Run the relevant checks when the environment permits. If a check cannot run,
  state exactly what was not verified rather than inferring success.
