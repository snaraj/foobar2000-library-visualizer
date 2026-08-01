# Music Library Visualizer

**Prerelease documentation for 0.2.27**

Music Library Visualizer is a native x64 **foobar2000 2.x Default UI**
component for browsing a large media library as a virtualized album list with
an artwork-led stage. It is deliberately a Windows/C++ component: no webview,
scripting runtime, database, network service, or runtime download is used.

Created and maintained by **Samuel Naranjo**
([snaranjohoyos@gmail.com](mailto:snaranjohoyos@gmail.com)).

> Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>

## What it does

- Displays a searchable album projection with artist, album, year, track-count,
  duration, and optional cover thumbnails.
- Changes the projection order between **Artist / Album / Year**, **Folder
  Structure**, **Album**, **Artist**, **Genre**, and **Year**, in either sort
  direction.
- Follows either the shared foobar2000/browser selection (the default) or the
  now-playing track.
- Keeps selection, focus, playback integration, and artwork navigation in one
  Default UI element.
- Rebuilds its library model asynchronously when the Media Library changes.
- Staggers panel creation and `on_library_initialized` behind a dedicated
  1,100 ms cold-start debounce. Item callbacks received before the SDK reports
  the Media Library initialized stay folded into that startup wait, so
  `get_all_items()` cannot publish a partial album or artwork representative.
  After initialization, later mutations keep their independent responsive
  280 ms debounce.
- Hydrates the bounded handle list in complete 4,096-handle
  `metadb_v2::queryMulti` windows. Cancellation is observed between SDK calls,
  callbacks may arrive in any order, and each window is consumed in original
  source order only after complete indexed coverage, so cold per-handle cache
  state cannot split one release into singleton albums.
- Defers library enumeration, projection building, and artwork preparation
  while hidden; all hidden notifications collapse into one latest-state
  catch-up when the panel is shown.
- Offers an opt-in selected-album artwork backdrop that reuses the already
  accepted cover bytes, prepares one bounded 768-pixel blurred derivative off
  paint, and retains the album-derived material as its coherent fallback.
- Keeps the SDK GDI+ runtime alive for the process so bounded raw media workers
  can never publish or retire a prepared frame after graphics shutdown.

## Artwork presentations

The artwork context menu exposes five modes. The stage can draw fewer covers
when space is constrained, but its work set never exceeds the policy limit.

| Menu label | Engine mode | Maximum visible covers | Prefetch radius | Transition |
|---|---|---:|---:|---|
| Spotlight | Single Cover | 1 | 1 | No |
| CD Binder Flip | CD Binder Flip | 4 | 4 | Yes |
| Cover Flow | Cover Flow | 7 | 7 | Yes |
| Collector Shelf | Shelf | 24 | 16 | Yes |
| Mosaic Wall | Mosaic Wall | 64 | 48 | No |

## Install

1. Download `foo_library_visualizer.fb2k-component` from the release assets.
2. In foobar2000 2.x, install the component package (for example, double-click
   the package or use **File → Preferences → Components → Install…**).
3. Restart foobar2000 when prompted.
4. In Default UI layout editing, add **Library Visualizer** from the Media
   Library Viewer elements, then leave layout-edit mode to use the panel.

The package must contain exactly one file:

```text
x64/foo_library_visualizer.dll
```

This component is x64-only. It is intended for foobar2000 2.x on Windows 10
or 11. It registers only a Default UI/library-viewing element: it does not
register an input, decoder, DSP, resampler, output, or audio-data processing
service and therefore does not alter playback samples or playback quality.

## Use the panel

Click an album row to select it; double-click it or press `Enter` to play the
album. Press `Right` to expand its inline track list, use `Up`/`Down` to move
through tracks, press `Enter` to begin playback at the focused track, or press
`Shift+Enter` to add that track directly to foobar2000's playback queue.
Expansion re-anchors the album header and as many useful track rows as fit,
including for albums near the end of the library. `Left` collapses the
expanded album and restores focus to its album row. Pressing `Right` again
while inside an expanded album collapses it and advances to the next album,
ready for another `Right` to open it.
Click the left or right half of the artwork stage or use the mouse wheel over
it to move between albums. Right-click anywhere in the panel for the full menu.
**Add selected track/album to playback queue** is the first command, followed
by the six grouping modes and foobar2000's native media-item actions for the
focused track or album.
The artwork stage contains covers only: it does not repeat title, artist, year,
track-count, presentation-mode, or empty-state copy.
The selected/focal cover is top-biased by a bounded 8-DIP inset instead of
floating vertically in tall panels. Binder, shelf, flow, mosaic, and spotlight
keep their distinct geometry and aspect-preserving artwork fit.
When Spotlight becomes width-limited in a tall portrait panel, the component
reclaims 85% of only the surplus trailing stage space for the album table.
It preserves the renderer's 24-DIP vertical reserve and the configured
cover-to-table padding, so the cover does not shrink or drift downward.

