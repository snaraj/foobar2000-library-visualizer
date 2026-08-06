# Testing and release operations

## Automated verification

The release test runner builds and executes five dependency-free policy suites
using production shared code at `/W4 /WX`, a real-HWND Direct2D
smoke/reuse/recovery suite, a separate 2/4/8-owner aggregate scalability suite,
then a production probe against the exact production media backends:

```powershell
.\scripts\test-layouts.ps1 -Configuration Release
```

The canonical 0.3.2 Release gate completed on 2026-08-02 with a clean package
build and audit. It recorded **80,210,519 policy assertions**:

| Suite | Assertions |
|---|---:|
| Core model, configuration, runtime, selection-handoff, backdrop, and diagnostics policy | 1,259,262 |
| Backdrop-image transform and ownership policy | 85 |
| Artwork cache policy | 3,615,837 |
| Responsive layout, visual-style, drilldown, and direct-menu policy | 75,228,873 |
| Interaction pacing, fixed handoff, frame geometry, filter-clear restoration, rapid-input, paint, delivery, raster pacing, and library-initialization admission policy | 106,462 |
| **Total** | **80,210,519** |

For historical comparison, the last completed 0.3.1 Release run recorded
**81,119,387 policy assertions**:

| Suite | Assertions |
|---|---:|
| Core model, configuration, runtime, selection-handoff, backdrop, and diagnostics policy | 1,250,996 |
| Artwork cache policy | 3,615,827 |
| Responsive layout, visual-style, drilldown, and direct-menu policy | 76,246,026 |
| Interaction pacing, fixed handoff, frame geometry, filter-clear restoration, rapid-input, paint, delivery, raster pacing, and library-initialization admission policy | 6,538 |
| **Total** | **81,119,387** |

The 0.3.2 policy set extends the two-presentation baseline through append-only
configuration v8 and v9. Version 8 adds seven display-only Single Cover sizes
and bounded border-weight, cast-shadow, and border-tone values. Version 9 adds
one packed five-column preference profile and one title-scroll dwell. Coverage
includes adjacent visible-column resize with responsive hiding; one overflow-
only album/expanded-track marquee whose hovered target takes precedence over
the visible highlighted/focused target; an 800 ms default and direct 1,100 ms
choice; and exact 0%/100% blur endpoints. V6 Glass, v7 search geometry,
discarded historical slots, both vertical region splitters, stable selected-
last/hit-first Mosaic ordering, and fixed-cost frame metrics remain covered.

The fixed 64 ms handoff publishes the complete album and requests only its
selected cover. Palette and the full artwork prefetch set remain on the trailing
240 ms settle. Foreground Single Cover may retain one same-library render-
class-0 owner while the exact image is pending; backdrop and palette authority
remain strict. Complete 4,096-handle metadata windows and the fixed-storage GPU
artwork index are unchanged.

The v7 coverage proves the 36-DIP default/migration search height, direct
top-edge hit/capture, and O(1) hostile-delta preview arithmetic. Interaction
coverage requires a non-restarting 16 ms browser-only repaint, no stage or
heavy-work effect per move, one normalized release commit, one artwork-working-
set refresh, and no search-height menu command or numeric range.
The full-width resize seam remains visually empty, and its actual scaled pixel
extent cannot overlap the search field. Paint and hit testing admit at most one
clipped trailing row once a complete row fits; navigation and reveal remain
based on complete rows.

The separate real-HWND GPU bridge executable passes **123 checks total**:
**95 always-on smoke/reuse/recovery checks**, **21 deterministic performance
profile checks** (11 maximum-realistic, 5 lightweight-static, 5 human-burst),
and **7 DirectWrite marquee-metric checks**. The baseline covers hardware target creation,
software-fallback availability, full and 8×7 partial uploads, exact 224-byte
dirty accounting, same-identity `CopyFromMemory` reuse, unchanged-revision
cache hits, aggregate unique working-set rejection, upload-free drawing after
`BeginDraw`, bounded DirectWrite format churn, target-generation scene-resource
recreation, explicit identity retirement, arbitrary `EndDraw` failure cleanup,
coherent target recreation, the complete 512-entry lookup ceiling, and 4K cold
artwork/resize/device-loss recovery. Initial, new-size, and device-recreated
partial-frame checks require a complete redraw; the stable same-size target
must retain bounded partial work. The release runner requires passing
`gpu_lookup_profile=` and `gpu_recovery_profile=` records plus all three named
`perf_profile=` records. GPU checks remain a pass/fail integration gate and
are not added to the deterministic policy assertion total above.

