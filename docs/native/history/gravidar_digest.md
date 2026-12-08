# Gravidar digest: history

What was found, and why the code is the way it is. The module:
`src/native/engine/determinism/scripts/radar/gravidar_digest.h`. Newest last.

## 2026-10-29: why

In census runs a station's has_scanned handler counted an enemy contact on one client only at tick 2, while every
tick-1 world capture, the Gravidar unit count and the events were identical; in another run an object gained 25
contacts on one client at tick 643. The inputs to contact visibility that the world hash does not cover live in the
Gravidar's unit table, so the digest hashes them per tick.

## The X4 mechanism it reads

- The unit table at `*0x6cf1650`: 256 buckets, each with a lock (+0x88 + b*0x28) and a tree (+0x2890 + b*0x40, root
  at +8, children +8/+0x10, key +0x20, unit +0x28), as the Gravidar's lookup `0x10b2dc0` reads it.
- A unit's radar factor (+0x44) is set by SetObjectFactor `0x10b30c0` from the sectors' periodic factor pass
  (U::Sector::Move `0x784230`: the region interference at the object's position) and from Object::SetParent
  `0x6cdab0`. A sector's next factor pass (+0x448) is now + 1 s at attention >= 5, else now + 5 s plus an unkeyed
  draw (keyed by gravidar_deadlines).
- An active unit (AI::ActiveGravidarUnit, 0xc8 bytes, built by `0x10b2820`) has three scan times at +0xa8/+0xb0/+0xb8:
  last scan, next due, last has_scanned event. A passive unit (AI::GravidarUnit, 0x68 bytes, `0x10b2aa0`) has none.
- The Gravidar's active-source lists (+0x48 pending, +0x60 current) hold the components that
  GravidarListener::OnChangedAttention `0x10ad730` adds while their attention is above 7.
- The Gravidar's sector list (+0x68b8, 32-byte entries, the sector first); a sector with a Gravidar field (+0x442)
  has its factor-pass deadline (+0x448) and attention (+0x1ec) digested.

## How it digests

Every admitted tick (step slot 6, the radar pass already joined) it sums one hash per unit, active source and field
sector, keyed by its portable ID, so the result does not depend on table order. Units, sources and sectors without
a portable key are counted only. Nothing is written. The sector list is read without its lock because the pass that
uses it is joined.

## 2026-10-29: scan times of active units only

A first version read the scan times of every unit. For a passive unit those 24 bytes are the neighbouring heap
block, so the times digest parted between clients at tick 4 with every other part equal. Times now cover active
units only.

## 2026-10-29: change rows

With native_gate_gravidar_digest_rows = N the digest keeps the last state of every keyed unit and field sector in a
bounded table and logs a row with the raw values: for a unit whose factor, class or scan times changed during the
first N ticks, afterwards only when its factor changed; for a field sector at its first sighting and at every change
of its deadline or attention. A unit seen first in its constructor state (factor 1.0, times -1) gives no row. Joined
by (tick, key) across clients, the first differing row names the unit or sector and its values on each client.

## 2026-12-02: both X4 builds

The addresses map to the hotfix build through the build table.