### Keyboard and search

| Input | Result |
|---|---|
| `Ctrl+F` or `Ctrl+L` | Focus the in-panel search field. |
| Text | Adds up to 256 search characters; projection updates after the configured debounce (120 ms by default). |
| `Backspace` | Removes one search character. Removing the final character requests full-projection restoration without debounce. |
| `Delete` | Clears search while retaining search focus and requests full-projection restoration without debounce. |
| `Esc` | Clears an active search and requests full-projection restoration; a second `Esc` leaves search focus. Outside search, clears search. |
| `Ctrl+1` … `Ctrl+5` | Choose Spotlight, CD Binder Flip, Cover Flow, Collector Shelf, or Mosaic Wall. |
| `Up` / `Down` | Previous / next album when collapsed; previous / next inline track when expanded. Every key press updates selection immediately and the bounded virtual viewport reveals the authoritative row without waiting for derived artwork or palette work. |
| `Right` | Expand the selected album, re-anchor its group, and focus its first track. When already expanded, collapse it and advance to the next album. |
| `Left` | Collapse an expanded album and restore album-row focus; otherwise move to the previous album. |
| `Page Up` / `Page Down` | Move by the current visible-row count. |
| `Home` / `End` | First / last result. |
| `Enter` | Play the selected album, or begin at the focused inline track. |
| `Shift+Enter` | Add the focused inline track directly to foobar2000's playback queue. |

Modified keys other than the documented local controls are forwarded to
foobar2000's shortcut manager. In Default UI layout-edit mode, the panel does
not claim these commands.

### Search and filtering

The sole toolbar control is a full-width search field. It has no separate clear
button or placeholder copy; when empty it shows only the magnifier icon. Typed
query text remains visible. It performs case- and
common-Latin-diacritic-insensitive token matching across the indexed artist,
album, year, genre, and folder fields without re-reading tags. Tokens may
appear in any order. Clearing the final query character, including with
`Backspace`, `Ctrl+A` then `Delete`, or `Esc`, immediately restores the full
library projection, its stable anchor, and the valid expanded-album state.
The six view/sort projections are selected from the right-click menu. The
shared core also supports exact artist and genre filters,
inclusive year ranges, and an unknown-year option through `LibraryQuery`; those
filters are available to integration work but are not separate on-panel
controls in 0.2.6.

### Follow modes

Open the context menu and use **Browse → Selection follows** to choose:

- **Follow foobar2000 / browser selection** — default; shared selection changes
  the focused album.
- **Follow now playing** — playback track changes the focused album.

If the target does not exist in the current projection, the current selection
is retained.
When this panel receives keyboard focus, it reacquires foobar2000's shared
selection holder and republishes its highlighted album as the complete
existing disc/track-sorted handle list, not only the artwork representative.
Navigation publishes that bounded list on a fixed, non-restarting 64 ms
handoff boundary, so continued input cannot indefinitely delay other
selection-following panels. At most 256 valid unique handles are published in
their existing album order. Palette extraction and artwork-request
recalculation retain the separate trailing 240 ms quiet boundary and therefore
run only for the final settled target. An unfocused Library Visualizer never
steals the shared selection.

### Context-menu configuration

The right-click menu puts the selected-item queue action first, then groups
the remaining user-facing controls by intent:

- **Add selected track/album to playback queue** is a direct root action whose
  label and captured handle set follow the focused inline track or selected
  album.
- **Media** contains Play and **More foobar2000 actions...**. The potentially
  expensive SDK action list is collected and built only after that last
  command is chosen, while preserving the original track-versus-album target.
- **Browse** contains Library order, explicit Ascending/Descending sort
  direction, Selection follows, wrap navigation, and Clear current search.
- **Appearance** contains Artwork presentation, Columns, direct **Layout and
  density** values, and Smooth cover transitions.