Each hardware run emits its own preparation and presentation percentiles.
Those timings remain diagnostic telemetry rather than a machine-speed pass/fail
threshold; deterministic frame, residency, upload, and allocation counters own
the gate.

The latest clean `maximum-realistic` record reported 13 complete-visible rows,
14 painted rows, 142 overscan-bounded rendered rows, 25 resident thumbnails,
and 42 GPU cache entries/bitmap creates. Preparation p95 was 0.012315 ms,
presentation p95 was 1.32323 ms, the 120 Hz missed-frame count was zero, and
post-warm-up uploads plus bitmap/target/text allocations remained zero.

| Record/profile | Scene and production-linked boundaries | Required counters |
|---|---|---|
| `gpu_lookup_profile=full-capacity` | Production `GpuRenderBridge` at its complete 512-entry metadata ceiling on a 3840×2160 HWND; 8 warm-up + 120 measured frames prepare and draw all 512 residents, then admit one churn identity | exact 130,816 admission and 131,328 resolve probes; no vector growth; deterministic oldest-entry eviction; p50/p95/p99 preparation/presentation telemetry; 120 Hz missed-frame count |
| `gpu_recovery_profile=cold-artwork-4k` | Production stage-artwork retention policy and `GpuRenderBridge` with maximum 2048-pixel covers on a 3840×2160 HWND; retained pending owner, three unseen uploads, downsize/4K restore, successful one-retry `CreateBitmap` and `EndDraw` recovery, one exhausted two-attempt `CreateBitmap` recovery, full-quality CPU fallback, and next-frame GPU recreation | 12 logical presentations; 15 GPU attempts and at most 2 per logical frame; 1 retained, 11 GPU, 1 full-quality CPU fallback, 0 blank; 3 domain retries, 2 retry successes, 0 quality downgrades; exact 67,108,864-byte peak GPU bitmap set; 120 Hz and recovery timing telemetry |
| `maximum-realistic` | Synthetic resident scene on a real hidden HWND: a fixed-authority 768-pixel album-art derivative; current Tint/Glass and cover-frame composition; 16 actual Mosaic cells plus a bounded 25-thumbnail scrolling row pool keyed by global row/render class through the fixed 512-entry index; 12 warm-up + 120 measured 3840×2160 hardware-first frames; and 250,000-album production virtualization | p50/p95/p99/max preparation/presentation telemetry, explicit 120 Hz missed frames, complete-visible/painted/rendered row and cover counts, exact 42-entry warmed bitmap set, renderer backend, and hard-zero post-warm-up upload/bitmap/target/text allocations |
| `lightweight-static` | One resident static cover rendered with native Direct2D/DirectWrite plus empty frame/settled/paint policies | zero idle presentations; zero create/update/upload/target/text deltas; 32 cache hits across 32 redundant preflights |
| `human-burst` | twenty 150 ms inputs, 120 held-key inputs at two per 16 ms frame, fast wheel replay, and rapid view/source generations | frame commits, final settled commits, stale/cache-only results, latest-only commits, final GPU upload |
| `large-library-4k` aggregate | Separate real-HWND executable holding eight independent 3840×2160 render/cache owners at the 250,000-album virtualization bound; reports 2/4/8-owner prefixes. It retains one authoritative backdrop, cover, and row thumbnail per owner because `maximum-realistic` and `full-capacity` already prove the complete per-owner scene. | fixed CPU metadata floor; default/maximum CPU artwork budgets; actual CPU/GPU bitmap bytes; fixed GPU cache/frame metadata ceilings; zero warmed upload work; exact frame/handoff/settled timer counts; isolated-owner revisions; per-owner timing plus complete-prefix sweep p95/max and 120 Hz misses |

The aggregate executable passes **18 checks** and requires twelve complete
sequential sweep samples for each 2/4/8-owner prefix. Sweep p95, maximum, and
missed-120-Hz counts are diagnostic machine telemetry rather than
release-failure thresholds.

The recovery fixture allocates its 4K CPU surface before timing. One
deterministic double `CreateBitmap` failure exhausts the sole same-paint retry
and must draw a sampled nonblank CPU frame with AntiAlias,
HighQualityBicubic, and HighQuality pixel offset. Source guards require those
same production `render_scene` quality settings. The next logical frame must
recreate and present through the GPU. The hard gate rejects an extra GPU
attempt, blank frame, quality downgrade, unbounded scheduling, unexpected
upload/residency work, or failed next-frame recovery.

