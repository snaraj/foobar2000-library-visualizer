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

## Add a render mode

Append `RenderMode`; never reorder persisted values. Add a `ModePolicy` with
explicit cover and prefetch caps, then implement geometry independently of the
snapshot. Animation state must remain finite and cancellable after resize,
device recreation, library rebuild, or selection change.

## Add configuration

Append fields to the binary payload, bump `current_version`, retain v1 reads,
and add a named `IntRange` or enum normalizer. Normalize at the command,
decode, and encode boundaries.

## Artwork rules

- Decode only requested visible/prefetch entries.
- Cache a reduced working bitmap, never the original decoder surface.
- Respect entry and byte budgets.
- Cancel stale requests by snapshot generation.
- Retain the previous coherent frame until its replacement is drawable.
- Contain or crop artwork deliberately; never stretch it.
