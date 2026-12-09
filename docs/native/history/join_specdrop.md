# Join specdrop: history

What was found about the load's one-shot view cache requests at a late join, and why the module is the way it is.
The module: `src/native/engine/session/join/join_specdrop.h`. Oldest first.

## The load's one-shot cache specifications (5 Nov 2026)

Loading a save leaves every component a pending cache-specification list at component `+0xd8`
(`AddCacheSpecification 0x3d5180`). The load's entry is the one-shot kind 7 with the flags `0x19`: the cached parent,
the pose, and `0x10`. The component's live flags at `+0x1e0` also hold `0x19`.

The joiner's first `BuildCache 0x3d4a80` applies each list to its subtree: `PropagateCacheFlags 0x3d46b0` with the
ancestors' due flags or-ed with the child's `+0x1e0`, which sets `+0x1e0` again. Then it frees the list. So the
words that the PEND section of the join package writes into `+0x1e0` are overwritten in the same frame, and the
joiner republishes every posed component.

Measured in a late-join test with PEND on: 425,464 `PropagateCacheFlags` calls in the joiner's step after the join,
against 6,163 in the session's. A navigation controller that was new in that step was refreshed by the
republication's transform query one step before the session refreshed it.

## What specdrop does

On every component that PEND would write, the joiner clears the flags of its kind 7 entries when the session's record
for that component (the SPEC section, sorted by portable ID and kind) holds no kind 7 entry. A component counts as
posed when both of its view cache slots hold a pose pointer (view 0 at `+0x108`, view 1 at `+0x188`). A view the
engine has yet to publish once keeps its publication.

`BuildCache` still takes and frees the list and keeps `+0x1e8`, the subtree's count, as its own. Together with PEND's
`+0x1e0` nothing of the load is republished. The module never frees or moves an entry and never touches `+0x1e8` or
the list's count. It needs join package version 13 or later.

## Tried and dropped (18 Nov 2026)

In late-join tests, `native_gate_join_pend` together with `native_gate_join_specdrop` parted the shared runtime IDs
two ticks after the join, so the pair was dropped. The drift after a late join was found elsewhere (fleet leaders'
rotations behind gates, see the join history). The switch stayed as a diagnostic, off by default.

removed by cut group 6a (hot-join closed rows)
