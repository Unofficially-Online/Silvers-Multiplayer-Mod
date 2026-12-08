# Hybrid sectors: history

What was found, and why the code is the way it is. Module: `src/native/engine/determinism/attention/hybrid.h`
(before the move `lockstep_hybrid.h`). Newest last.

## 2026-11-01: hybrid sectors, slice H1

From the latch of tick T on, the sector S_k (class 0x58) that holds pilot slot k's ship at that latch is owned by client
k, for every listed slot k (one sector per owner, never two owners in one sector).

Attention (view points call in): client k evaluates the objects of S_k (S_k itself and everything below it along the
`+0x70` parents) with the shared view points plus its own slot's ship; every other object, on every client, with the
shared view points only (the pilot slots that own no sector). The other clients leave slot k out of the latched list
altogether, so S_k runs there at the attention it would have without that player (no physics scene, no stand-in camera,
the linear flight model, scripted combat). What follows the latched list (scenes, stand-ins, policy, shape intervals)
follows each client's own list: on client k it still holds slot k, so S_k keeps its scene and stand-in there. At the
latch of T every client recomputes the chains of its former and its new view points (the owner too, whose list did not
change), so the ancestors of S_k (cluster, galaxy) drop to the level they have without slot k everywhere.

Boundary, fail closed: at every latch from T on, an owner's ship must still be alive and inside its sector (owner_lost,
owner_left) and no other slot's ship may be inside an owned sector (other_entered): the handover that a second player or
a departure would need does not exist in H1. Any failure stops the gate at its next tick (187, why=).

Members: at the first hybrid frame, every imported object (and, with native_gate_created_identities, every live created
object) below an owned sector, found through the identity tables and X4's registry find (`0x6cf1500`, `0xced70`);
rebuilt from every census capture (entered=, left=). A member whose movement controller the census decodes is a mover:
only Positional objects (class 77, as the census's verified class bitmap says) have the movement controller at
`+0x200`. Either the NavigationController (vtable `0x2c51158`): its current pathing slot, at controller `+0x30` plus
the bank index (g_PathingStateBufferIndex `0x38f4ee4`, 0 or 1) times `0x1a0`, 0x60 bytes (position, the three axis rows,
linear velocity); or one of the two getter forms, by the controller's vtable `+0x30` (StaticMovementController::
GetTransform `0x10ba20`: the transform at controller `+0x10`; `0x46ff70`: at `+0x20`), 0x40 bytes (position, rows).

Record (the owner, every frame): section 'hybrid' (input kind 0x59) of its blob, little endian:
- 0 version 1 | 1 flags 0 | 2..5 the state's tick (u32) | 6..13 the sector's portable key | 14..15 movers (u16) |
  16..23 a digest of every mover's quantized entry | 24 entries n (0..P);
- then n entries of 36 bytes, in a round robin over the movers: portable key (u64), parent tag (u32: the low half of the
  mixed portable key of the parent), position in the parent's frame (3 x int32, mm), rotation (3 x int16: x, y, z of
  the unit quaternion with w >= 0 of the matrix whose columns are the local axes, Q15), linear velocity (3 x int16, 1/4
  m/s; 0 for a getter form).
25 + 36 n bytes; n shrinks to the room the blob has left (squeezed=). At most 5 entries: 25 + 5 x 36 = 205 of the blob's
240 bytes.

Apply (every client, the admitted blobs, identical everywhere): a record is accepted from an owning slot only, for that
slot's sector, with a state tick newer than that slot's last and older than the admitted tick; anything else stops every
client alike (record_*). A missing record counts only 16 ticks after T (the input delay and lookahead). The receipt
(records, entries, missing, a fold of the payloads) joins the declared state through the input multiplexer. Proxies: on
the clients that do not own the sector each entry is kept as that member's published pose and compared with the local
copy (error, parent mismatches, unknown keys): status only, nothing is written into the engine.

Census (native_gate_world_hash_stride): each captured item is classified (live: its parent chain; absent: the member
table) after the capture hashed it. The outside items go into four outside roots exactly as the capture's domain roots
take them (saved ID little endian, domain SHA-256, key order), the inside items into one inside root.
gate.hybrid_census returns HYBRID_OUTSIDE_1:tick:count:r0:r1:r2:r3 for the declared state in place of the full roots,
and a summary.

Private slots: from T on an owner's ship is left out of the slot receipts of the declared state (PSTOCK flight state,
pilot fire, PILOT_SHIPS rows): its state is S_k's.

Not in H1: the handover; objects crossing the boundary (counted); shared engine resources used inside an owned sector
on one client only (the runtime ID head, natural RNG draws, events to MD and AI, the pathing budget); display of the
proxies; frozen proxies. The module only reads: no patch, no hook. The attention split rides the view points'
evaluation, the census its capture.

## 2026-12-02: one gate for both X4 builds

The addresses are mapped to the hotfix build through the build table like every other X4 address.

## 2026-12-07: the way back (native_gate_hybrid_back = B)

A test: from the latch of tick B on, every slot is every client's view point again, as before T; the records, the
census's outside roots and the private slots go on, and nothing is corrected. What is apart then, and whether it comes
together, is the question.