- **Background → Source** contains the mutually exclusive album material,
  album-artwork backdrop, and custom-media sources plus the choose/replace
  action. **Background** directly contains the applicable artwork
  blur/opacity values, Album tint, Dark overlay, animated-media playback, and
  background reset.
- **Maintenance** contains Refresh library index and Reset panel settings to
  defaults. **Diagnostics** contains the default-off Console controls.

Exclusive choices use native radio marks, independent toggles use checks, and
irrelevant or unavailable actions are disabled. Numeric controls use direct,
bounded values rather than repeated increase/decrease commands, with the
current value in the submenu title. Selecting the active value is an exact
no-op. View/sort choices rebuild only the projection; play, queue, wrap, and
diagnostic changes do not advance artwork generations or repaint; appearance
changes invalidate only the required stage/table/layout region. Library
refresh is deferred until the menu has closed.

All configuration remains persisted and normalized with the Default UI
element. The ordinary menu intentionally exposes visual and interaction
choices, not implementation tuning: thumbnail size, overscan, prefetch,
cache budgets, transition duration, and search debounce retain bounded
normalized defaults. This keeps routine settings understandable and prevents a
casual menu change from defeating the component's large-library work bounds.

The **Diagnostics** submenu has a default-off **Console diagnostics** toggle
and a manual **Log current snapshot to Console** command. Output goes only to
foobar2000's in-memory Console. Automatic records are fixed-memory,
rate-limited to an initial four-record burst and one refill every five
seconds, and coalesce the same event for ten seconds with a later suppression
count. Records contain only allowlisted lifecycle/state names and bounded
numeric counts. They never contain library tags, file paths, selected media,
artwork, URLs, credentials, or lyric/content text, and the component never
creates a diagnostic log file. Toggling diagnostics does not rebuild the
library, projection, artwork cache, background decoder, or retained renderer.
The manual snapshot also reports `renderer=hardware`,
`renderer=software-fallback`, or `renderer=unavailable`, plus the bounded GPU
cache count, bitmap create/allocation count, same-size update count, cumulative
uploaded-byte count, native target/text resource creation, Direct2D primitive
draws, and DirectWrite draws. Backend selection or fallback uses the
separate fixed-memory, rate-limited `renderer-backend` event; taking a manual
snapshot does not consume that event's allowance, and animation frames never
produce per-frame Console output.

The stage background defaults to the album-derived material. **Album artwork
backdrop** is an explicit opt-in source. It reuses the authoritative encoded
owner already accepted for the selected render-class-0 cover, so it neither
starts a second host artwork request nor reads a live GDI+ cover during paint.
A process-pinned latest-only worker prepares an aspect-correct derivative with
a maximum 768-pixel edge. Exact library, selection, album, artwork-source, and
blur identity rejects stale results; scrolling and resize alone do not restart
it. Initial, missing, failed, stale, new-album, and new-source work uses the
existing derived material. During blur adjustment only, the last coherent
derivative remains visible while its exact same-album and same-encoded-owner
replacement is pending or hidden/deferred; it can never cross a library,
selection, album, or artwork-source authority change. Opacity is a draw-time
scalar.

Applying identical normalized settings is a true no-op. Opacity-only live
replacement invalidates the stage composition only. Blur-only replacement
reuses the already accepted encoded owner and does not request host artwork or
custom media, change the art budget, rebuild the projection/library/layout, or
alter a timer.

An optional local still, animation, or video may instead be selected as the
backdrop. Media type is determined from bounded file signatures rather than
the filename extension, so a GIF or WebP saved with a `.png` name is still
routed by its real bytes.
GIF/APNG support is self-contained; WebP decode uses the optional Windows WIC
WebP codec and is unavailable when that operating-system codec is absent.
TIFF and HEIF-family still-image brands are routed to WIC before generic
ISO-BMFF video. Unknown signatures receive only a bounded, off-window-thread
WIC attempt and otherwise fail closed; they never trigger a synchronous Media
Foundation capability probe.
Decoded media and cover frames are cached before paint and uploaded once into
a bounded Direct2D bitmap domain. All five artwork modes, transitions,
toolbar/header, virtual rows, scrollbar, shapes, and text then draw as native
Direct2D/DirectWrite commands; rapid input transforms/composites resident
bitmaps instead of rerasterizing and uploading a full-size CPU scene layer.
GIF/WIC/video changes reuse or replace only the bounded GPU bitmap identity
they affect. Media Foundation
keeps DXVA available and retains its CPU decoder fallback. Album-palette tint,
the readability scrim, fixed-cost vignette, and every cover presentation keep
their existing order. A reduced-motion setting freezes animated media on its
first coherent frame. Missing, malformed, oversized, unsupported media, or an
unavailable Direct2D target falls back to the coherent CPU renderer.
Timer-driven GIF/WIC presentation is capped at 30 Hz with a 34 ms floor. The
panel preserves the source timeline, skips complete animation cycles in O(1),
walks at most one frame table after a stall, and uploads/invalidates only the
final due frame. A 20 ms source cadence therefore cannot force 50 UI
presentations per second. Video remains decoder-notification driven.

