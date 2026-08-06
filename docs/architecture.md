# Architecture and performance model

Music Library Visualizer keeps foobar2000 SDK callbacks at the edge and places
library policy in a dependency-free C++17 core. The boundary makes the costly
work explicit, testable, and bounded.

## Data flow

```mermaid
sequenceDiagram
  participant FB as "foobar2000 SDK"
  participant W as "Worker"
  participant S as "Immutable snapshot"
  participant PW as "Projection worker"
  participant UI as "Default UI panel"
  participant AC as "Artwork cache worker"

  FB->>W: Bounded handle-list snapshot
  W->>W: Complete indexed metadb_v2 windows (≤4,096)
  W->>W: Sanitize, deduplicate, fold metadata, build six orders
  W-->>S: Complete snapshot + track lookup + build report
  UI->>PW: Latest runtime + view/search/sort generation
  PW->>S: Cancellable query and token-map scans
  PW-->>UI: Atomic runtime + immutable projection bundle
  UI->>UI: Dispatch dirty regions; render intersecting virtual rows only
  UI->>AC: Visible work, then bounded prefetch work
  AC-->>UI: Generation-checked decoded artwork
```

`AlbumInput` is the SDK boundary. `AlbumRecord` stores sanitized display fields,
pre-folded sort/search keys, and a stable identity. `LibrarySnapshot` owns the
records and one index vector for each of the six view orders. A query returns a
vector of integer album indices, match count, truncation status, and failure
status; it does not duplicate album objects.

## Hard limits that protect 10k+ libraries

| Area | Policy |
|---|---|
| Runtime source | At most 1,000,000 source handles. The exact cap is accepted; cap+1 rejects the complete replacement before metadata queries or candidate publication. |
| Snapshot | At most 250,000 unique album records. The exact cap is accepted; cap+1 rejects the complete replacement rather than publishing a prefix. Build reports still record field rejection and duplicate identities for otherwise bounded inputs. |
| Fields | Display strings ≤1,024 characters; folders ≤32,768 characters. |
| Search | ≤256 characters and ≤16 tokens. Case/diacritic-insensitive blobs for artist, album, year, genre, and folder are produced once at snapshot build. |
| Views | Six precomputed index orders: Artist/Album/Year, Folder, Album, Artist, Genre, Year. |
| Query | Caller-selected result limit up to 250,000; full match count is reported even if materialization is limited. |
| Metadata query | At most 4,096 handles per synchronous `metadb_v2::queryMulti_` call; cancellation is observed between complete windows. |
| Rows | Only visible rows plus up to 64 overscan rows on each side are rendered. |
| Search surface | 36 DIP default; bounded v7 height changed only by direct top-edge drag. |
| Table columns | Five packed 10-bit weights, DPI-scaled minimums, and adjacent visible-column resize; automatic profile zero preserves legacy geometry. |
| Title marquee | One overflowing album/expanded-track title: pointer target first, otherwise visible highlighted/focused target; 800 ms default dwell, direct 1,100 ms preset, max DirectWrite/GDI+ extent, one shared animation timer, and one virtual-row invalidation. |
| Drilldown | At most one album contributes inline tracks (≤256). Track 257 rejects the complete replacement generation rather than materializing a partial album. Album/track visual-row mapping is O(1) and does not materialize a second library-sized projection. |
| Art stage | Single Cover draws one cover; Mosaic Wall draws at most 32 current-grid cells under a 64-cover hard cap. Both use bounded prefetch. |
| Artwork cache | Configuration: 8–1,024 resident entries and 16 MiB–1 GiB; default 192 entries / 256 MiB. |
| Surface | Buffered back buffer is capped at 16,000,000 pixels; larger valid surfaces paint directly; invalid/extreme dimensions fail closed. |
| GPU bitmap cache | At most 512 identities and 256 MiB; same-size mutable identities update in place and retired video identities are discarded. |
| GPU frame index | Fixed storage for 512 row/class entries at a maximum 50% open-addressing load; bitmap identity and bitmap/revision indexes canonicalize shared images and unique preflight without vector scans. |

Capacity overflow returns a deliberately non-publishable runtime library with
no snapshot, album map, track lookup, or selection materialization. The panel
commit gate therefore retains the previous coherent library, as it does for
every failed or stale worker generation. A fixed
`LIBRARY REFRESH UNAVAILABLE` album-header state is rendered through the
existing CPU/DirectWrite text resources and clears only when the latest
requested library generation reaches coherent projection publication.