`fallback_presentation_ms`, retry/recovery percentiles, and 120 Hz missed
counts remain explicit diagnostic telemetry because wall-clock pass/fail would
vary by contributor hardware. Historical full-quality 4K CPU recovery draws
measured 219–608 ms on the audit machine. A tested bilinear/high-speed variant
was both lower quality and 2.4× slower at p95, so it was rejected and removed.
The exceptional exhausted-device-domain cost is never treated as permission to
lower normal or fallback quality.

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

Each command still runs the always-on safety/recovery checks, emits the
`gpu_lookup_profile=` and `gpu_recovery_profile=` records, then emits one
selected `perf_profile=... status=pass|fail` record.

The aggregate owner gate is run separately and emits one strict record for each
2/4/8-owner prefix:

```powershell
.\build\x64\Release\tests\multi_panel_scalability_tests.exe
```

Coverage includes exact existing-order full-album selection handoff with null,
duplicate, empty, and over-256 inputs; empty/single/10,000/100,000-album
snapshots; the worker-built one-million-track follow lookup; arbitrary-order
complete metadata windows and invalid callback rejection; stable identity and
all six order permutations; search/filter/limit behavior; latest-generation
projection bundles; v1–v9 configuration compatibility and hostile payloads;
focus-owned selection handoff; normalized nonempty cold-start focus handed back
to the authoritative selected row before follow/backdrop/artwork scheduling;
virtual scrolling; Single Cover and Mosaic Wall policies; sparse legacy
presentation normalization; stable Mosaic windows and
selected ordering; cache admission and exact floors; presentation-sized 4K
decode buckets; DPI buckets; seven display-only Single Cover sizes with the
100% maximum retained as the decode target; fixed-cost frame weight/shadow/tone
plans; top-biased Single Cover placement; and direct region-splitter
hit/clamp/grip geometry from tiny through 16K layouts at 50–400% DPI.

Table coverage includes five-column profile packing, adjacent visible-separator
resize, minimum-width and hostile-delta clamps, responsive hidden-column
restoration, table-only work classification, and one overflow-only album/track
title marquee. The hovered title has precedence; otherwise the visible
highlighted album or focused expanded track is eligible. Owner refresh and
measurement coalesce outside paint, store the maximum bounded DirectWrite/GDI+
extent, share one state/plan and the existing animation timer, and invalidate
only its virtual row. Search-surface
coverage retains default/migration, direct top-edge drag, O(1) preview, 16 ms
browser-only coalescing, and exactly one release artwork-working-set refresh.
Album drilldown and 50,000-step traversal, sustained rapid input, immediate
selection, bounded viewport convergence, fixed 64 ms complete-album/selected-
cover handoffs, one 240 ms palette/full-prefetch commit, same-library foreground
retention, one-row dirty paint plans, latest-only delivery-failure recovery,
empty-query restoration, direct menu presets, exact no-ops, orthogonal work-plan
classification, malformed UTF-16 repair, and O(1) mapping at 250,000 albums are
covered, plus hostile numeric inputs including `INT64_MIN`, `INT64_MAX`,
`SIZE_MAX`, NaN, and infinity.
Source guards require navigation selection publication to remain absent from the
frame batch, use the fixed complete-album handoff, request only the selected
cover there, construct the bounded complete `RuntimeAlbum::tracks` plan, and
never fall back to a single artwork representative. Foreground retention is
limited to one same-library render-class-0 owner and is cleared by library
change or Mosaic presentation. Creation and `on_library_initialized` share the
non-restarting 1,100 ms startup timer; both scheduling and delivery reject
`get_all_items()` until SDK initialization completes; normal mutations retain
the separate 280 ms timer; runtime ingestion uses complete indexed
`metadb_v2::queryMulti_` windows; hidden panels block large work and resume one
latest catch-up.