| Persisted setting or bound | Default | Allowed range / values |
|---|---:|---|
| Row height | 30 DIP + bounded 10% breathing room | 20–80 DIP configured; 22–80 DIP rendered |
| Thumbnail size | 42 DIP | 20–160 DIP |
| Artwork region | 55% | 20–85% |
| Cover-to-table padding | 0 DIP | 0–96 DIP |
| Row overscan | 4 rows | 0–64 |
| Album prefetch | 24 | 0–256 |
| Artwork-cache entries | 192 | 8–1,024 |
| Artwork-cache size | 256 MiB | 16 MiB–1 GiB |
| Animation duration | 360 ms | 80–2,000 ms |
| Search debounce | 120 ms | 0–1,000 ms |
| Stage tint | 24% | 0–100% |
| Stage readability scrim | 34% | 0–100% |
| Album-art backdrop blur | 40% | 0–100% |
| Album-art backdrop opacity | 50% | 0–100% |

The menu exposes row height, artwork region, cover-to-table padding, stage
tint, dark overlay, and the album-art backdrop blur/opacity directly. The
remaining numeric rows above are internal bounded defaults and are reset by
**Maintenance → Reset panel settings to defaults**.

See [Architecture](docs/architecture.md), [Testing and release](docs/testing-and-release.md), and [Contributing](CONTRIBUTING.md).

## Scale and responsiveness

The library snapshot admits at most 250,000 unique album records. A 10,000+
album library remains responsive because building, querying, rendering, and
artwork all have different bounded responsibilities:

```mermaid
flowchart LR
  SDK["foobar2000 Media Library"] --> B["Library worker\nDB batch · sanitize · dedupe · fold · cancellable sort"]
  B --> S["Immutable album snapshot\n≤ 250,000 records"]
  S --> O["Six index-only view orders"]
  S --> Q["Latest-wins projection worker\nquery + stable-token map"]
  O --> Q
  Q --> D["O(1) album drilldown\n≤256 tracks for one album"]
  D --> V["Virtual rows\nvisible rows + ≤64 overscan per side"]
  V --> A["Prioritized artwork queue\nvisible work before prefetch"]
  A --> C["LRU cache with entry + byte budgets"]
  C --> R["Bounded artwork mode\n1–64 covers"]
  M["Optional signature-routed media\nstill · GIF/APNG/WebP · MP4"] --> R
```

No paint call enumerates the Media Library, sorts records, folds search text,
or decodes artwork. The last coherent snapshot/frame remains available while a
new asynchronous generation is being prepared.

Hidden panels also retain that coherent snapshot without starting new large
work. Library mutations supersede and cooperatively cancel an active scan,
search/view projection state remains latest-only, and artwork work is deferred;
showing the panel resumes one current library/projection/artwork transaction.

