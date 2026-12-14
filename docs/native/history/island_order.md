# Island order: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/physics/island_order.h`. Newest last.

## 19 Nov: a late joiner solved contacts in another order

With mDeterministicSimulation (PhysicsSystem `+0x2ac`, which X4's scene setup keeps) the velocity solve sorts each
island's contact constraints first: `0x13d71b0` calls `0x1483c30` for the other constraints, then at `0x13d71dd`
QuickSort `0x13eb190` on the island's constraint indices, with the contact manager (system `+0x2b8`) as the
comparator's capture. The comparator (`0x13eb280`) orders by the constraint's 64-bit key `+0x10`, then by body 1's
and body 2's BodyIDs (body `+0x70`).

A ContactConstraint is 0x360 bytes (the array at manager `+0xa8`): body 1 `+0`, body 2 `+8`, the key `+0x10`, the
world normal `+0x18`, then friction, inverse masses and inertia scales to `+0x38`, the point count `+0x38` and up to
four points of 0xc8 bytes from `+0x40` (each the non-penetration part first: r1 + u and r2 cross the normal).
AddContactConstraint (`0x13e4776` and its sibling instantiations) stores the key as the FNV-1a hash of the
SubShapeIDPair: BodyID 1, SubShapeID 1, BodyID 2, SubShapeID 2.

BodyIDs come from the body manager's free list in creation order, so a client that loaded the world (a hot joiner)
holds other IDs for the same bodies and solves the same contacts in another order. After a late join, 61 of 71 live
bodies had other IDs; a docking transport's four contacts with a station's dock area, the same on both clients
(bodies, normals, depths, points), were solved in another order, its pose came out 1.7 cm apart, and a later census
parted on it.

## The fix

The sort call goes through a stub that first gives every constraint of the range the FNV-1a hash of what every client
holds alike, then calls the original sort: each body's owner (the XPhys record, body `+0x50`, its owner `+0`; the
owner's portable ID and which of its two records `+0x260/+0x268` the body is), the normal through the inertia scales
(`+0x18..+0x38`), the point count and each point's first 24 bytes. A body without a keyed owner adds its BodyID
instead (counted unkeyed). Counted: sorts, constraints, unkeyed bodies, equal keys left after the sort (ties: the
comparator then falls back to the BodyIDs), pointer-like words among the hashed bytes (a layout check, 0 expected)
and out-of-range counts.

The key is the solve order's only input the stub changes; the contact cache keeps its own hashes. Armed before the
first frame on the UI thread, by the session's clients and a joiner alike. Pins: the deterministic block (with the
call restored), the comparator, an AddContactConstraint store. Any failure stops the gate with reason 215.

## 22 Nov: the Linux twin and the CONSTRAINT trace

The Linux gate got its twin (linux/gate_island_order.h: the key's bytes alike; the island order test checks the same
golden key). The same stub carries the CONSTRAINT trace (constraint_trace.h); it installs the stub alone, without the
rekey, when the island order is off. The motion watch's ships are traced too.