The worker hydrates that bounded list with complete, at-most-4,096-handle
`metadb_v2::queryMulti_` windows rather than zero-argument per-handle cache
reads or file-by-file metadata I/O. Cancellation is observed before and after
each synchronous SDK call. Records may arrive in arbitrary callback order, so
each complete window is stored by local index and then consumed in original
source order for deterministic grouping, caps, and display-field precedence.
Publication requires exactly one usable record for every requested index.
Valid empty metadata may still use the stable folder fallback; an unavailable,
duplicate, or out-of-range record fails the whole generation and leaves the
previous coherent runtime/projection/artwork state published.

The worker also constructs the pointer-identity track-to-album lookup used by
now-playing and shared-selection follow modes. It reserves no more than the
retained one-million-track boundary, checks cancellation during construction,
and marks the lookup complete only after all retained albums are materialized.
The UI commit path accepts only a complete lookup stamped with the same
generation as the immutable runtime snapshot; it never rebuilds that hash on
the window thread.

## Rendering and artwork

Artwork has a separate queue/cache policy from the library model. Requests are
bucketed by pixel size and DPI, visible requests take priority over prefetch,
and stale results may warm the cache but cannot replace the current
presentation. Cache admission obeys both byte and entry budgets; individual
cover dimensions are capped at 2,048 pixels. Resize and non-navigation cache
changes coalesce artwork-request recalculation onto one 16 ms timer tick.
Navigation presents local row/stage state on that frame boundary but moves
the selected render-class-0 request to the fixed non-restarting 64 ms handoff.
Palette extraction and complete prefetch recalculation remain on the 240 ms
trailing quiet boundary. Until the exact selected owner is resident, Single
Cover may retain one owner from the same immutable library generation. Library
change or Mosaic presentation clears it; the retained reference adds no decode,
request class, cache identity, or GPU-budget entry.
View-only generation changes keep compatible loads alive instead of cancelling
and restarting the whole queue. At the 96-operation cap, a current presentation
request replaces the oldest stale or speculative operation before touching
current presentation work; speculative work never displaces presentation work.
Stage buckets derive from the active presentation's actual maximum rendered
square (Single Cover or Mosaic cell), not the complete stage. Changing the
cache budget creates one sorted LRU trim plan instead of rescanning all
residents for each victim. The normalized runtime floor is exactly the
configured 16 MiB and 8 entries.
Selection identity itself is never coalesced: each `Up`/`Down` step is applied
immediately and the viewport follows that authoritative row synchronously.
One frame accumulator owns the old/new row bands, stage, and toolbar repaint;
when the virtual origin changes, an explicit viewport effect replaces the row
bands because every visible-row mapping changed. A fixed non-restarting 64 ms
accumulator publishes the newest complete album selection and requests only its
selected cover without allowing continued input to move the deadline. A
separate latest-wins accumulator restarts a 240 ms timer for palette extraction
and the complete artwork-prefetch set. This
separation keeps rapid navigation responsive without skipping input, leaving
stale pixels, increasing the virtual work set, or starting heavy work for every
intermediate target.
The stage background consumes only the already-cached selected palette and a
prepared source frame. Its clean fallback, album artwork, tint, Glass layer,
custom-media scrim, both artwork presentations, splitter grip, toolbar/header,
virtual rows, scrollbar, and text are native Direct2D and DirectWrite commands.
The old decorative line/band geometry is absent. No paint path performs metadata
lookup or image decode. Hardware scene rendering has no temporal noise,
resolution-scaled loop, CPU scene raster, or scene-layer upload. Decoded media,
stage covers, and row thumbnails are bounded and preflighted into the target-
domain bitmap cache before `BeginDraw`, then transformed/composited resident.
Target creation falls back to software Direct2D and then to the
complete existing GDI+ paint path. There is no per-frame `GetDC` or GDI
interoperability path.

Artwork frames use one pure DPI/short-edge geometry policy. Seven border
weights, six shadow depths, and four tones resolve to scalar geometry and alpha
inside the same fixed primitive budget. A broad ambient shadow, tighter contact
shadow, bounded edge, and selected-cover halo remain capped for 4K art; Mosaic
additionally lifts its selected cell. Single Cover exposes seven display sizes
from 40% through the previous 100% maximum. Size changes affect only draw and
hit-test bounds; decode/cache targeting remains at the established maximum.
Tiny row
thumbnails omit unnecessary detail. The selected
Mosaic cell draws last and is hit-tested first. The CPU fallback reuses panel-
lifetime paths plus cached brushes and pens. Bounded Direct2D resource
preparation may occur before `BeginDraw`; the open draw phase allocates and
uploads no frame bitmap, texture, path, brush, or pen.

