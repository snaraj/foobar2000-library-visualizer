# Testing and release operations

## Automated verification

The release test runner builds and executes four dependency-free policy suites
using production shared code at `/W4 /WX`, an executable Direct2D bridge
smoke/reuse suite, then a production probe against the exact production media
backends:

```powershell
.\scripts\test-layouts.ps1 -Configuration Release
```

The last canonical clean v0.2.27 Release total is **72,080,085 policy
assertions**:

| Suite | Assertions |
|---|---:|
| Core model, configuration, runtime, selection-handoff, backdrop, and diagnostics policy | 1,250,971 |
| Artwork cache policy | 3,615,828 |
| Responsive layout, visual-style, drilldown, and direct-menu policy | 67,206,736 |
| Interaction pacing, fixed handoff, frame geometry, filter-clear restoration, rapid-input, paint, delivery, raster pacing, and library-initialization admission policy | 6,550 |
| **Total** | **72,080,085** |

These are the fresh canonical 0.2.27 values and include the deterministic
complete-album 64 ms handoff, 240 ms heavy settle, DPI/short-edge frame
coverage, selected-album backdrop ownership, normalized live-configuration
effect classification, direct root track/album queue topology, complete
4,096-handle metadata windows, and the fixed-storage GPU artwork frame index.
Update every suite value and the total together after a future canonical full
Release run.

The separate real-HWND GPU bridge executable passes **88 checks total**:
**67 baseline smoke/reuse checks** plus **21 deterministic
performance-profile checks** (11 maximum-realistic, 5 lightweight-static, and
5 human-burst). The baseline covers hardware target creation,
software-fallback availability, full and 8×7 partial uploads, exact 224-byte
dirty accounting, same-identity `CopyFromMemory` reuse, unchanged-revision
cache hits, aggregate unique working-set rejection, upload-free drawing after
`BeginDraw`, bounded DirectWrite format churn, target-generation scene-resource
recreation, explicit identity retirement, arbitrary `EndDraw` failure cleanup,
and coherent target recreation. The release runner requires a machine-readable
passing record from all three profiles. GPU checks remain a pass/fail
integration gate and are not added to the deterministic policy assertion total
above.

A representative hardware run completed all 120 measured 4K frames with zero
missed 120 Hz budgets, 1.20 ms presentation p95, and zero post-warm-up uploads
or resource creation. Timing remains diagnostic telemetry, not a machine-speed
pass/fail threshold.

| Performance profile | Production boundaries exercised | Required counters |
|---|---|---|
| `maximum-realistic` | 12 warm-up + 120 measured 3840×2160 hardware-first frames, resident media/actual Mosaic cover set, native material and DirectWrite rows, rapid selection/scroll changes, 250,000-album virtualization | p50/p95/p99/max preparation/presentation time, explicit 120 Hz missed frames, visible/rendered rows/covers, renderer backend, and hard-zero post-warm-up upload/bitmap/target/text allocations |
| `lightweight-static` | One resident static cover rendered with native Direct2D/DirectWrite plus empty frame/settled/paint policies | zero idle presentations; zero create/update/upload/target/text deltas; 32 cache hits across 32 redundant preflights |
| `human-burst` | twenty 150 ms inputs, 120 held-key inputs at two per 16 ms frame, fast wheel replay, and rapid view/source generations | frame commits, final settled commits, stale/cache-only results, latest-only commits, final GPU upload |

The normal runner executes all profiles. To isolate one deterministically
without using a machine-speed threshold:

```powershell
.\build\x64\Release\tests\gpu_render_bridge_tests.exe `
  --performance-profile maximum-realistic
.\build\x64\Release\tests\gpu_render_bridge_tests.exe `
  --performance-profile lightweight-static
.\build\x64\Release\tests\gpu_render_bridge_tests.exe `
  --performance-profile human-burst
