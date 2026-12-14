# Gravidar wide: history

What was found, and why the code is the way it is. The module:
`src/native/engine/determinism/scripts/radar/gravidar_wide.h`. Newest last.

## 2026-10-29: why

A station's attack script entered on one client because the station's event_gravidar_has_scanned posted on one
client only. The post rows (gravidar_posts) showed one pattern: each one-sided change was a station dropping ships at
its first scan after they had warped into a temporary zone of its own sector, and all ships of one temporary zone
behaved alike on a client; which client dropped them differed from zone to zone. Census positions and parents agreed
on both clients.

## The mechanism in X4 9.00 (static analysis)

- Each Gravidar sector entry (worker +0x68b8, 32 bytes: the sector, then its group vector) holds one 0x58-byte group
  per zone: the zone, the near list +0x08 (units with range < 100 km), the wide list +0x20 (range >= 100 km:
  stations), neighbour group indices +0x38, done +0x50. The update `0x10b1810` keeps the vector sorted by the zone's
  ADDRESS (lower bound `0x10cae90` on the pointer), so a temporary zone made at run time lands wherever the client's
  allocator put it.
- The scan `0x10b34c0` gathers every group's entries (0xc0 bytes: the object, +0x10 contact set, +0x28 second set,
  +0x70 position, +0xa0 unit, +0xa8 size, +0xac range, +0xb0 factor, +0xb4 visibility, +0xb8.. flags), then for each
  group G in vector order runs the pair checks `0x10b4100` (both sides fill): G.near x G.near, G.near x each later
  neighbour's near list, and for every group H: G.near x H.wide and, while H is not done, G.wide x H.wide. Right after
  them it applies G's lists, near then wide (`0x10b5410` called at `0x10b3ce4` and `0x10b3cf1`): slot 7 of each due
  unit (the contact sets and the has_scanned post), `0x10abc70` (live and player view flags), then the entry's sets
  are cleared.
- So a wide unit of H is applied before the near entries of every later group G are checked against it; those
  detections land in the cleared sets and are thrown away with the next gather. A station sees the ships of its own
  zone and of zones at a lower address, never the others. Near units are complete: every check that fills them runs
  before their group's apply.

## 2026-10-29: 'wide'

The wide-list apply call (E8 rel32, one locked compare-and-swap inside a cache line) goes through a thunk slot to our
apply, which keeps the list and, at the call of the last group with entries (every later group empty, so every pair
check of the scan has run), applies the kept lists in vector order with X4's apply. A wide unit then gets every
contact its pair checks found, whatever the address order. Near-list applies are unchanged; an empty wide list is
passed through in place. This changes play: stations see the ships in range in every zone of their sector. Failures
(a foreign return address, a group outside the worker's sector entries, kept lists of another scan, overflow, an
unreadable list or group, an exception in an apply) stop the gate with reason 150; the call word and the pins are
checked every gate tick. The stop restores the call; lists still kept are applied first when the next call of their
scan arrives. This mode is in no session.

## 2026-10-29: 'sort'

No code patch; it needs the gated Gravidar frame and the world identities. The gated publish runs with the worker's
ready lock held (recursive, inside ai_schedule's sector order when that is armed), so the pass it kicks waits at its
lock barrier (`0x10ae24c`) while, under the list lock, every sector entry's zone groups are permuted into portable
order: saved ID < created ID (temporary zones with a created identity) < runtime ID (no portable identity; the
clients create in the same order, so runtime IDs keep that order). Neighbour group indices are remapped with them.
The scan then processes and applies the groups in that order, so a station sees exactly the zones that sort before
its own (and its own), the same on every client. After the pass has joined, before anything else can use the vectors
(the update looks groups up by address), the address order and indices come back, before ai_schedule puts the
sector list back. The settle checks each vector's bounds and its zone sequence; a busy worker, a changed vector, two
zones with one key, an unreadable group or a capacity overflow stop the gate (150); the stop waits (bounded) for an
idle worker and restores.

## 2026-10-30: the Linux gate

The Linux gate ports 'sort' with its own platform facts (GWIDE_OWN_PLATFORM).

## 2026-12-04: unnamed zones are a level

Zones without a portable identity are the temporary zones X4's region thread makes at the cells of a field around a
player: a level, not a fault. The status had them as 'unmapped', which the defaults' watch treated as a degraded
counter: a player in a field got an ERROR DEGRADED row every second (about 110 a step at 60 Hz). They are now
'unnamed' (a sum over the sorts) and 'unnamed_now' (the last sort's count). sort_us = the time of the sort and its
settle, summed over the steps, and the longest step's.

## 2026-12-04: kept plans

The sort was 0.9 ms of a 57 ms step in a two-client battle: read_local 0.44 ms for two reads a zone and the identity
lookups 0.45 ms, for about 2,500 zones of which a handful change in a step. Each sector entry now keeps its plan: the
zones' runtime IDs in address order, their keys and classes, the permutation, the moved and unnamed counts. A sort
whose runtime IDs equal the kept ones, and whose zones without a saved ID still have the key and class they had,
takes the kept permutation: the same order, counters and order hash as the full plan. A saved ID is a pure function
of the runtime ID while the identity table is sealed; the plans are used only then and dropped when the seal, the
table or its count changes. Created IDs come and go with the created table, so those zones and the unnamed ones are
asked again whenever the identity generation is not the plan's. The runtime IDs are read in one guarded pass instead
of two read_local calls a zone. native_gate_gravidar_plans = false plans every sector anew (a measurement).

## 2026-12-06: scanned sectors only

With native_gate_gravidar_scanned only the sectors the pass scans are sorted (gravidar_players).