Menu guards require only Single Cover and Mosaic Wall labels, reject retired
current-facing presentation/settings labels, preserve grouped radio/check
topology and chooser/source separation, and keep view/sort, state-only,
deferred-refresh, and lazy native-action effects exact. They also require root
Add, root Play, a separator, then root **foobar2000 actions...**; no Media
flyout may return, and the captured track/album target and utility command
effects remain unchanged. Table guards keep
column drag direct, one-profile, and table-only. Marquee guards cover hovered
album and expanded-track targets, highlighted/focused fallback, fitting-hover
precedence, target transitions, overflow eligibility, one owner, and one-row
invalidation.
Raster pacing tests require a 34 ms minimum media presentation interval, exact
source-time phase for 20 ms frames, O(1) whole-cycle skipping, no more than one
partial frame-table walk after a long stall, final-frame-only presentation,
lifecycle reset, and saturated deadline arithmetic.
Backdrop policy coverage includes clean fallback composition, album-art and
custom-source separation, hostile Tint/scrim/Glass normalization, reduced-
motion and visibility gating, v1–v9 configuration compatibility, default-off
diagnostics, discarded historical slots, full-alpha accepted album art, exact
stable resident-token authority, optional encoded bytes, and scroll/resize
independence. Blur 0% reuses the exact resident with no derivative or new GPU
identity; 100% uses the accepted uniform palette mean and prepares no
derivative. Source gates require exact blur-zero identity preflight after stage
collection and before row collection, resource preparation, or `BeginDraw`;
a miss reaches the full-quality CPU renderer without a partial palette-only GPU
presentation or double render.
Retained-surface completion gates establish target size and retention before
effective dirty selection. A created, recreated, or resized target expands a
partial invalidation to the full client; a stable target preserves the bounded
partial plan. Bitmap/text preparation and `BeginDraw` remain after exact
backdrop preflight. If the forced-full GPU attempt fails, the full-quality CPU
path renders the original partial region. Recovery classification comes from the
original `BeginPaint` HDC clip: only a simple clip covering the full client is
already complete, while complex/disjoint clips queue one full-client no-erase
paint. A logically incomplete GPU scene calls `end_frame(false)`; its matched
`EndDraw` completes, but the complete target domain is discarded and cannot
become retained content. A plan without stage work performs zero custom-media
selection, GPU admission, or draw work.

For blur 1-99%, routing requires encoded preference, no pixel capture before a
settled/explicit boundary, one at-most-2,048-edge PArgb capture, worker-only
at-most-768-edge preparation, one encoded-to-pixel retry, no retry loop, no host
re-request or paint decode, and no additional artwork/GPU identity.

Identical and composition-only stage work, irrelevant-source no-render-work,
strict blur-only accepted-resident-authority reuse, display-only size/frame work, table-only
column work, marquee reset isolation, and split-only work isolation are
covered. Visible-pending/hidden-deferred backdrop reblur continuity remains
limited to the exact same album and resident, with immediate library/selection/
album/resident-token/source rejection; the same-library foreground Single Cover
exception does not relax backdrop or palette authority. The fixed-memory
diagnostic policy and every truncated v9 payload remain covered. The production
media probe verifies still BMP, RGBA PNG, 24-frame GIF, three-frame APNG,
disguised GIF,
optional WIC WebP, asynchronous MP4 looping, actual draws, callback delivery,
and transactional retention/promotion/failure of the previous coherent frame.
The four tracked binaries are formula-generated repository-owned fixtures.
`test-media-fixtures.ps1` verifies their complete `tests/fixtures/SHA256SUMS.txt`
manifest before compiling the probe, while `generate-media-fixtures.ps1`
accepts only the documented pinned LGPL FFmpeg build and rejects byte or length
drift before replacing any fixture.

The first table above is the current clean 0.3.2 evidence; the second is the
explicitly labeled historical 0.3.1 comparison. Update all five current
assertion-bearing suite values and the current total together only after an
actual clean Release run. GPU, aggregate multi-panel, and media probes remain
pass/fail behavioral gates rather than policy assertion counters.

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
  immediately, the revealed row remains visible, complete albums publish on the
  fixed 64 ms handoff, only the selected cover is requested there, palette and
  full prefetch commit only after 240 ms of quiet, one same-library foreground
  cover prevents a blank Single Cover while replacement is pending, and strict
  backdrop/palette authority never shows the wrong album; viewport-origin
  changes invalidate the complete bounded row region;
- clearing search with final `Backspace`, `Ctrl+A` then `Delete`, and `Esc`,
  checking full-library restoration, selection anchor, and expanded state;
- Single Cover and Mosaic Wall at tiny through 4K sizes, both follow modes,
  stable Mosaic selection emphasis, selected-last draw/hit-first input, and
  minimum whole-row Mosaic window shifts;
- repeated splitter drags through min/max bounds, pointer capture outside the
  band, live cached-art scaling, one normalized commit per drag, and no
  projection/library/background/budget/timer work from preview motion;