The compositor preflights the complete unique bitmap working set before
`BeginDraw`. CPU bitmap locks, `CopyFromMemory`, bitmap creation, aggregate
512-entry/256 MiB admission, and compatible-target creation therefore occur
outside the open presentation frame. Draw calls consume only prepared
identities. A panel-owned fixed-storage index resolves row/class artwork,
canonicalizes revisions for shared bitmap identities, and marks the first
bitmap/revision entry for preflight. Epoch reset is constant time in ordinary
frames, the tables stay at or below 50% load at the 512-entry cap, and neither
lookup nor unique-preflight performs vector scans or paint-time allocation.
An over-budget combination falls back coherently without
alternating LRU eviction, and every failed `EndDraw` invalidates the complete
target domain. A generation token also invalidates the single target brush
after any recreation; the device-independent DirectWrite cache is fixed at 32
formats. The full-size legacy CPU backbuffer is lazy: it is
requested by a failed Direct2D presentation, allocated by the existing
out-of-paint resize timer, and retired after hardware presentation recovers.

The Library dirty plan remains authoritative through native command dispatch
and target clipping. Covers and immutable media reuse resident identities;
background source generations prevent allocator-reused CPU addresses from
aliasing stale GPU content, same-size mutable video revisions use bounded
`CopyFromMemory`, and retired
video identities are explicitly evicted. GIF/WIC/video publication invalidates
only the stage presentation and does not rasterize or upload panel chrome.
Cache entry and byte budgets bound longer animations. Device loss clears the
target, brushes, and every target-owned bitmap together before recreation.
Retained contents are presented immediately, preventing `EndDraw` display
pacing from blocking foobar2000's input thread while Windows/DWM owns final
window composition and adaptive synchronization.
The optional custom stage source follows the same boundary. A bounded signature
sniff selects the still-image, animated-image, or video backend independently
of the filename extension. Decode happens outside paint and is admitted only
inside encoded-byte, dimension, frame-count, duration, and retained-byte
limits. Paint reads the last coherent cached frame. The frame is aspect-filled,
then receives bounded album-palette tint and the existing readability scrim
before either presentation draws. Custom media therefore remains a backdrop and
never substitutes for or obscures the selected cover. Reduced motion freezes
animated media and hidden panels park temporal work. A missing, invalid, or
failed explicit custom source uses the clean stage fallback; it does not
silently switch to album artwork.
Timer-driven GIF/WIC media uses a separate presentation budget from its source
delays. The combined timer targets the next legal source/presentation deadline
and bounds idle polling at 100 ms; a short one-shot rearm after a navigation
tick still cannot present frames less than 34 ms apart. It preserves the
original source timeline, skips whole cycles in O(1), walks at most one frame
table for the remaining phase, and advances/uploads only the final due frame.
This keeps 20 ms GIF metadata from forcing 50 UI presentations per second
while preserving playback speed. Media Foundation video remains
callback-driven.

The default album-artwork backdrop is authorized by the stable admission token
of the exact render-class-0 cache resident. The resident's encoded
`sourceData()` is preferred but optional and never substitutes as authority, so
its absence cannot suppress an otherwise valid backdrop. No path starts a
second host artwork request. Blur zero aspect-fills the exact accepted resident;
the GPU path reuses its already admitted row/class-0 frame entry and the CPU
path draws the same image. Blur 100 uses the uniform mean computed during that
resident's accepted palette scan. Neither endpoint prepares a derivative or
adds a GPU identity.

For blur zero, the exact resident bitmap identity is checked immediately after
bounded stage-art collection and before row collection, resource preparation,
or `BeginDraw`. A missing/mismatched frame entry exits directly to the
full-quality CPU renderer, so no palette-only GPU frame is presented before a
second render. The draw-time identity branch remains a defensive invariant.

Only after that identity preflight does frame preparation establish the HWND
target size and retained-content domain. Effective dirty selection then keeps
the authoritative partial rectangle for a stable same-size target, but expands
it to the full client whenever the target was created, recreated, or resized.
Bitmap and DirectWrite resource preparation and `BeginDraw` remain later in
the sequence. If the one forced-full GPU attempt fails, the full-quality CPU
renderer paints the original bounded dirty rectangle. When that original paint
clip was partial, it queues one full-client no-erase recovery paint. This
initializes every retained pixel without broadening steady-state partial work or
presenting a blank intermediate frame.

That recovery decision uses the original `BeginPaint` HDC clip, not the promoted
retry rectangle. Only a simple clip covering the complete client is already
full; complex or disjoint update regions remain partial and queue the recovery.
Every logically incomplete GPU scene still balances Direct2D with `EndDraw`, but
`end_frame(false)` then discards the complete target domain so it cannot become
retained content. When the paint plan excludes the stage, custom-media selection,
GPU admission, cache mutation, and drawing are all skipped.