Typography uses Segoe UI with bounded family fallback for symbol-heavy
metadata, single-line ellipsis, and fixed row-height ownership.
Version 0.2.27 bounds runtime metadata hydration to complete 4,096-handle
cancellation windows and replaces per-frame artwork vector scans with
fixed-storage row/class and bitmap/revision indexes. The 512-entry GPU
working-set cap and coherent CPU fallback remain unchanged. Version 0.2.26
promotes the selected track/album queue action to the first root command
without changing its native queue path.
Version 0.2.25 groups the mutually exclusive choices under **Background →
Source** and exposes the applicable artwork blur/opacity controls once,
directly under Background, without changing rendering or work budgets.
Version 0.2.24 adds the opt-in selected-album artwork backdrop, exact
live-configuration effect classification, and bounded derivative-only
preparation without changing virtualization or cover-request budgets. Version
0.2.23 publishes the selected album's complete, already sorted
`RuntimeAlbum::tracks` list on a fixed non-restarting 64 ms boundary. The
handoff uses a fixed 256-entry plan, filters invalid or duplicate handle
identities without reordering, and performs no library-wide work. Palette and
artwork work alone retain the trailing 240 ms final-target boundary.
Version 0.2.21 makes context-menu opening independent of native action-provider
enumeration, groups every user-facing setting by intent, replaces ambiguous
sort/toggle labels with radio/check semantics, and routes each command only to
its required projection, artwork, timer, or dirty-region work.
It also replaces the hybrid GDI+ scene upload with native Direct2D/DirectWrite,
uses retained immediate presentation to avoid blocking the UI thread on display
pacing, keeps decoded media/covers GPU-resident after warm-up, and defers both
creation-time and library-initialized enumeration behind a dedicated 1,100 ms
cold-start deadline. Snapshot admission and its timer callback both require the
SDK library to be initialized; pre-initialization item batches cannot publish a
partial album/artwork generation. Normal post-initialization library changes
still coalesce for only 280 ms. The worker hydrates every bounded handle
through complete 4,096-handle `metadb_v2::queryMulti` windows; arbitrary
callback order is normalized by source index inside each window, cancellation
is observed between SDK calls, and incomplete coverage retains the last
coherent album/track/artwork generation.

Version 0.2.18 makes the manual Console snapshot expose the bounded Direct2D
cache count and existing bitmap-create, same-size-update, and uploaded-byte
counters. Renderer transitions remain on their separate rate-limited event.

Version 0.2.17 prepares the complete unique bitmap working set before
`BeginDraw`, so CPU locks, GPU uploads, target resources, and LRU admission
never enter an open presentation frame. Aggregate frame admission shares the
512-entry/256 MiB cache limits; an oversized combination fails coherently
instead of evicting the same resources back and forth. Every failed `EndDraw`
now drops the entire target domain, not only known device-loss codes.
The second full-size legacy CPU backbuffer is allocated only after Direct2D
actually fails and is retired when hardware presentation recovers. Renderer
selection uses its own fixed-memory, rate-limited `renderer-backend`
diagnostic event.

Version 0.2.16 made the retained compositor hardware-first. It creates an
explicit hardware Direct2D window target, falls back to a software Direct2D
target, and retains the complete CPU renderer if neither target is available.
The stable stage/table/chrome layer preserves the existing dirty-paint plan;
same-size mutations use partial `CopyFromMemory` uploads, immutable frame
identities are cached under fixed entry/byte limits, and obsolete video
identities are evicted. Temporal media is scaled and composed on Direct2D, so
an animation tick no longer redraws or uploads unchanged panel chrome. Device
loss drops the target and all target-domain resources together for coherent
recreation.

Version 0.2.15 treats rapid navigation as one latest-target transaction.
Every input changes local selection immediately and schedules one bounded
frame repaint. If another input arrives during an active transition, the
transition snaps to the new target; a 240 ms quiet window prevents the
reported ~150 ms cadence from restarting the 360 ms transition. Palette
extraction, artwork-request recalculation, and shared-selection handoff run
once after that quiet window, so twenty actions over three seconds do not
launch twenty derived-work batches.
Version 0.2.14 uses process-pinned, hard-capped raw worker lanes for hostile
noncancelable raster and Media Foundation codecs. Video has two live slots,
bounded pending work, open/sample/cancel deadlines, and same-MTA quarantine:
a codec that ignores cancellation consumes its slot permanently instead of
holding foobar2000's asynchronous task manager or shutdown. Stopping or
replacing a background revokes its notification target, signals the
reference-counted session, and returns immediately. The decoder constructs
each immutable GDI+ frame before publication and retires replaced buffers off
the window thread. Background preparation is generation-safe and keeps the
last coherent GIF/video active until a raster or first video poster is ready.
An 80 ms resize debounce and retained-capacity reuse keep 4K surface
allocation out of `WM_SIZE` storms and `WM_PAINT`; animated paint draws only
prepared resources and copies the dirty stage rectangle.