```

Each command still runs the baseline safety checks, then the selected profile,
and emits one `perf_profile=... status=pass|fail` record.

Coverage includes exact existing-order full-album selection handoff with null,
duplicate, empty, and over-256 inputs, empty/single/10,000/100,000-album
snapshots, a worker-built
one-million-track follow lookup with incomplete/stale-generation rejection,
one warm tagged handle plus cold dummy-cache siblings, complete ten-track
database-batch hydration delivered out of order, and duplicate/out-of-range/
unavailable callback rejection,
stable identity and deduplication, all six order permutations,
search/filter/limit behavior and complete latest-generation projection bundles,
configuration round-trips and hostile payloads, focus-owned shared-selection
handoff, virtual scrolling, all five artwork policies, cache admission,
one-pass LRU trim, empty-view generation cancellation, exact 16 MiB/8-entry
floors, per-mode 4K decode sizes, DPI buckets, top-biased artwork placement, comfortable row
density, brighter text-style floors, tiny through 16K layouts at 50–400% DPI,
inline album expansion/collapse, end-anchored header/track visibility, complete
row clipping above the search toolbar, focus restoration, empty albums, track
boundaries, 50,000-step rapid horizontal traversal, repeated-Right
collapse/advance, sustained rapid `Up`/`Down` bursts with immediate selection
identity, bounded viewport convergence and frame-coalesced derived work,
active-transition snapping, 240 ms settled-work suppression across twenty
150 ms-spaced inputs, quiet rearming, 4K one-row dirty
paint plans that bypass stage/toolbar/header and admit exactly one virtual row,
pre-cancelled snapshot/query rejection without partial publication,
coalesced latest projection scheduling, complete query/token-map publication,
and palette-dependent retained-region invalidation,
exact-once library/projection/artwork delivery-failure recovery,
empty-query restoration through final `Backspace`, `Ctrl+A` then
`Delete`, `Esc`, and programmatic clear, Shift+Enter track queue
classification, direct numeric menu presets, exact no-op selection, explicit
command-effect classes, malformed UTF-16 repair, and O(1)
mapping at 250,000 albums, plus hostile numeric inputs
including `INT64_MIN`,
`INT64_MAX`, `SIZE_MAX`, NaN, and infinity.
Source guards additionally require navigation selection publication to remain
absent from the frame batch, occur in the 240 ms settled batch, construct the
bounded complete `RuntimeAlbum::tracks` selection plan, and never fall back to
representative-only publication. They also require creation and
`on_library_initialized` to
share the non-restarting 1,100 ms startup timer, require both scheduling and
timer delivery to reject `get_all_items()` until the SDK reports initialization
complete, require post-initialization mutations to retain the independent
280 ms timer, require runtime ingestion to use `metadb_v2::queryMulti` with
complete indexed coverage, forbid zero-argument `get_info_ref()` /
`get_full_info_ref()` ingestion, and require hidden panels to block library enumeration,
projection scans, and artwork submission, cooperatively cancel active work,
and resume only one latest-state catch-up when shown. Deterministic admission
tests prove that startup and mutation causes both wait before initialization,
then retain their distinct 1,100/280 ms deadlines after it. Menu source guards
require the grouped topology, radio/check labels, chooser/source separation,
disabled inapplicable actions, no common expensive dispatch tail, projection-
only view/sort effects, state-only play/queue/wrap behavior, deferred library
refresh, and lazy construction of the secondary foobar2000 actions menu.
Raster pacing tests require a 34 ms minimum presentation interval outside
navigation transitions, exact source-time phase for 20 ms frames, O(1)
whole-cycle skipping, no more than one partial frame-table walk after a long
stall, final-frame-only presentation, lifecycle reset, and saturated deadline
arithmetic.
Backdrop policy coverage includes default/fallback composition, hostile
tint/scrim normalization, reduced-motion and visibility animation gating,
v1/v2/v3 configuration compatibility, v4 default-off diagnostics persistence,
v5 album-art blur/opacity persistence, exact selected-owner identity,
scroll/resize independence, and normalized identical/opacity-only/blur-only
live-configuration negative-work guarantees, plus visible-pending and
hidden-deferred reblur continuity with immediate library/selection/album/
source-owner rejection,
fixed-memory token-bucket and duplicate-coalescing behavior, and every
truncated v5 payload. The
production media probe additionally verifies still BMP, 24-frame GIF,
three-frame APNG, GIF disguised as `.png`, and, when the optional Windows WIC
WebP codec is installed, WebP disguised as `.png`,
asynchronous MP4 looping across timestamp epochs, actual draws, callback
delivery, and transactional retention/promotion/failure of the previous
coherent frame.

These are reported release totals. Refresh them only from an actual clean
Release run and update all four assertion-bearing suite values and total
together. GPU and media probes are pass/fail behavioral gates rather than
policy assertion counters.

To supplement the self-contained gate with local real media:

```powershell
.\scripts\test-media-fixtures.ps1 -Configuration Release `
  -FixtureDirectory C:\path\to\media
```