Blur 1-99 retains the established bounded three-pass box blur. Encoded
`sourceData()`, when present, is decoded, scaled, and blurred only by the
process-pinned latest-only worker. If bytes are absent or encoded preparation
fails, a settled navigation boundary or explicit user action may authorize
exactly one main-thread 32-bit PArgb copy of the same resident, capped at 2,048
by 2,048 pixels. Only the worker creates the derivative, scaling it to an at-
most-768-pixel edge before blur and retaining at most that compacted pixel owner
for later reblur. Encoded failure may route once to the pixel path; capture or
pixel preparation failure cannot loop. The fallback cannot re-request host
artwork, decode in paint, add an artwork render class/cache owner, or create
another GPU identity.

Admission is exact across library generation, selected-album generation, album
token, stable resident token, and blur. Viewport scrolling and resize are
absent from that key. Initial, missing, failed, or stale owner results use the
clean stage fallback. During blur adjustment, hardware and complete CPU paint
may retain the previous derivative only while the exact new-blur target for the
same authority is pending or visibility-deferred. Any authority change rejects
it immediately; a failed or nonpending replacement returns to the clean
fallback. Accepted album artwork draws at full alpha before bounded tint and
Glass composition.

Media Foundation video sessions run on a process-pinned raw scheduler with two
live slots and a bounded latest-first pending queue. Open, sample, flush, and
cancellation waits have deadlines. A codec that ignores cancellation is
quarantined forever on its original MTA, including its COM graph and Media
Foundation startup reference, and permanently consumes that bounded slot. It
therefore cannot hold foobar2000's asynchronous task manager or shutdown.
The panel holds only a reference-counted session handle; stop revokes its HWND,
signals cancellation, and returns without waiting for a resolver, decoder, or
callback. Any delayed cleanup remains worker-owned and cannot retain the panel
or publish to a replacement session. Each published frame already owns its
GDI+ bitmap wrapper; the window commits only complete frames and hands the
previous frame back to worker-owned retirement. Reduced motion admits exactly
one coherent poster, then parks temporal work.
The source reader leaves DXVA enabled; Windows may use hardware decode when
available and continues through its normal CPU decode fallback otherwise.

Raster classification and preparation use a separate process-pinned,
two-worker bounded lane. Completions carry both request generation and window
epoch, while a separate video candidate keeps the current animated source
running until its first frame. Publication is an O(1) cache swap and replaced
decoder state retires off the window thread. The retained panel surface is
prepared after an 80 ms resize debounce and reuses capacity on shrink, never
allocating on the first animated paint.
The SDK `GdiplusScope::Once()` process-lifetime initializer deliberately
outlives every panel and raw worker. A cancelled decoder therefore
cannot construct or destroy its final prepared frame after a panel-scoped
graphics shutdown.
The stage paints nothing when no real projected row is selected, preventing
stale covers and placeholder controls from leaking into the empty state. When a
real row is selected, both presentations obtain their vertical origin from the
shared DPI-aware style policy. Single Cover uses at most an 8-DIP top inset and
clamps to available free space. Its configured display percentage scales that
maximum rectangle for both drawing and hit testing but never changes the
artwork request key. If the exact selected image is pending, the one
same-library retained owner is used by both CPU and GPU presentation rather
than painting a blank placeholder.

An 8-DIP full-width splitter hit band is centered on the boundary between the
artwork stage and album browser, with a compact 28×4 DIP grip. Pointer capture
keeps a drag coherent outside the band. The preview clamps the same persisted
20–85% artwork-region value with overflow-safe arithmetic and scales only the
already accepted bitmap. Release commits one normalized value, invalidates the
full layout once, and schedules one artwork-bucket recalculation through the
existing non-restarting 16 ms frame boundary. Dragging never rebuilds the
library/projection, reloads background media, changes cache budgets, or creates
a new timer cadence.

The full-width search surface defaults to 36 DIP and exposes its top edge as a
directly draggable browser boundary. Its normalized height is the append-only
v7 configuration field. During capture, preview stores only the clamped height
and uses O(1) delta arithmetic. Changed motion notes one browser-only repaint on
the existing non-restarting 16 ms frame boundary; the artwork stage is not
invalidated and no artwork, library, projection, background-media, cache-budget,
or timer-policy work begins. Release commits the final normalized height once
and performs one bounded artwork-working-set refresh for the changed viewport.
The context menu deliberately exposes no duplicate search-height setting.
The resize seam is an invisible full-width hit strip. Search top padding uses
the strip's actual clipped physical-pixel extent rather than a separately
rounded DIP inset, so the field never overlaps it at odd DPI and no decorative
bar is drawn.

