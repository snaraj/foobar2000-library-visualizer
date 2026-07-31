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
| Snapshot | First 250,000 unique album records; build report records truncation/rejection/duplicates. |
| Fields | Display strings ≤1,024 characters; folders ≤32,768 characters. |
| Search | ≤256 characters and ≤16 tokens. Case/diacritic-insensitive blobs for artist, album, year, genre, and folder are produced once at snapshot build. |
| Views | Six precomputed index orders: Artist/Album/Year, Folder, Album, Artist, Genre, Year. |
| Query | Caller-selected result limit up to 250,000; full match count is reported even if materialization is limited. |
| Metadata query | At most 4,096 handles per synchronous `metadb_v2::queryMulti` call; cancellation is observed between complete windows. |
| Rows | Only visible rows plus up to 64 overscan rows on each side are rendered. |
| Drilldown | At most one album contributes inline tracks (≤256). Album/track visual-row mapping is O(1) and does not materialize a second library-sized projection. |
| Art stage | Mode policy permits 1–64 visible covers and a bounded prefetch radius. |
| Artwork cache | Configuration: 8–1,024 resident entries and 16 MiB–1 GiB; default 192 entries / 256 MiB. |
| Surface | Buffered back buffer is capped at 16,000,000 pixels; larger valid surfaces paint directly; invalid/extreme dimensions fail closed. |
| GPU bitmap cache | At most 512 identities and 256 MiB; same-size mutable identities update in place and retired video identities are discarded. |
| GPU frame index | Fixed storage for 512 row/class entries at a maximum 50% open-addressing load; bitmap identity and bitmap/revision indexes canonicalize shared images and unique preflight without vector scans. |

The current component groups at most 1,000,000 source tracks at the runtime
boundary before producing album input. A failed or stale worker generation does
not replace the current coherent snapshot.

The worker hydrates that bounded list with complete, at-most-4,096-handle
`metadb_v2::queryMulti` windows rather than zero-argument per-handle cache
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
artwork-request recalculation to a 240 ms trailing quiet boundary.
View-only generation changes keep compatible loads alive instead of cancelling
and restarting the whole queue. At the 96-operation cap, a current presentation
request replaces the oldest stale or speculative operation before touching
current presentation work; speculative work never displaces presentation work.
Stage buckets derive from each mode's actual maximum rendered square (cover,
binder pocket, flow/shelf card, or mosaic cell), not the complete stage.
Changing the cache budget creates one sorted LRU trim plan instead of rescanning
all residents for each victim. The normalized runtime floor is exactly the
configured 16 MiB and 8 entries.
Selection identity itself is never coalesced: each `Up`/`Down` step is applied
immediately and the viewport follows that authoritative row synchronously.
One frame accumulator owns the old/new row bands, stage, and toolbar repaint;
when the virtual origin changes, an explicit viewport effect replaces the row
bands because every visible-row mapping changed. A fixed non-restarting 64 ms
accumulator publishes the newest complete album selection without allowing
continued input to move its deadline. A separate latest-wins accumulator
restarts a 240 ms timer for palette extraction and artwork requests only. If
an input arrives while the configured transition is still active, it snaps to
the new target. This separation keeps rapid navigation responsive without
skipping input, leaving stale pixels, increasing the virtual work set, or
restarting heavy work for intermediate targets.
The stage material consumes only the already-cached selected palette. Its
base, glow, fixed nine-line satin structure, vignette, all five cover modes,
toolbar/header, virtual rows, scrollbar, and text are native Direct2D and
DirectWrite commands. They perform no metadata lookup, image decode, temporal
noise, resolution-scaled loop, CPU scene raster, or scene-layer upload.
Decoded media, stage covers, and row thumbnails are preflighted once into a
bounded target-domain bitmap cache and subsequently transformed/composited
resident. Target creation falls back to software Direct2D and then to the
complete existing GDI+ paint path. There is no per-frame `GetDC` or GDI
interoperability path.

