# Music Library Visualizer

**Prerelease documentation for 0.3.2**

Music Library Visualizer is a native x64 **foobar2000 2.x Default UI**
component for browsing a large media library as a virtualized album list with
an artwork-led stage. It is deliberately a Windows/C++ component: no webview,
scripting runtime, database, network service, or runtime download is used.

![Simple navigation behavior](docs/simple-navigation-behavior.gif)

------

<p align="center">
  <img src="docs/simple-navigation-behavior.gif" alt="Simple navigation behavior" />
</p>

<p align="center">
  <em>Simple navigation behavior.</em>
</p>

Created and maintained by **Samuel Naranjo**
([snaranjohoyos@gmail.com](mailto:snaranjohoyos@gmail.com)).

> Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>

## Table of contents

- [Visualizations](#)
- [In depth breakdown](#what-it-does)
- [Artwork presentations](#artwork-presentations)
- [Install](#install)
- [Use the panel](#use-the-panel)
  - [Keyboard and search](#keyboard-and-search)
  - [Search and filtering](#search-and-filtering)
  - [Follow modes](#follow-modes)
  - [Context-menu configuration](#context-menu-configuration)
- [Scale and responsiveness](#scale-and-responsiveness)
- [Build from source](#build-from-source)
- [License](#license)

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
- When the first nonempty projection publishes, its normalized fallback focus
  becomes the authoritative selected row before follow, backdrop, or artwork
  scheduling. The initial table and artwork stage therefore render without a
  keyboard or pointer repair input.
- Hydrates the bounded handle list in complete 4,096-handle
  `metadb_v2::queryMulti_` windows. Cancellation is observed between SDK calls,
  callbacks may arrive in any order, and each window is consumed in original
  source order only after complete indexed coverage, so cold per-handle cache
  state cannot split one release into singleton albums.
- Defers library enumeration, projection building, and artwork preparation
  while hidden; all hidden notifications collapse into one latest-state
  catch-up when the panel is shown.
- Uses the selected album artwork as the default stage backdrop. The exact
  accepted render-class-0 resident and its stable admission token remain
  authoritative even when optional encoded cover bytes are unavailable.
  **Artwork blur** directly reuses the clear resident at 0%, prepares one
  bounded latest-only derivative for 1-99%, and uses the accepted palette mean
  at 100%. **Tint** and **Glass strength** compose at draw time without changing
  cover-request or cache budgets.
- Lets the horizontal album/table divider be dragged directly. Cached artwork
  scales during the preview and only the committed artwork-region percentage
  schedules one artwork-request recalculation, so rapid pointer input remains
  bounded.
- Offers seven display-only Single Cover sizes from 40% through the existing
  100% maximum, plus direct border-weight, cast-shadow, and border-tone
  controls. These choices alter only bounded draw geometry and never create a
  new decode size, render class, or cache identity.
- Gives the full-width search surface a 36-DIP default and a directly draggable
  top edge. Its full-width resize seam stays visually empty, and the field begins
  below the seam's actual scaled hit strip at every DPI. Preview math is O(1)
  and coalesces a browser-only repaint on the existing non-restarting 16 ms
  frame boundary. Release persists the final
  height and refreshes the bounded artwork working set once.
- Lets adjacent visible table columns be resized from their header separators.
  One packed preference profile survives responsive column hiding without
  expanding row or paint work.
- Scrolls one overflowing title after an 800 ms default dwell. A hovered album
  or expanded-track title has precedence; otherwise the visible highlighted
  album or focused track scrolls. One bounded owner shares the existing
  animation timer, and a direct 1.1-second preset plus other delays are
  available.
- Requests the selected Single Cover on the fixed 64 ms handoff while leaving
  palette and full prefetch work on the 240 ms quiet boundary. Until the exact
  cover is resident, one same-library coherent cover remains visible instead
  of a blank placeholder.
- Keeps the SDK GDI+ runtime alive for the process so bounded raw media workers
  can never publish or retire a prepared frame after graphics shutdown.

## Artwork presentations

The panel context menu exposes two deliberate presentations. The stage may
draw fewer Mosaic cells when space is constrained, but its draw and request
sets never exceed the fixed policy bounds.

| Presentation | Visible covers | Prefetch radius |
|---|---:|---:|
| Single Cover | 1 | 1 |
| Mosaic Wall | Up to 32 in the current 8×4 grid; 64 hard policy cap | 24 default; 48 hard cap |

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
**Add selected track/album to playback queue** is the first root command,
followed by root **Play selected track/album**, then a separator and root
**foobar2000 actions...**. The remaining settings stay grouped by intent for
the focused track or selected album.
The artwork stage contains covers only: it does not repeat title, artist, year,
track-count, presentation-mode, or empty-state copy. Drag the slim horizontal
divider between the stage and album browser to resize both regions; the main
cover scales immediately from the coherent cached bitmap, while decode/request
work is committed once when the drag ends. **Single Cover** keeps the selected
art near the top with a bounded inset. Its size menu offers six smaller display
rectangles plus the previous 100% maximum; decode and cache targeting continue
to use that maximum. **Mosaic Wall** keeps a stable cell window while selection
remains inside it, then advances by the minimum whole rows needed. The selected
cell draws last with a lifted halo and is hit-tested first, making the active
album clear without expanding the working set. Both presentations share
bounded border-weight, cast-shadow, and border-tone controls on the native
Direct2D and coherent CPU paths.

### Keyboard and search

| Input | Result |
|---|---|
| `Ctrl+F` or `Ctrl+L` | Focus the in-panel search field. |
| Text | Adds up to 256 search characters; projection updates after the configured debounce (120 ms by default). |
| `Backspace` | Removes one search character. Removing the final character requests full-projection restoration without debounce. |
| `Delete` | Clears search while retaining search focus and requests full-projection restoration without debounce. |
| `Esc` | Clears an active search and requests full-projection restoration; a second `Esc` leaves search focus. Outside search, clears search. |
| `Ctrl+1` / `Ctrl+2` | Choose Single Cover / Mosaic Wall. Other modified number keys are forwarded to foobar2000 shortcuts. |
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
controls in the current panel.

The full-width search surface defaults to 36 DIP. Drag its top edge up or down
to give the album rows more room or make the search target taller. Pointer
motion performs only clamped O(1) layout arithmetic and requests a browser-only
repaint through the existing non-restarting 16 ms frame boundary; it does not
invalidate the artwork stage or start artwork, library, projection, background,
cache-budget, or timer work. Release commits one normalized persisted height
and refreshes the artwork working set once. There is no context-menu setting.

The resize seam itself is invisible and spans the full panel width; the search
field begins below its actual DPI-scaled hit strip. Navigation and reveal count
only complete rows, while paint and hit testing may admit at most one clipped
trailing row after a complete row fits. That fixed extra row consumes the
fractional viewport remainder above the toolbar instead of leaving a black band.

Drag a separator in the column header to resize its two adjacent visible
columns. The preview uses fixed-size arithmetic, honors DPI-scaled minimums,
and commits one compact persisted width profile; temporarily hidden responsive
columns retain their preferences.

Album and expanded-track titles remain clipped with an ellipsis when they fit
or do not own the marquee. After the configured dwell - 800 ms by default - one
overflowing title scrolls smoothly. The album or track title under the pointer
has precedence, including when it fits; without that pointer target, the
visible highlighted album or focused expanded track owns the marquee. Moving
to another title, changing focus/selection, scrolling it out of view, or leaving
the table resolves the one latest owner. **Appearance → Title scroll delay**
includes a direct 1.1-second choice. Owner acquisition is coalesced outside
paint and measures the title once with DirectWrite and once with GDI+, storing
the larger extent so Unicode, emoji, and combining text keep one overflow
decision across render backends. Animation uses the existing shared timer, and
only the owning virtual row is invalidated.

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
their existing album order. The same fixed boundary requests only the newest
selected render-class-0 cover; it does not start the broader prefetch set.
Palette extraction and full artwork-prefetch recalculation retain the separate
trailing 240 ms quiet boundary and therefore run only for the final settled
target. While that exact cover is pending, Single Cover may present one
same-library coherent owner. A library-authority change or switching to Mosaic
clears it immediately. An unfocused Library Visualizer never steals the shared
selection.

### Context-menu configuration

The right-click menu keeps the common selected-item commands flat at the root,
then groups configuration and utility controls by intent:

- **Add selected track/album to playback queue** is a direct root action whose
  label and captured handle set follow the focused inline track or selected
  album.
- **Play selected track/album** is the next root action with the same captured
  target.
- After a separator, root **foobar2000 actions...** lazily collects and builds
  the potentially expensive native SDK action list only when chosen, preserving
  the original track-versus-album target. There is no **Media** flyout.
- **Browse** contains Library order, explicit Ascending/Descending sort
  direction, Selection follows, wrap navigation, and Clear current search.
- **Appearance** contains the two Artwork presentation choices, Columns, and
  direct **Layout and density** values, seven **Album cover size** choices,
  **Artwork frame** controls, and **Title scroll delay**. Column
  widths and the stage/table divider can also be dragged directly. Search-
  surface height is adjusted only from the surface's top edge; it intentionally
  has no menu setting.
- **Background → Source** contains the mutually exclusive **Album artwork** and
  **Custom image or video** sources plus the choose/replace action.
  **Background** contains **Artwork blur**, **Glass strength**, **Tint**,
  **Dark overlay**, **Play animated media**, and **Reset background**.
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
element. The ordinary menu intentionally exposes understandable visual and
interaction choices, not implementation tuning: thumbnail size, overscan,
prefetch, cache budgets, and search debounce retain bounded normalized
defaults. This prevents a casual menu change from defeating the component's
large-library work bounds.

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

The stage background defaults to **Album artwork**. Its authority is the stable
admission token of the exact selected render-class-0 cache resident. Optional
`sourceData()` is probed once per stable resident token; its address or
availability is never authority, and no second host request is started. At 0%,
CPU paint aspect-fills that exact resident. Direct2D requires the same admitted
row/class-0 identity immediately after stage-artwork collection and before row
collection, resource preparation, or `BeginDraw`. A miss rejects the GPU
attempt before any partial presentation and selects one full-quality CPU render,
so the frame is not double-rendered. No backdrop derivative or additional GPU
identity is created. At 100%, the stage uses the uniform mean computed during
the already accepted palette scan, so no spatial detail or derivative remains.

After that exact backdrop preflight, frame preparation establishes the HWND
target size and retained-content domain before choosing the effective dirty
region. A new, recreated, or resized target expands a partial invalidation to
the full client so every retained pixel is initialized; a stable same-size
target keeps the original bounded partial work. Bitmap/text preparation and
`BeginDraw` remain after the identity preflight. If the single forced-full GPU
attempt fails, the full-quality CPU renderer paints the original partial region.
The original `BeginPaint` HDC clip determines whether one full-client no-erase
recovery paint is queued: only a simple clip covering the complete client counts
as full, while complex or disjoint clips remain partial. A logically incomplete
GPU scene is balanced through `EndDraw` and rejected with `end_frame(false)`,
which discards the complete target domain instead of retaining partial pixels.
When the paint plan excludes the stage, custom-media selection, GPU admission,
and drawing are skipped entirely.

Values from 1-99% prefer the resident's encoded bytes. When they are absent, or
when encoded preparation fails, the main thread may copy the same accepted
resident once as 32-bit PArgb, capped at a 2,048-pixel edge and admitted only
after the existing navigation-settle or an explicit user boundary. Scaling and
the established three-pass blur then run only on the process-pinned latest-only
worker at a maximum 768-pixel working edge. The worker compacts a successful
pixel owner to that bound for later reblur. An encoded failure may make only one
pixel-path retry for the same authority; pixel failure does not loop. This path
does not re-request host artwork, decode during paint, or create another artwork
request, render class, cache entry, or GPU identity.

Exact library, selection, album, stable-resident-token, source, and blur
identity reject stale results; scrolling and resize alone do not restart
unchanged ownership. Initial, missing, failed, stale, new-album, and new-source
work uses a clean palette fallback with no decorative bars or geometric
overlays. During a blur adjustment only, the previous derivative may remain
visible while the exact same-authority replacement is pending or hidden and
deferred. It is never retained across a library, selection, album, resident-
token, or source-authority change.

The prepared backdrop is drawn at full alpha, followed by bounded **Tint** and
**Glass strength** composition. Identical normalized settings are a true no-op.
Applicable changes invalidate at most the stage: Tint applies to either source,
Glass strength and Artwork blur apply only to Album artwork, and Dark overlay
applies only to Custom image or video. A scalar irrelevant to the active source
causes no render work. An applicable blur-only change reuses the already
accepted resident authority and does not request host artwork or custom media, change
the art budget, rebuild the projection, library, or layout, or alter a timer.

An optional local still, animation, or video may instead be selected as the
backdrop. Media type is determined from bounded file signatures rather than
the filename extension, so a GIF or WebP saved with a `.png` name is still
routed by its real bytes.
Only drive-qualified regular local files are accepted. UNC and device-namespace
paths, plus any path containing a reparse component (including a local symlink
or junction), are rejected before decode. Raster classification and decode use
one retained byte image; video retains a read authority and locked path
ancestors for the worker lifetime so the pathname cannot be replaced between
validation and use.
GIF/APNG support is self-contained; WebP decode uses the optional Windows WIC
WebP codec and is unavailable when that operating-system codec is absent.
TIFF and HEIF-family still-image brands are routed to WIC before generic
ISO-BMFF video. Unknown signatures receive only a bounded, off-window-thread
WIC attempt and otherwise fail closed; they never trigger a synchronous Media
Foundation capability probe.
Decoded media and cover frames are cached before paint and uploaded once into
a bounded Direct2D bitmap domain. Both artwork presentations, toolbar/header,
virtual rows, scrollbar, shapes, and text draw as native
Direct2D/DirectWrite commands; rapid input transforms resident bitmaps instead
of rerasterizing and uploading a full-size CPU scene layer. GIF/WIC/video
changes reuse or replace only the bounded GPU bitmap identity they affect.
Media Foundation keeps DXVA available and retains its CPU decoder fallback.
Album-palette tint and the readability scrim remain bounded. A reduced-motion
setting freezes animated media on its first coherent frame. Missing, malformed,
oversized, or unsupported custom media falls back to the clean stage instead of
silently switching sources; an unavailable Direct2D target falls back to the
coherent CPU renderer.
Timer-driven GIF/WIC presentation is capped at 30 Hz with a 34 ms floor. The
panel preserves the source timeline, skips complete animation cycles in O(1),
walks at most one frame table after a stall, and uploads/invalidates only the
final due frame. A 20 ms source cadence therefore cannot force 50 UI
presentations per second. Video remains decoder-notification driven.

| Persisted setting or bound | Default | Allowed range / values |
|---|---:|---|
| Row height | 30 DIP + bounded 10% breathing room | 20–80 DIP configured; 22–80 DIP rendered |
| Thumbnail size | 42 DIP | 20–160 DIP |
| Single Cover display size | 100% | 40%, 50%, 60%, 70%, 80%, 90%, 100%; maximum decode target unchanged |
| Artwork border weight | Defined | Off through Maximum; draw-time only |
| Artwork cast shadow | Balanced | Off through Maximum; draw-time only |
| Artwork border tone | Album accent | Album accent, adaptive contrast, bright neutral, dark neutral |
| Title-scroll delay | 800 ms | 400, 600, 800, 1,100, 1,500, or 2,000 ms |
| Artwork region | 55% | 20–85%; draggable divider |
| Cover-to-table padding | 0 DIP | 0–96 DIP |
| Row overscan | 4 rows | 0–64 |
| Album prefetch | 24 | 0–256 |
| Artwork-cache entries | 192 | 8–1,024 |
| Artwork-cache size | 256 MiB | 16 MiB–1 GiB |
| Search debounce | 120 ms | 0–1,000 ms |
| Search surface height | 36 DIP | Bounded direct top-edge drag; no menu setting |
| Tint | 24% | 0–100%; either source |
| Dark overlay | 34% | 0–100%; Custom image or video only |
| Artwork blur | 40% | 0–100%; Album artwork only |
| Glass strength | 25% | 0–100%; Album artwork only |

The menu exposes row height, artwork region, cover-to-table padding, Single
Cover size, artwork-frame controls, title-scroll delay, **Tint**, **Dark
overlay**, **Artwork blur**, and **Glass strength** directly. Search-surface
height is persisted but adjusted only by dragging its top edge. Column widths
are persisted but adjusted only from their header separators. The remaining
numeric rows above are internal bounded defaults. All persisted
values return to bounded defaults through **Maintenance → Reset panel settings
to defaults**.

See [Architecture](docs/architecture.md), [Testing and release](docs/testing-and-release.md), and [Contributing](CONTRIBUTING.md).

## Scale and responsiveness

The runtime accepts an exact maximum of 1,000,000 source handles, 250,000
unique albums, and 256 unique tracks in any one album. The first item beyond
any cap rejects the complete replacement generation: no coherent-looking
prefix snapshot, track lookup, or selection can be published, and the panel
keeps its previous coherent library. The fixed album-header warning remains
visible until the latest requested generation is coherently published, so an
empty or retained index is never mistaken for a successful refresh. A 10,000+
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
  C --> R["Bounded presentation\n1 or ≤32 current Mosaic cells\n64 hard cap"]
  M["Optional signature-routed media\nstill · GIF/APNG/WebP · MP4"] --> R
```

No paint call enumerates the Media Library, sorts records, folds search text,
or decodes artwork. The last coherent immutable library/projection publication
remains available while its replacement is prepared. Backdrop and palette work
remain strict: neither may cross a library, selection, album, source, or encoded
owner authority change, except that an exact same-authority blur replacement
may temporarily retain its prior derivative while pending or visibility-
deferred. Foreground Single Cover presentation has one narrower exception:
while an exact selected cover is asynchronous, it may retain one render-class-0
cover from the same immutable library generation. That reference adds no
decode, request, or GPU-budget entry and is discarded on library change or
Mosaic presentation.

Hidden panels also retain that coherent snapshot without starting new large
work. Library mutations supersede and cooperatively cancel an active scan,
search/view projection state remains latest-only, and artwork work is deferred;
showing the panel resumes one current library/projection/artwork transaction.

Typography uses Segoe UI with bounded family fallback for symbol-heavy
metadata, fixed row-height ownership, and single-line ellipsis except for the
sole overflowing album/expanded-track title owned by the marquee.

Version 0.3.2 adds seven display-only Single Cover sizes, stronger bounded frame
controls, persistent adjacent-column resizing, and one-row hover/highlight
album/expanded-track title scrolling. It makes 0% blur reuse the exact resident,
makes 100% use the accepted uniform palette mean, and prevents rapid-navigation
blank covers by pairing a selected-only 64 ms request
with one same-library retained foreground owner. Configuration v8 appends the
size and frame values; v9 appends the compact column profile and marquee dwell.
The fixed decode, GPU, virtualization, and asynchronous-work budgets remain in
force.

Version 0.3.1 gives the full-width search surface a 36-DIP default and direct
top-edge sizing persisted through append-only configuration v7. Its O(1) drag
preview coalesces browser-only repaint on the non-restarting 16 ms frame
boundary, while release commits once and refreshes the artwork working set once;
no menu setting or per-move heavy work is added.

Version 0.3.0 reduces the artwork surface to **Single Cover** and **Mosaic
Wall**, adds the direct draggable stage/table divider, makes selected-album art
the default clean backdrop with Tint/Blur/Glass composition, and improves
ambient/contact cover shadows plus selected-Mosaic lift. The same fixed artwork,
GPU, virtualization, and asynchronous-work budgets remain in force. Version
0.2.27 bounded runtime metadata hydration to complete 4,096-handle cancellation
windows and replaced per-frame artwork vector scans with fixed-storage row/class
and bitmap/revision indexes. The 512-entry GPU working-set cap and coherent CPU
fallback remain unchanged. Version 0.2.26 promoted the selected track/album
queue action to the first root command without changing its native queue path.
Version 0.2.23 publishes the selected album's complete, already sorted
`RuntimeAlbum::tracks` list on a fixed non-restarting 64 ms boundary. The
handoff uses a fixed 256-entry plan, filters invalid or duplicate handle
identities without reordering, and performs no library-wide work. In 0.3.2 the
same boundary also requests the latest selected cover; palette and the full
prefetch set retain the trailing 240 ms final-target boundary.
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
through complete 4,096-handle `metadb_v2::queryMulti_` windows; arbitrary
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

Rapid navigation remains one latest-target transaction. Every input changes
local selection immediately and schedules bounded dirty work; the fixed 64 ms
selection/selected-cover handoff and trailing 240 ms palette/full-prefetch
settle prevent a burst from launching unbounded derived work.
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
the stage, toolbar, and bounded row viewport. Stage decode sizes match the
actual Single Cover or Mosaic cell geometry instead of the full stage,
including cell-sized 4K Mosaic requests. The cache enforces the documented
16 MiB / 8-entry floor, trims with one LRU plan, and advances cancellation
before an empty projection returns. Thumbnail-disabled layouts do not request
table art.

Version 0.2.10 propagates the Win32 paint dirty rectangle through region
dispatch, virtual-row enumeration, retained-buffer updates, and the final
blit. A one-row invalidation therefore redraws only the intersecting row and
does not execute the stage, toolbar, header, or full-surface renderer.
Animation and background ticks invalidate only the stage, and artwork
completions invalidate either the stage or the exact visible album row.
The retained 4K backbuffer is reused instead of being recreated for each
temporal frame.

Held navigation applies every local selection immediately while row/stage
presentation stays frame-bounded. Complete selection publishes at most once per
fixed 64 ms boundary, and that boundary requests only the latest selected
cover. Palette and full prefetch settle once on the final authoritative target
after 240 ms of quiet.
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
The artwork surround uses cached album-palette colors in a deterministic,
bounded frame: a broad ambient shadow, a tighter contact shadow, a minimal edge,
and an accent halo for the selected cover. Mosaic additionally lifts its
selected cell. Geometry is bounded by DPI and the cover's short edge, and tiny
thumbnails suppress detail. Direct2D reuses retained resources; CPU fallback
reuses panel-lifetime paths and cached brushes/pens. Paint never decodes
artwork. Bounded GPU preparation occurs before `BeginDraw`; the open Direct2D
frame creates and uploads no resources.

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
.\scripts\build-and-package.ps1 -Configuration Release -Clean -SkipTests
.\scripts\audit-package.ps1 -Configuration Release
```

Because `test-layouts.ps1` explicitly owns the full test phase in this sequence,
the clean packaging command uses `-SkipTests` rather than running it twice. The
script remains standalone-capable when invoked without `-SkipTests`.

For an authorized test installation, `install-for-testing.ps1` resolves and
proves normalized profile, component, destination, and backup containment. It
rejects every reparse point or junction in those directory chains, hashes the
exact existing DLL, and returns without writing when the source hash matches.
Otherwise it copies and hash-verifies that DLL in the contained backup, then
copies the build and verifies the installed hash.

The build writes `packages\foo_library_visualizer.fb2k-component` and
`packages\SHA256SUMS.txt`. `audit-package.ps1` requires `tar.exe`, extracts the
archive, confirms the packaged DLL is byte-identical to the current build,
checks package layout, x64 architecture, the required
`foobar2000_get_interface` export, the checksum manifest, the allowed runtime
dependency set, and the absence of retired current-facing presentation/settings
labels in quoted source strings and packaged ASCII/UTF-16 UI strings.
Historical changelog entries are intentionally outside that UI-string audit.
The in-box Windows `d2d1.dll` and
`dwrite.dll` remain allowed system dependencies. The explicit fixture-directory
command is optional; `test-layouts.ps1` always runs the bundled production
still/GIF/APNG/MP4 gate and also exercises WebP when the Windows WIC WebP codec
is installed.

The real-HWND GPU executable passes **123 checks**: 95 always-on
smoke/reuse/recovery checks, 21 checks across three named counter-based
profiles, and seven DirectWrite marquee-metric checks covering Unicode, emoji,
combining sequences, repeated-measurement reuse, and bounded result handling.
Its full-capacity record proves the complete fixed 512-entry metadata
ceiling. Lifecycle checks prove initial, resized, and device-recreated partial
frames request complete redraws while a stable target preserves partial work.
Its cold-artwork recovery record performs 12 logical 4K
presentations with at most two GPU attempts each: 11 present through the GPU,
one deliberately exhausted retry uses the affirmed full-quality CPU path, and
none are blank or quality-downgraded. The following frame must recreate and
present through the GPU.

The three named profiles include a maximum-realistic 4K, 250,000-album
synthetic resident stress scene linked to the production layout,
virtualization, background, frame, and Mosaic policies. It uses one fixed-owner
768-pixel backdrop derivative and routes global row/class Mosaic covers and
visible table thumbnails through the fixed 512-entry frame index. The other two
are a lightweight static/idle profile and a human-burst profile covering twenty
actions over three seconds, held keys, fast wheel input, and rapid source/view
generations. The runner rejects a missing or non-passing `perf_profile=`
record. The 4K record reports p50/p95/p99/max preparation and presentation
time, a 120 Hz missed-frame count, and post-warm-up uploads/allocations; time is
telemetry while residency/work counts are deterministic acceptance gates. A
profile can be replayed directly with
`build\x64\Release\tests\gpu_render_bridge_tests.exe
--performance-profile maximum-realistic` (or `lightweight-static` /
`human-burst`); pass/fail does not depend on a wall-clock benchmark.
The latest clean maximum-realistic record reported 13 complete-visible rows,
14 painted rows, 142 overscan-bounded rendered rows, 25 resident thumbnails,
and 42 GPU cache entries/bitmap creates. Preparation p95 was 0.012315 ms,
presentation p95 was 1.32323 ms, with zero 120 Hz misses and zero post-warm-up
uploads or bitmap/target/text allocations.

A separate real-HWND aggregate executable passes **18 checks** across 2, 4,
and 8 independent 4K owners at 250,000 virtual albums per owner. It gates exact
resource ceilings, zero warmed upload work, linear timer work, and owner
isolation. Per-owner and complete-sweep timing remains explicit diagnostic
telemetry.

Normal branch and pull-request builds retain the audited package as a
short-lived Actions artifact. Pushing a tested `v0.x.y` tag whose value matches
the component declaration performs a fresh build and audit, then publishes the
`.fb2k-component` and `SHA256SUMS.txt` as permanent GitHub Release assets.

See [PUBLISHING.md](PUBLISHING.md) for the dependency, CI, versioning, and
GitHub release policy.

## License

Original source is MIT licensed. Vendored components retain their own licenses;
see `vendor/THIRD_PARTY_NOTICES.md`.