Each visible column-header separator has one bounded horizontal hit target.
Dragging redistributes only the two adjacent visible widths, clamps both to
DPI-scaled minimums, and previews from a five-entry fixed array. Release commits
one normalized 64-bit profile. Responsive hiding resolves only the visible
weights, so a temporarily hidden Cover, Year, or Tracks column retains its
preference. No column motion advances artwork generations or starts library,
projection, media, budget, or timer work.

One `MarqueeState` and `MarqueePlan` own at most one published title. A hovered
Album cell or expanded-track title target has precedence, even when it fits;
without a pointer target, the visible highlighted album or focused expanded
track is considered. The complete owner identity records source, album/track
kind, stable album token, track index, virtual row, and viewport/text extents.
Only overflow becomes eligible. Owner refresh and the one title measurement
coalesce on the existing interaction frame outside paint, so rapid pointer or
selection changes collapse to the latest target. The default dwell is 800 ms,
direct choices include 1,100 ms, and active motion advances on the one existing
animation timer with a bounded 16 ms phase and end pause. CPU and DirectWrite
draw the same clipped offset, invalidate only the owner row, and park timing
when the target is hidden, stale, changed, or no longer overflowing.

```mermaid
stateDiagram-v2
  [*] --> SelectionFollow
  SelectionFollow --> NowPlayingFollow: "context menu"
  NowPlayingFollow --> SelectionFollow: "context menu"
  SelectionFollow --> SelectionFollow: "shared selection changes target"
  NowPlayingFollow --> NowPlayingFollow: "playback changes target"

  state ArtworkPresentation {
    [*] --> SingleCover
    SingleCover --> MosaicWall: "choose presentation"
    MosaicWall --> SingleCover: "choose presentation"
  }
```

```mermaid
flowchart LR
  C["Configured source"] --> S{"Album artwork?"}
  S -- "yes" --> A["Accepted selected-cover owner"]
  A --> B{"Blur endpoint?"}
  B -- "0%" --> E["Exact accepted resident"]
  B -- "100%" --> U["Uniform accepted palette mean"]
  B -- "1-99%" --> D["Encoded preferred; one settled pixel fallback<br/>latest-only <=768 derivative"]
  E --> P["Full-alpha art + tint + Glass"]
  U --> P
  D --> P
  S -- "no: custom media" --> V{"Path and signature valid?"}
  V -- "yes" --> M["Prepared still / animation / video frame"]
  M --> Q["Aspect-fill + tint + readability scrim"]
  V -- "no" --> F["Clean stage fallback"]
  A -->|"missing / stale / failed"| F
  P --> O["Single Cover or Mosaic Wall"]
  Q --> O
  F --> O
  O --> Z["Selected cover remains foreground"]
```

Custom-media preparation runs only on the bounded background worker. Its file
boundary accepts a drive-qualified local regular file, walks every component
without following reparse points, and holds the accepted ancestors and final
file without delete sharing. UNC/device namespaces, remote drives, alternate
data streams, and every reparse component are rejected before any decoder is
started. Raster classification and decode consume the same bounded retained
bytes. Media Foundation still requires a pathname, so video keeps the exact
read handle and ancestor locks alive for the complete worker lifetime; new
writers and rename/replacement attempts cannot win between validation and the
decoder open. The deliberate compatibility cost is that local symlink and
junction paths are unsupported.

Shared-selection publication is focus-owned. The panel publishes only while it
holds foobar2000's `ui_selection_holder` and has both a real projected album and
at least one valid track. The production handoff consumes the selected
`RuntimeAlbum::tracks` list in its existing stable disc/track order through a
fixed 256-entry plan. Invalid and duplicate handle identities are omitted
without reordering; input and UI work cannot exceed the runtime release bound.
Navigation schedules this complete handle list through a fixed, non-restarting
64 ms transaction, never the per-frame repaint batch. A pending boundary
retains only the newest revision, bounding a held key to one host handoff per
64 ms. The same batch requests only the newest selected cover; palette and the
complete artwork-prefetch set remain on their independent trailing 240 ms
settle.
Acquiring focus republishes the already-highlighted album so other
selection-following panels do not retain the previous viewer's selection;
losing focus flushes the newest complete album while the holder is valid, then
releases ownership and prevents selection theft.

The panel rebuilds after Media Library additions, removals, modifications, or
initialization. It uses generation counters to discard obsolete UI updates,
cancels superseded library and projection workers at bounded checkpoints, and
retains prior state while the replacement is prepared. Initial, search, and
view/sort projection work is one coalesced latest-wins job. A complete
projection bundle contains full/filtered query vectors and matching
stable-token maps; failed `QueryResult` state is never publishable. Old runtime
and projection-bundle storage is retired on a CPU worker after one coherent
shared-pointer swap. Resize invalidates only
surface/artwork requests; it never re-enumerates the library in paint.