Artwork frames use one pure DPI/short-edge geometry policy. Offset shadow,
album-dark matte, palette glow, dark edge, selected accent, and top/left versus
bottom/right depth are bounded for 4K art; tiny row thumbnails omit directional
detail. Direct2D mutates only its retained solid brush. The CPU fallback reuses
one panel-lifetime rounded path plus cached brushes and pens. Paint allocates no
frame bitmap, texture, path, brush, or pen.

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
album-palette tinted, scrimmed, and vignetted before any cover mode draws, so
custom media is always a backdrop and never substitutes for or obscures the
selected album cover. Reduced motion freezes animated media and hidden panels
park temporal work.
Timer-driven GIF/WIC media uses a separate presentation budget from its source
delays. The combined timer targets the next legal source/presentation deadline
and bounds idle polling at 100 ms; a short one-shot rearm after a navigation
tick still cannot present frames less than 34 ms apart. It preserves the
original source timeline, skips whole cycles in O(1), walks at most one frame
table for the remaining phase, and advances/uploads only the final due frame.
This keeps 20 ms GIF metadata from forcing 50 UI presentations per second
while preserving playback speed. Media Foundation video remains
callback-driven.

The opt-in album-artwork backdrop is a separate bounded source. It reuses the
immutable encoded `sourceData()` owner already accepted for the selected
render-class-0 cover; it never starts a second host artwork request. A
process-pinned latest-only worker decodes, scales, and blurs at most one
768-pixel-edge derivative off paint. Admission is exact across library
generation, selected-album generation, album token, artwork-source token, and
blur. Viewport scrolling and resize are deliberately absent from that key.
Initial, missing, failed, or stale owner results leave the album-derived
material visible. During blur adjustment, hardware and complete CPU paint may
retain the previous derivative only while the exact new-blur target for the
same library, selection, album, and encoded artwork owner is pending or
visibility-deferred. Any authority change rejects it immediately, and a
failed/nonpending replacement returns to album material. Opacity remains a
draw-time scalar.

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
stale covers and placeholder controls from leaking into the empty state.
When a real row is selected, every presentation obtains its vertical origin
from the shared DPI-aware style policy. The origin uses at most an 8-DIP top
inset and clamps to available free space, so the focal art stays near the top
without escaping tiny stages. The same policy is used by cover hit testing.
For the default Spotlight presentation, a second bounded layout pass may cap a
width-limited stage after measuring it. The cap retains the renderer's 24-DIP
vertical reserve, preserves any configured table gap, and reclaims 85% of only
the surplus trailing space for virtual rows. Height-limited Spotlight and all
other presentations retain their authored stage geometry.

```mermaid
stateDiagram-v2
  [*] --> SelectionFollow
  SelectionFollow --> NowPlayingFollow: "context menu"
  NowPlayingFollow --> SelectionFollow: "context menu"
  SelectionFollow --> SelectionFollow: "shared selection changes target"
  NowPlayingFollow --> NowPlayingFollow: "playback changes target"

  state ArtworkPresentation {
    [*] --> Spotlight
    Spotlight --> Binder: "choose presentation"
    Binder --> Flow: "choose presentation"
    Flow --> Shelf: "choose presentation"
    Shelf --> Mosaic: "choose presentation"
}
```

```mermaid
flowchart LR
  C["Configuration change"] --> V{"Custom path valid?"}
  V -- "no" --> D["Album-derived material"]
  V -- "yes" --> S["Bounded signature sniff"]
  S --> I["Still-image backend"]
  S --> A1["GIF / APNG / optional WIC WebP backend"]
  S --> V1["MP4 video backend"]
  I -->|failure| D
  A1 -->|failure| D
  V1 -->|failure| D
  I --> F["Last coherent premultiplied frame"]
  A1 --> F
  V1 --> F
  F --> P["Aspect-fill + album tint + scrim + vignette"]
  D --> A["Artwork presentation"]
  P --> A
  A --> O["Cover remains foreground"]
```

Shared-selection publication is focus-owned. The panel publishes only while it
holds foobar2000's `ui_selection_holder` and has both a real projected album and
at least one valid track. The production handoff consumes the selected
`RuntimeAlbum::tracks` list in its existing stable disc/track order through a
fixed 256-entry plan. Invalid and duplicate handle identities are omitted
without reordering; input and UI work cannot exceed the runtime release bound.
Navigation schedules this complete handle list through a fixed, non-restarting
64 ms transaction, never the per-frame repaint batch. A pending boundary
retains only the newest revision, bounding a held key to one host handoff per
64 ms; palette and artwork remain on their independent trailing 240 ms settle.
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
offsets. The same dirty rectangle clips the native Direct2D command stream.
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

