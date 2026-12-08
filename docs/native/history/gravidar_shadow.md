# Gravidar shadow: history

What was found, and why the code is the way it is. The module:
`src/native/engine/determinism/scripts/radar/gravidar_shadow.h`. Newest last.

## 2026-12-04: why

With native_gate_gravidar_overlap = 'after' the pathing pass ran first and the Gravidar pass after it, so the step
waited for both in turn. 'shadow' runs the gated Gravidar pass beside the pathing pass, and the pathing pass sees
every radar unit as it was when the Gravidar pass was published: what 'after' gives, without either pass waiting.

## What X4 9.00 does (static analysis; the pins hold it)

- The pathing pass's one reader of radar units is the avoidance cache refresh `0xeaf660`: a census of lookups showed
  it is the only caller of the unit lookup `0x10b2dc0` inside the pathing pass. With the ID's bucket lock held
  (worker +0x88 + (id & 255) * 0x28) it looks the unit up (call at `0xeaf85b`), skips it unless its slot 2 says
  active (`0x9c980`: mov al,1; a missing unit and a passive one take the same path, which does not use the unit), and
  under the unit's lock (+0x18) reads its time +0xa8 and, when that differs from the cache's, copies its contacts
  +0x68..+0x70 (`0x10ac970` reads nothing else of the unit).
- The Gravidar pass writes those fields through the active unit's slot 7 (`0x10acd70`, hooked by gravidar_unit: the
  contact sets swapped and the times written under the unit's lock). It changes the unit an ID finds in one place: the
  sector scan's gather makes a passive unit (`0x10b2aa0`) for an object whose node holds none or a retired one (+0x5c
  set), under the bucket lock, at the maker's create path `0x10b2b93`. Nothing else of the pass writes them: retiring
  (slot 1 `0x10ac3d0`, through `0x10b2cd0`) is called by game code (`0x10b2820`, `0x10b2d60`), not by Run or the
  scan; the list apply `0x10abc70` writes the unit's +0x10, +0x4c and +0x54 only.

## The copies

From the publish (the worker lock held over it, so the woken pass waits at Run's first lock until the window is open)
to the pathing join:
- before slot 7 writes a unit, the unit's time and contacts are copied (copy on write);
- before the gather puts a new unit in a node that holds an active one, that unit is copied and pinned as the ID's
  unit (copy on replace, a call at the create path);
- the refresh's lookup takes the ID's unit as at the publish (the pinned one, else the node's) and, for an active
  one, returns this thread's stand-in unit holding the copy, copied now when the pass has not touched the unit yet
  (copy on read). A copy is always taken before the pass's first write to its unit (a writer files its copy before it
  writes; a reader keeps a copy filed before its own), so every reader of a window sees the same.
The copies live in a side table keyed by (ID, unit), emptied at the next window; the Gravidar pass's own reads are
unchanged. A copy that cannot be made stops the gate (reason 62).

## 2026-12-04: the watch

What the static analysis rests on is checked live and counted only:
- Census: the lookup's entry jumps to a hook that runs X4's lookup through a trampoline (its first instruction, then
  on at +5; the refresh's own calls take the trampoline directly). Inside an open window, a lookup by any other caller
  on any thread but the Gravidar thread (told by its TLS slot 0) is counted by caller and thread class, and whether it
  found an active unit. Such a reader reads a unit live, beside the pass. The active vtable is set only by its
  constructor `0x10ac0c0`, called only from `0x10b2820` after a lookup: a unit made active, or retired, inside a window
  shows here with its thread.
- Verify: every fourth window, after the Gravidar join (both passes over), each unit copied on read only (no copy on
  write before or after the window's close) that is still its ID's unit is read again and compared with its copy
  (time and contacts): a difference is a writer the hooks miss (missed=, first ID).

## 2026-12-04: on by default

'shadow' is the session default of native_gate_gravidar_overlap.