At projection commit, normalization resolves a valid focused album for every
nonempty result. That normalized focus is immediately handed back to the
authoritative selected row before external follow, backdrop synchronization,
or the single coalesced artwork schedule. Cold start therefore renders a
coherent table and stage without a synthetic navigation or pointer event.

Panel creation and `on_library_initialized` share a dedicated 1,100 ms
cold-start timer. An already armed startup timer is not restarted, which
stages this component's large `get_all_items()` snapshot after earlier visual
panels without extending startup indefinitely. Library snapshot admission is
also gated by `library_manager::is_initialized()`, and the timer callback
rechecks readiness immediately before enumeration. Add/remove/modify batches
delivered during SDK initialization remain folded into startup state; they
cannot cancel the startup timer and publish an incomplete album generation or
its incomplete artwork representative. Once initialized, those events use the
separate 280 ms timer, preserving normal change responsiveness. Hidden/show
deferral records which deadline owns the pending rebuild. At every wait and
replacement boundary, the last complete library, projection bundle, and
artwork generation remain published.

Initialization is an enumeration-admission boundary, not proof that every
handle's local metadata cache is warm. The subsequent sequence of complete
database windows is therefore the authoritative metadata boundary for the
generation.

Visibility is an admission boundary for this pipeline. A hidden panel does
not call `get_all_items()`, begin a projection scan, or submit artwork work.
Hidden library and search notifications advance only latest-generation
markers; active cancellable workers are superseded, and the last coherent
runtime/projection stays published. On show, one authoritative library request
subsumes pending projection/search state, followed by one current artwork
batch.

Worker delivery is independently recoverable from worker execution. A failed
SDK main-thread post parks the completed immutable runtime/projection in one
bounded bridge slot and sends a process-tokened private window message. The
window consumes each failure bit exactly once and commits the same completion;
it does not repeat the library scan or projection query. Window destruction
revokes the HWND before draining parked values, and successfully posted
completions whose bridge or window generation has expired retire their large
shared owners on a CPU worker. Stale and failed generation completions use the
same retirement path. Artwork receivers use the same wake path without touching main-owned
cache maps: the worker marks only an atomic failure mailbox, then the window
clears the bounded pending set and resubmits the current visible generation.

`WM_PAINT` converts `rcPaint` into a production-shared paint plan. Region
intersection decides whether stage, toolbar, header, or table work is needed;
table work further narrows enumeration to the intersecting visible row
offsets. After retained-target preparation, a stable target uses that same
dirty rectangle to clip the native Direct2D command stream; a new, recreated,
or resized target promotes it to a full-client scene.
Only the CPU/device-failure branch requests the lazy retained GDI+ buffer.

Visible stage covers and owner-data viewport thumbnails are submitted before
stage prefetch and row overscan. A library-generation change or explicit
recovery releases incompatible pending operations. A view-only change retains
them for cache-only completion; if the pending cap is full, current visible
work displaces the oldest lower-priority operation. Artwork completion normally
invalidates the stage or one visible album row. A selected palette replacement
invalidates the stage, toolbar, and bounded viewport together because each
consumes that palette. Cache admission constructs an LRU eviction view only
when the incoming image cannot fit directly.

The immutable snapshot, track lookup, projection vectors, and projection token
maps are worker-built. Database-batch callback coverage is tracked by source
index and checked before materialization. Library scan checkpoints occur every
64 inputs, runtime materialization every 16 groups, query/map scans every 64
rows, snapshot merge sorts every 256 moves, runtime group sorting every 256
comparisons, and the bounded per-release (at most 256 tracks) sort every 64
comparisons. The remaining UI publication work is selection/viewport
normalization, follow-mode application, cache-generation advance, and
shared-pointer exchange.

Browser row density is also policy-owned: the configured 20–80 DIP row height
receives a bounded 10% breathing adjustment capped at 80 DIP. Virtualization
continues to derive its visible and overscan windows from the resulting pixel
height, so the readability change cannot increase paint work.
Navigation and reveal use only complete rows. Once at least one complete row
fits, the painted capacity may add exactly one physically clipped trailing row
when a fractional remainder exists; hit testing shares that same bound.
Virtualization derives its working and overscan windows from the resulting
capacity, so the additional work is bounded to at most one row and remains
independent of library size.