The supplemental runner classifies bytes rather than suffixes, reports every
route, and caps work per category. GIF/disguised-GIF and independently looping
MP4 files are mandatory. WebP files carrying `.png` names are reported and
tested only when Windows exposes a WIC WebP decoder; an unavailable platform
codec is an explicit skip rather than a false component-performance failure.

## Manual release matrix

Automation cannot validate SDK callback ordering, real artwork decoder behavior,
Windows text metrics, device recreation, or animation quality. Before shipping,
test:

- empty, one-album, 10k-album, and a representative large library;
- 320×180 through 16K-class panel sizes at 50%, 100%, 150%, 200%, and 400%
  Windows scaling;
- rapid search, selection changes, Media Library refreshes, and panel resize;
- held and burst `Up`/`Down` navigation, checking that every selection lands
  immediately, the revealed row remains visible, active transitions snap
  instead of restarting, complete albums publish on the fixed 64 ms handoff,
  derived palette/artwork commits only after 240 ms of quiet, and viewport-origin changes
  invalidate the complete bounded row region;
- clearing search with final `Backspace`, `Ctrl+A` then `Delete`, and `Esc`,
  checking full-library restoration, selection anchor, and expanded state;
- all five artwork presentations and both follow modes;
- every menu group, separator, radio/check state, direct preset, disabled-state
  transition, stored custom-source reuse, current-value no-op, and the
  track/album target retained by **More foobar2000 actions...**;
- missing artwork, stopped playback, and repeated device/window recreation;
- valid still, animated, and video background media; malformed/oversized media;
  hidden-panel parking; reduced motion; callback-driven frame updates; and
  custom-media fallback;
- hardware, software-fallback, device recreation, and complete CPU-renderer
  paths; animation-only ticks must leave stable chrome cached at 4K;
- diagnostics disabled by default; bounded automatic Console output under a
  rapid event burst; suppression summary; privacy-safe manual snapshot; no
  file output; and no rebuild, media restart, or repaint when toggled;
- keyboard navigation plus application-defined foobar2000 shortcuts;
- inline track drilldown, boundary clamping, repeated-Right traversal,
  playback-at-track, collapse focus, Shift+Enter, and track/album
  playback-queue actions;
- package installation into a clean foobar2000 2.x profile.

## Package workflow

```mermaid
flowchart LR
  T["test-layouts.ps1\n4 policy suites + GPU smoke/reuse + media fixtures"] --> B["build-and-package.ps1\nRelease · x64"]
  X["Optional real-media corpus"] --> T
  B --> P["packages/foo_library_visualizer.fb2k-component"]
  P --> A["audit-package.ps1"]
  A --> R["Manual foobar2000 validation"]
  R --> D["Release asset + SHA256SUMS.txt"]
```

Run the scripts in this order:

```powershell
.\scripts\test-layouts.ps1 -Configuration Release
.\scripts\build-and-package.ps1 -Configuration Release -Clean
.\scripts\audit-package.ps1 -Configuration Release
```

`build-and-package.ps1` discovers exactly one solution and one `src\foo_*`
component, builds `Release|x64`, runs tests unless `-SkipTests` is supplied,
and writes a one-entry component archive and `SHA256SUMS.txt`. The audit checks
the archive path, x64 PE machine type, required export, and its allowlist of
runtime DLL dependencies. Direct2D and DirectWrite enter that allowlist only as
Windows' in-box `d2d1.dll` and `dwrite.dll`; the package still contains no
renderer runtime.

The audit requires `tar.exe`, extracts the archive to a unique temporary
directory, compares the packaged DLL hash with the current build output,
validates the exact one-entry layout, architecture, export and dependency
allowlist, and checks the package SHA-256 against
`packages\SHA256SUMS.txt`. Package-to-build identity and checksum-manifest
identity are automated release gates.