Version 0.2.12 makes every worker-to-window handoff recoverable. If the SDK
main-thread dispatcher cannot accept a completed library/projection job, the
immutable result is parked in a bounded, token-checked bridge and delivered by
a private window wakeup; job ownership therefore cannot remain permanently
`running`. A completion whose panel has already disappeared is retired on a
CPU worker rather than releasing a large snapshot from the UI callback.
Artwork receiver dispatch failure follows the same window recovery path:
the receiver only marks a thread-safe failure mailbox, while the window thread
cancels the bounded pending set, resubmits the current visible generation, and
repaints any cache hit whose notification was lost.

Version 0.2.11 moves initial, search, and view/sort projection construction
onto one cancellable latest-wins worker. Each immutable publication contains
its complete query results and stable-token maps; stale, failed, cancelled, or
incomplete work retains the prior runtime/view. The SDK handle-list snapshot
moves directly from `get_all_items()` to the worker without a second O(N)
window-thread pointer copy. The worker hydrates that list with one database
batch rather than depending on per-handle metadata-cache warmth or performing
file-by-file I/O. Superseded query/map scans and every library sort have bounded
cancellation checkpoints.

Selected-palette changes invalidate every retained region that consumes them:
the stage, toolbar, and bounded row viewport. Stage decode sizes now match the
actual per-mode cover/card/cell geometry instead of the full stage, including
cell-sized 4K Mosaic requests. The cache enforces the documented 16 MiB /
8-entry floor, trims with one LRU plan, and advances cancellation before an
empty projection returns. Thumbnail-disabled layouts do not request table art.

Version 0.2.10 propagates the Win32 paint dirty rectangle through region
dispatch, virtual-row enumeration, retained-buffer updates, and the final
blit. A one-row invalidation therefore redraws only the intersecting row and
does not execute the stage, toolbar, header, or full-surface renderer.
Animation and background ticks invalidate only the stage, and artwork
completions invalidate either the stage or the exact visible album row.
The retained 4K backbuffer is reused instead of being recreated for each
temporal frame.

Held navigation animates the first isolated step, then retargets without
restarting transitions while input remains inside the 240 ms quiet window.
Row/stage presentation stays frame-bounded; complete selection publishes at
most once per fixed 64 ms boundary, while palette and artwork settle once on
the final authoritative target.
Superseded library builds are cancelled at worker checkpoints, old immutable
runtime/projection storage is retired on a CPU worker, and visible stage and
viewport artwork is submitted before prefetch/overscan work. Cache admission
is constant-time until eviction is actually required. View-only changes retain
compatible in-flight artwork as cache-warming work instead of restarting the
queue; at its 96-operation cap, current visible work evicts stale/speculative
work first, while speculative work never evicts presentation work.

Library refresh publication no longer destroys the previous O(N) state on the
window thread. Search and explicit view/sort changes retain the prior coherent
projection until one complete generation-stamped replacement is ready, then
publish it with a bounded UI-state update and shared-pointer swap.

Version 0.2.9 keeps every rapid `Up`/`Down` selection authoritative on the
input path, then coalesces palette recomputation, artwork scheduling, shared
selection handoff, and broader repaint work to at most one 16 ms frame. The
viewport reveal stays synchronous, repaints only affected row bands while its
origin is stable, and repaints the bounded row viewport when that origin moves.
This preserves native-feeling response without dropping input or expanding the
virtual-row work set. Empty-query transitions bypass search debounce so clearing by
`Backspace`, `Ctrl+A` then `Delete`, or `Esc` cannot leave a stale filtered
projection. If projection work fails, the previous coherent query/view remains
published; a failed debounce timer requests the same worker immediately.
Version 0.2.8 constructs the bounded track-to-album lookup on the same
cancellable CPU worker as the immutable runtime snapshot. Main-thread
publication is now a constant-time shared-pointer swap plus bounded UI state
updates, even when the retained library reaches one million tracks. A complete
lookup is generation-stamped; partial, cancelled, and stale indexes cannot be
published. Version 0.2.7 makes horizontal drilldown traversal continuous, adds
the track-only `Shift+Enter` queue shortcut and selected-track playback-queue
action, and strengthens expanded-group focus styling without changing
the virtual-row or artwork work bounds. Version 0.2.6 adds byte-authoritative
TIFF and HEIF-family routing, installed-
codec fallback probes, and Windows-length media paths. Version 0.2.5 tightens
complete-row virtualization, expanded-group anchoring,
keyboard/wheel focus coherence, native foobar2000 context actions, direct
numeric menus, Unicode repair, and signature-routed background media. Version
0.2.4 added the optional bounded, cached backdrop without moving file I/O or
decoding into paint. Version 0.2.3 retains the 0.2.2 browser text-size and brightness improvements
and adds inline track rows without creating a second library-sized projection.
Track labels and durations are captured by the worker in the immutable runtime
snapshot, so expanding an album never reads tags during paint. Version 0.2.2
raised browser text sizes by roughly 6–8% and brightened bounded
primary, secondary, and header tones without changing virtualization. The
density policy adds up to 10% vertical breathing room while retaining the
80-DIP maximum and virtual-row work bound.
The artwork surround uses cached album-palette colors in a deterministic
layered frame: offset depth, dark matte, palette glow, dark edge, selected
accent, and directional highlight/depth. Geometry is bounded by DPI and the
cover's short edge, and tiny thumbnails suppress detail. Direct2D reuses the
retained brush; CPU fallback reuses one panel-lifetime path plus cached
brushes/pens. It does not decode artwork or allocate frame resources in paint.