The executable Direct2D regression gate composes these production policies
into three named profiles on a real hidden HWND. The maximum-realistic profile
is a synthetic high-complexity resident scene rather than the panel's complete
`WM_PAINT` path. It derives its 4K row and Mosaic working sets from the
production layout, virtualization, render-mode, decode-size, background,
frame, and Mosaic policies. Its fixed selected-owner backdrop uses the real
768-pixel derivative bound; Mosaic covers and visible row thumbnails use
stable global row/render-class identities through the production fixed
512-entry frame index. Twelve warm-up frames admit the complete 42-bitmap
working set, including a 25-thumbnail resident scroll window, before 120
measured frames execute current Tint/Glass composition, cover framing,
DirectWrite virtual rows, and bounded scrolling through
`GpuRenderBridge`/`GpuSceneResources`. It
reports p50/p95/p99/max preparation and presentation time plus missed frames
against an explicit 120 Hz budget, while hard-gating zero post-warm-up uploads
and target/text/bitmap allocations. The lightweight profile proves an empty
dirty/effect state produces no presentation and that redundant preflight is
upload/resource-creation-free. The
human-burst profile replays logical 150 ms and 8 ms input schedules, fast
wheel input, and generation replacement, asserting exact frame and
latest-only commit counts. Timing is reported telemetry; deterministic work,
residency, and latest-wins counts own pass/fail.
The search field renders no placeholder string: its empty state is the
magnifier icon alone. Query matching remains the same bounded, pre-indexed,
diacritic-insensitive token pipeline. A non-empty-to-empty transition is a
  special immediate worker request rather than a debounced search: final-character
`Backspace`, `Ctrl+A` then `Delete`, `Esc`, and programmatic clear restore the
full projection, a stable selection anchor, and only a still-valid expanded
  album when the complete full projection publishes.

Inline tracks use the same virtual viewport as album rows. Navigation and
reveal count only complete rows. Paint and hit testing may admit at most one
clipped trailing row, but only after a complete row fits. Its rectangle remains
physically clipped to the row viewport, so the fixed search toolbar cannot cover
or activate pixels beyond that viewport. Expanding an album repositions
the viewport to keep its header and the largest useful child-track window
visible, including near the final library album. The runtime worker
captures each bounded track's handle, display title, and duration from its
indexed database-batch record alongside the immutable album snapshot.
`library_drilldown_policy.h` maps album indices, inline track indices, and
visual row indices without allocation. Expanding one album therefore adds at
most 256 logical rows, and only visible rows plus overscan are painted or
hit-tested.

```mermaid
stateDiagram-v2
  [*] --> AlbumFocus
  AlbumFocus --> TrackFocus: "Right / tracks exist"
  TrackFocus --> TrackFocus: "Up or Down / clamp to boundary"
  TrackFocus --> AlbumFocus: "Left / restore album row"
  TrackFocus --> NextAlbumFocus: "Right / collapse and advance"
  NextAlbumFocus --> TrackFocus: "Right / tracks exist"
  TrackFocus --> Playback: "Enter / play focused track"
  TrackFocus --> PlaybackQueue: "Shift+Enter / queue focused track"
  AlbumFocus --> Playback: "Enter / play album"
```

Horizontal navigation is decided by the dependency-free
`library_drilldown_policy.h`. The panel applies only the resulting bounded
selection/group transition, avoiding an intermediate repaint or artwork
generation when repeated `Right` collapses one album and advances to the next.

## Configuration contract

`LibraryConfiguration` v9 is a typed, little-endian, append-only Default UI
element payload. Decode rejects null, empty, truncated, and over-256-KiB payloads
and normalizes every value. Version 2 appended the bounded 0–96 DIP
cover-to-table gap. Version 3 appended background source, bounded UTF-8 path,
tint, readability scrim, and reduced-motion state. Version 4 appended the
default-off Console flag. Version 5 appended album-art blur and a historical
composition scalar; the latter remains only as a consumed wire slot and is not
retained in runtime state, exposed, or applied. The encoder emits fixed
compatibility bytes at historical offsets. Version 6 appends 0–100% Glass with
a 25% default. Version 7 appends the normalized search-surface height with a
36-DIP default; v1–v6 payloads receive that default without shifting any prior
field. Version 8 appends the seven-choice Single Cover display percentage,
border weight, shadow depth, and border tone; v1–v7 receive the previous 100%
maximum and balanced accent-frame defaults. Version 9 appends one packed
five-column width profile and the title-scroll dwell; v1–v8 preserve bit-for-
bit automatic legacy column geometry and receive the 800 ms dwell.
Legacy presentation values normalize to Single Cover except the historical raw
Mosaic value, which remains Mosaic Wall. Legacy default/material background
values normalize to Album artwork; custom source and its path remain intact.
Do not alter the component DLL name, project GUID, or Default UI element GUID
after a distributable build.

