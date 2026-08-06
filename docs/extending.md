# Extending Music Library Visualizer

## Add metadata

1. Add the bounded SDK field to `AlbumInput`.
2. Add its sanitized display value and optional folded key to `AlbumRecord`.
3. Populate it only in `LibrarySnapshot::build()`.
4. Extend a comparator or search blob deliberately.
5. Add 0/1/10k/100k tests and hostile string-size coverage.

Paint code must not retain SDK handles for every album.

## Add a library view

Append `LibraryViewMode`; never reorder persisted values. Increment
`library_view_mode_count`, add one comparator path, and test that the new order
is a complete permutation. Avoid a per-query sort.

## Change an artwork presentation

The current product contract intentionally exposes only Single Cover and Mosaic
Wall. Do not reuse retired serialized values or reintroduce a presentation as a
hidden setting. If a future product requirement truly adds one, assign a new
sparse wire value, define explicit cover/prefetch caps, keep geometry independent
of the snapshot, and prove that rapid navigation/resize stays within the fixed
GPU, decode, and CPU-fallback budgets.

## Add configuration

Append fields to the binary payload and bump `current_version`. Preserve decode
support and every existing byte offset for all supported versions, including
retired codec-only slots. Add a named `IntRange` or enum normalizer, and
normalize at the command, decode, and encode boundaries.

## Artwork rules

- Decode only requested visible/prefetch entries.
- Cache a reduced working bitmap, never the original decoder surface.
- Respect entry and byte budgets.
- Cancel stale requests by snapshot generation.
- Keep backdrop and palette authority strict. A changed authority uses the
  clean fallback; only an exact same-authority pending or visibility-deferred
  blur may retain its prior derivative.
- The only foreground exception is one render-class-0 Single Cover owner from
  the same library generation while the exact selected owner is pending.
  Library change or Mosaic presentation must clear it, and it must not create a
  second decode target, cache key, request class, or GPU-budget entry.
- Contain or crop artwork deliberately; never stretch it.