## Build from source

Requirements:

- Windows 10 or 11
- Visual Studio 2022 Build Tools or Visual Studio 2022
- MSVC v143 x64 tools, C++ ATL, and a Windows SDK
- PowerShell 5.1 or newer
- 7-Zip 19 or newer for the pinned SDK and WTL archives
- `tar` on `PATH` for package auditing (Windows 10/11 normally supplies it)

`build-dependencies.lock.json` pins the exact foobar2000 SDK and WTL archives,
versions, SHA-256 hashes, install directories, and required files. Bootstrap
restores those ignored build inputs under `vendor/`. Local developers may set
`FOOBAR2000_DEV_TOOLS_ROOT` to an external short path so archive downloads and
separate per-checkout build caches stay outside the source tree; clean CI uses
the same lock with repository-local ignored dependencies.

```powershell
.\scripts\bootstrap-dependencies.ps1
.\scripts\test-layouts.ps1 -Configuration Release
.\scripts\test-media-fixtures.ps1 -Configuration Release `
  -FixtureDirectory C:\path\to\media
.\scripts\build-and-package.ps1 -Configuration Release -Clean
.\scripts\audit-package.ps1 -Configuration Release
```

The build writes `packages\foo_library_visualizer.fb2k-component` and
`packages\SHA256SUMS.txt`. `audit-package.ps1` requires `tar.exe`, extracts the
archive, confirms the packaged DLL is byte-identical to the current build,
checks package layout, x64 architecture, the required
`foobar2000_get_interface` export, the checksum manifest, and the allowed
runtime-dependency set, including the in-box Windows `d2d1.dll` and
`dwrite.dll`. The explicit
fixture-directory command is optional;
`test-layouts.ps1` always runs the bundled production still/GIF/APNG/MP4 gate
and also exercises WebP when the Windows WIC WebP codec is installed, plus an
executable hardware-target smoke/reuse test for bounded bitmap
reuse and partial upload accounting. That executable also runs three named,
counter-based regression profiles: a repeated maximum-realistic 4K
media/Mosaic/native-text and 250,000-album profile, a lightweight static/idle
profile, and a human-burst
profile covering twenty actions over three seconds, held keys, fast wheel
input, and rapid source/view generations. The runner rejects a missing or
non-passing `perf_profile=` record. The 4K record reports p50/p95/p99/max
preparation and presentation time, a 120 Hz missed-frame count, and
post-warm-up uploads/allocations; time is telemetry while residency/work counts
are deterministic acceptance gates. A profile can be replayed directly with
`build\x64\Release\tests\gpu_render_bridge_tests.exe
--performance-profile maximum-realistic` (or `lightweight-static` /
`human-burst`); pass/fail does not depend on a wall-clock benchmark.

Normal branch and pull-request builds retain the audited package as a
short-lived Actions artifact. Pushing a tested `v0.x.y` tag whose value matches
the component declaration performs a fresh build and audit, then publishes the
`.fb2k-component` and `SHA256SUMS.txt` as permanent GitHub Release assets.

See [PUBLISHING.md](PUBLISHING.md) for the dependency, CI, versioning, and
GitHub release policy.

## License

Original source is MIT licensed. Vendored components retain their own licenses;
see `vendor/THIRD_PARTY_NOTICES.md`.