The context menu is a typed configuration surface. Exclusive render, view,
sort, follow, background-source, and direct numeric choices use radio groups;
independent visibility, motion, wrap, and diagnostic flags use checks; file
selection, playback, queue, rebuild, reset, and snapshots are actions.
Single Cover size exposes six smaller display choices plus the existing
maximum. Frame controls expose bounded border, shadow, and tone values.
Title scroll delay is a direct radio group including 800 and 1,100 ms; column
widths remain direct header manipulation rather than a second numeric menu.
Unavailable custom-source and static-media motion choices are disabled, and
the file chooser is separate from the selected source so a stored valid path
can be reactivated transactionally.

Search-surface height is intentionally absent from the numeric menus. Its
persisted value is changed only through direct top-edge manipulation.

The focused-track/selected-album playback-queue action is the first root
command; root Play follows with the same captured target. After a separator,
root **foobar2000 actions...** is the explicit native-action launcher. There is
no **Media** flyout. This topology keeps common queue/play operations direct
while preserving lazy construction of third-party/native context commands.

Each command has an explicit effect class. Play, queue, wrap, and diagnostics
perform no rendering work. View and sort request only a latest-wins projection.
Stage/table appearance changes invalidate only their owning regions; geometry,
artwork-membership, and cache-budget changes may advance artwork generations.
Selecting
the current radio value exits before normalization. Library refresh uses the
existing deferred timer rather than enumerating immediately after
`TrackPopupMenu`. The primary menu contains one lightweight **foobar2000
actions...** command; handle collection and `contextmenu_manager` construction
occur only after it is selected, preserving track/album targeting without
making every right-click enumerate third-party commands.

The component never registers a decoder, DSP, resampler, output, or audio-data
service. Playback integration is limited to native play/queue control and
read-only playback callbacks, so rendering and library work cannot enter the
audio sample path.

External `set_configuration` calls are normalized then classified by
`library_configuration_effect_policy.h` into one orthogonal work plan.
Identical values return without work. Applicable composition-only changes
invalidate at most the stage: tint applies to either source, Glass/blur only to
album artwork, and scrim only to custom media. Scalars irrelevant to the active
source cause no render work. An applicable blur-only replacement cancels only
the superseded derivative, then reuses the accepted resident authority; it cannot
request host artwork/custom media, revise art budgets, rebuild the projection,
library, or layout, or alter timer scheduling. Split-only replacement updates
layout and its bounded artwork target without touching projection, library,
media, cache budgets, or timer policy. A search-height-only replacement changes
browser geometry and schedules one bounded artwork-working-set refresh; it does
not invalidate the stage, reload media, rebuild the library/projection, alter
cache budgets, or change timer policy. Combined changes set exactly the union
of their required flags; no generic expensive tail runs for every difference.
Single Cover size and frame-only replacements invalidate only the stage and do
not alter artwork generations or keys. A column-profile-only replacement
invalidates only the table. A marquee-dwell-only replacement also resets the
sole title-marquee owner; neither table setting starts artwork, projection, library,
media, budget, or timer work.

## Non-negotiable implementation rules

- Build snapshots off the UI thread and publish immutable shared pointers.
- Do not enumerate the Media Library, sort, tokenize/fold search, or decode
  artwork or background media in paint.
- Keep all allocations and artwork working sets bounded.
- Retain previous coherent immutable library/projection publications while
  replacements run. Backdrop and palette remain strict across authority
  changes and use the clean fallback; only an exact same-authority
  pending/deferred blur may retain its prior derivative. Foreground Single
  Cover may retain one same-library owner while the exact selected cover is
  pending, but library change or Mosaic presentation clears it.
- Forward unknown or modified keys to foobar2000 shortcuts.
- Apply every navigation selection immediately and present its bounded dirty
  regions on one frame commit. Publish the newest complete album selection on
  the fixed non-restarting 64 ms handoff and request only its selected cover;
  debounce palette and the complete artwork-prefetch set to the final target
  after 240 ms of quiet. The handoff publishes the complete existing-order
  album track list, capped at 256 valid unique handles, rather than only an
  artwork representative.
- Keep column resize O(5) and marquee ownership O(1). Coalesce marquee owner
  resolution and measurement outside paint; retain the maximum of one bounded
  DirectWrite and one GDI+ extent for backend/Unicode consistency, with one
  owner and one existing animation timer regardless of input rate.
- Keep hardware Direct2D first, software Direct2D second, and the coherent CPU
  renderer third. Never add per-frame GDI interop or bypass the authoritative
  Library dirty rectangle.
- Keep GPU identities bounded, update mutable same-size layers in place, evict
  retired temporal identities, preflight aggregate per-frame bytes, and clear
  all target-domain resources after any failed presentation.
- Treat an empty query as an immediate full-library projection, never as a
  pending debounced filter.
- Do not add a webview, scripting runtime, network, database, or third-party
  cache.