- the 36-DIP search-surface default and direct top-edge drag through min/max,
  capture outside the panel, browser-only 16 ms preview, one persisted release
  commit/artwork refresh, and no search-height menu item;
- root Add, root Play, the separating boundary, and root **foobar2000
  actions...** with no Media flyout; verify the captured track/album target,
  direct queue/play behavior, lazy native-action construction, every remaining
  menu group, radio/check state, preset, disabled transition, stored custom-
  source reuse, and current-value no-op;
- missing artwork, stopped playback, and repeated device/window recreation;
- every visible table-header separator at multiple DPI values, minimum-width
  clamps, rapid reversal, responsive column hide/show, and preservation of the
  configured five-column preference profile;
- one overflowing album or expanded-track title scrolling after the configured
  dwell; verify hovered-title precedence, fallback to the visible highlighted
  album or focused track, fitting-hover suppression of another row, the 800 ms
  default and 1,100 ms choice, immediate owner replacement on hover/focus/row/
  projection change, ellipsis for every nonowner cell, and row-only repaint;
- album-art Tint/Blur/Glass at 0%, defaults, and 100%; valid still, animated, and
  video custom media; malformed/oversized media; hidden-panel parking; reduced
  motion; callback-driven frame updates; and clean invalid-custom fallback;
- hardware, software-fallback, device recreation, resize, and complete CPU-
  renderer paths; verify full-client promotion for a fresh retained target,
  bounded partial work for a stable target, and full-quality partial CPU plus
  queued no-erase full recovery after a failed forced-full GPU attempt;
  animation-only ticks must leave stable chrome cached at 4K;
- diagnostics disabled by default; bounded automatic Console output under a
  rapid event burst; suppression summary; privacy-safe manual snapshot; no
  file output; and no rebuild, media restart, or repaint when toggled;
- keyboard navigation plus application-defined foobar2000 shortcuts;
- all seven Single Cover sizes, confirming that 100% is the previous maximum and
  smaller choices do not alter decode/cache identity; every border-weight,
  cast-shadow, and border-tone choice on Direct2D and CPU fallback;
- inline track drilldown, boundary clamping, repeated-Right traversal,
  playback-at-track, collapse focus, Shift+Enter, and track/album
  playback-queue actions;
- package installation into a clean foobar2000 2.x profile.

## Package workflow

```mermaid
flowchart LR
  T["test-layouts.ps1\n5 policy suites + GPU/recovery + 2/4/8 aggregate + media fixtures"] --> B["build-and-package.ps1\nRelease · x64"]
  X["Optional real-media corpus"] --> T
  B --> P["packages/foo_library_visualizer.fb2k-component"]
  P --> A["audit-package.ps1"]
  A --> R["Manual foobar2000 validation"]
  R --> D["Release asset + SHA256SUMS.txt"]
```

Run the scripts in this order:

```powershell
.\scripts\test-layouts.ps1 -Configuration Release
.\scripts\build-and-package.ps1 -Configuration Release -Clean -SkipTests
.\scripts\audit-package.ps1 -Configuration Release
```

`build-and-package.ps1` discovers exactly one solution and one `src\foo_*`
component, builds `Release|x64`, runs tests unless `-SkipTests` is supplied, and
writes a one-entry component archive and `SHA256SUMS.txt`. The audit checks the
archive path, x64 PE machine type, required export, dependency allowlist,
source-declared version, and absence of retired current-facing UI labels in
quoted source strings and packaged ASCII/UTF-16 strings. Historical
`CHANGELOG.md` entries are intentionally excluded from that vocabulary gate.
Direct2D and DirectWrite
remain allowed only as Windows' in-box system DLLs; no renderer is packaged.
In this sequential workflow, `-SkipTests` prevents the clean packaging phase
from rerunning the suite already passed by the first command. Omit it when the
package script is used as a standalone build-and-test entry point.

The audit requires `tar.exe`, extracts to a unique temporary directory, compares
the packaged DLL with the current build, validates the one-entry layout,
architecture, export and dependency allowlist, and verifies
`packages\SHA256SUMS.txt`. Package-to-build identity, current UI vocabulary, and
checksum-manifest identity are automated release gates.

The audited 0.3.2 package SHA-256 is
`202894F2D82815BCB6B5C2A32119565A10DC6611EDEF6938738EB0BBD772F7C2`.
Historical 0.3.1 verification values remain in the labeled comparison above.
