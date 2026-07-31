# Testing and release operations

## Automated verification

The release test runner builds and executes four dependency-free policy suites
using production shared code at `/W4 /WX`, then runs a real-HWND Direct2D
smoke/reuse executable and the production media gate:

```powershell
.\scripts\test-layouts.ps1 -Configuration Release
```

The current clean v0.2.27 deterministic baseline is **72,080,085 policy
assertions**:

| Suite | Assertions |
|---|---:|
| Core model, configuration, runtime, selection-handoff, backdrop, and diagnostics policy | 1,250,971 |
| Artwork cache policy | 3,615,828 |
| Responsive live layout and visual-style policy | 67,206,736 |
| Interaction pacing, fixed handoff, frame geometry, filter restoration, rapid input, paint, delivery, raster pacing, and library-initialization admission policy | 6,550 |
| **Total** | **72,080,085** |

Version 0.2.27 adds complete cancellable 4,096-handle metadata windows and an
allocation-free fixed-storage GPU artwork frame index without changing the
512-entry/CPU-fallback boundary. Version 0.2.26 promotes the selected
track/album queue action to the root
without changing its state-only native queue path or assertion count. Version
0.2.25 normalizes the background menu grouping. Version 0.2.24 adds the
selected-album artwork backdrop and
pure normalized
live-configuration effect classification. Identical settings perform no work;
opacity-only settings invalidate the stage; blur-only settings reuse the
already accepted render-class-0 owner without host-art/custom-media requests,
art-budget changes, projection/library/layout rebuilds, or timer changes.
The policy matrix also covers visible-pending and hidden-deferred retention of
the prior same-owner derivative, exact replacement targeting, and immediate
rejection across library, selection, album, or encoded-owner changes.
Version 0.2.23 adds a fixed 64 ms complete-album handoff, a separate trailing
240 ms palette/artwork settle, and bounded native frame geometry. It retains
the allocation-free selection plan and deterministic
order/null/duplicate/upper-bound coverage, plus
the 0.2.21 native Direct2D/DirectWrite scene, split 1,100 ms cold-start/280 ms
post-initialization mutation scheduling, initialization-gated snapshot
admission, complete indexed `metadb_v2` database-batch hydration, residency,
  and production-source guards. Refresh the reported total only after a clean
  Release run and update every suite value together.

The GPU executable separately passes **88 checks total**: **67 baseline
checks** covering hardware target creation, fallback readiness, bounded
identity caching, partial
`CopyFromMemory` reuse, exact dirty-byte accounting, aggregate frame admission,
upload-free open frames, cache hits, aspect fill, bounded DirectWrite format
churn, target-generation scene-resource recreation, retirement, arbitrary
`EndDraw` failure cleanup, and coherent recreation, plus **21 profile checks**
(11 maximum-realistic, 5 lightweight-static, and 5 human-burst). The runner
requires all three profile records to pass. GPU checks are not part of the
policy assertion total.

Coverage includes empty/single/10,000/100,000-album snapshots, stable identity
and deduplication, one-warm/many-cold metadata-cache splits, complete
out-of-order database-batch coverage and invalid callback rejection, all six
order permutations, search/filter/limit behavior,
complete latest-generation projection bundles and token maps,
configuration round-trips and hostile payloads, focus-owned shared-selection
handoff, virtual scrolling, all five artwork policies, cache admission,
one-pass trim and empty-view generation cancellation, per-mode 4K decode
sizes, DPI buckets, top-biased artwork placement, comfortable row
density, brighter text-style floors, tiny through 16K layouts at 50–400% DPI,
twenty 150 ms-spaced navigation inputs with immediate local identity, twenty
fixed handoffs, active transition snapping, and one 240 ms settled heavy-work
commit; 120 held 8 ms inputs are capped to fifteen handoffs and one heavy
commit,
direct menu presets and command-effect classes, lazy native-action
construction, state-only negative-work guarantees,
and hostile numeric inputs including `INT64_MIN`,
`INT64_MAX`, `SIZE_MAX`, NaN, and infinity.

These are reported release totals. Refresh them only from an actual clean
Release run and update all four assertion-bearing suite values and total
together; keep the GPU and media gates reported separately.

## Manual release matrix

Automation cannot validate SDK callback ordering, real artwork decoder behavior,
Windows text metrics, device recreation, or animation quality. Before shipping,
test:

- empty, one-album, 10k-album, and a representative large library;
- 320×180 through 16K-class panel sizes at 50%, 100%, 150%, 200%, and 400%
  Windows scaling;
- rapid search, selection changes, Media Library refreshes, and panel resize;
- grouped menu topology, radio/check/disabled states, exact current-value
  no-ops, deferred refresh, stored custom-source reuse, and lazy foobar2000
  action construction for both track and album targets;
- all five artwork presentations and both follow modes;
- missing artwork, stopped playback, and repeated device/window recreation;
- hardware/software/CPU renderer fallback, 4K animated media, resident
  cover/media reuse, and zero warmed scene uploads during animation-only
  invalidation;
- keyboard navigation plus application-defined foobar2000 shortcuts;
- package installation into a clean foobar2000 2.x profile.

## Package workflow

```mermaid
flowchart LR
  T["test-layouts.ps1"] --> B["build-and-package.ps1\nRelease · x64"]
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