The executable Direct2D regression gate composes these production policies
into three named profiles. The maximum-realistic profile derives its 4K row
and Mosaic working sets from the real layout, virtualization, render-mode, and
decode-size policies, then executes 12 warm-up and 120 measured frames of
resident media/covers, native material, DirectWrite virtual rows, rapid
selection, and scrolling through `GpuRenderBridge`/`GpuSceneResources`. It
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

Inline tracks use the same virtual viewport as album rows. Only completely
visible rows are admitted to paint and hit testing, so the fixed search toolbar
cannot cover or activate a clipped final row. Expanding an album repositions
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

`LibraryConfiguration` v5 is a typed, little-endian, append-only Default UI
element payload. Decode rejects null, empty, truncated, and over-256-KiB payloads
and normalizes every value. Future formats may append fields; readers must keep
the v1/v2 prefixes stable. Version 2 appends the bounded 0–96 DIP
cover-to-table gap. Version 3 appends the background source, a bounded UTF-8
path, tint, readability scrim, and reduced-motion flag. Existing v1/v2 payloads
decode with the album-derived default and no custom path. Version 4 appends the
default-off console flag. Version 5 appends album-art blur and opacity; legacy
payloads receive the inert 40%/50% defaults until that opt-in source is
selected. Do not alter the component DLL name, project GUID, or Default UI
element GUID after a distributable build.

The context menu is a typed configuration surface. Exclusive render, view,
sort, follow, background-source, and direct numeric choices use radio groups;
independent visibility, motion, wrap, and diagnostic flags use checks; file
selection, playback, queue, rebuild, reset, and snapshots are actions.
Unavailable custom-source and static-media motion choices are disabled, and
the file chooser is separate from the selected source so a stored valid path
can be reactivated transactionally.

The focused-track/selected-album playback-queue action is the first root
command; its target is captured before any nested menu can change focus.
**Media** retains Play and the explicit native-action launcher. This topology
keeps the common queue operation direct while preserving lazy construction of
third-party/native context commands.

Each command has an explicit effect class. Play, queue, wrap, and diagnostics
perform no rendering work. View and sort request only a latest-wins projection.
Stage/table appearance changes invalidate only their owning regions; only
geometry or artwork-membership changes advance artwork generations. Selecting
the current radio value exits before normalization. Library refresh uses the
existing deferred timer rather than enumerating immediately after
`TrackPopupMenu`. The primary menu contains one lightweight **More foobar2000
actions...** command; handle collection and `contextmenu_manager` construction
occur only after it is selected, preserving track/album targeting without
making every right-click enumerate third-party commands.

The component never registers a decoder, DSP, resampler, output, or audio-data
service. Playback integration is limited to native play/queue control and
read-only playback callbacks, so rendering and library work cannot enter the
audio sample path.

External `set_configuration` calls are normalized then classified by
`library_configuration_effect_policy.h` before publication. Identical values
return without work. Opacity-only replacement publishes its scalar and
invalidates only the stage. Blur-only replacement cancels only the superseded
derivative, then reuses the already accepted owner; it cannot request host
artwork/custom media, revise art budgets, rebuild the projection/library/layout,
or alter timer scheduling. Exact readiness remains the request/commit gate;
the pending/deferred same-authority presentation rule affects paint only.
Every other difference follows the complete reconfiguration path.

## Non-negotiable implementation rules

- Build snapshots off the UI thread and publish immutable shared pointers.
- Do not enumerate the Media Library, sort, tokenize/fold search, or decode
  artwork or background media in paint.
- Keep all allocations and artwork working sets bounded.
- Preserve previous coherent state while async work changes.
- Forward unknown or modified keys to foobar2000 shortcuts.
- Apply every navigation selection immediately; present its bounded dirty
  regions on one frame commit and debounce palette, artwork, and selection
  handoff to the final target after 240 ms of quiet. The handoff publishes the
  complete existing-order album track list, capped at 256 valid unique handles,
  rather than only an artwork representative.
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
