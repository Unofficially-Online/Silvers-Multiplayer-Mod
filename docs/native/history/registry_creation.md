# Registry creation: history

What was found, and why the code is the way it is. Newest last.
Module: `src/native/engine/determinism/creation/registry_creation.h` (before the move `lockstep_registry_creation.h`).

## 2026-10-28: provisional constructor identity and pre-ready operations

The construction fixture generates one ship (handle 0x500000003: tick 5, serial 3) through the ship generator, which
initialises it and creates its pilot. Before that ship is ready for the gate, the clients need to know two things:
that the object each client made is the same kind of object with the same owner and relationships, and which native
calls touched it before it was ready. This module records that as evidence only: it never writes an actor array, a
cache, a native object, a timer, RNG, a prepared tick or a readiness flag. A diagnostic identity is not operational
readiness, and there is no API that publishes an actor from it.

Identity edges, at most four, in order: the pilot creation's entry (0) and leave (1) for the selected subject, the
generate's leave (2), and the setter's stage-2 leave (3). At each edge the selected token (object, runtime ID, true
owner, handle, execution tick, thread) must stay the same, and the object is read: the registry map
(g_UniverseIDMap `0x6cf1500`) must be the map passed in and unchanged across the edge; Find (`0xced70`) is called
twice and must give the token's object both times; the passive presence (registry origin identity) must be stable,
the class U::ShipExtraLarge (`0x2b99a88`), the owner present and equal to the true owner, the macro the fixture's,
the owner faction `player`, and at edge 3 the controller, agent and state slots (agent `+0xad0`) must be the token's.
The pilot edge must come from InitializeShip's pilot call (return `0xc8224f`) under a valid generate -> initialise
parent chain, with no pending update and no operation yet.

Find is called here as an added diagnostic lookup, so its faults are handled: only an exact read access violation at
one of Find's four registry loads (`0xceda1`, `0xcedcb`, `0xcedd8`, `0xcedfc`) is recoverable; every other exception
reaches the enclosing creation trace's finally.

Operations: every registry observation of the selected runtime ID or object (all 17 update kinds) is kept, up to 256.
Only kind 6 (AI) observed inside one of the four origin-scope sources, owned by the same thread and matching the
context's entity chain, has an exact return boundary: it is paired with the scope and closed when the scope leaves
(normally or by unwind). A surrounding AI call cannot pair a parameters or nav update. A paired operation is classified
as the ranged interrupt of `orders.base` (verified caller `0x1066dc6`, range 0..4, mode 1) or as AIDirector::Move's
script call (`0x106e3fb`) with the interrupt origin hooks owned; anything else is unsupported. The passive context is
not inspected for unrelated or pre-selection objects, and the metadata reads happen outside the module's lock; the
resident row keeps any refusal and never grants an operational actor lookup.

The thread's last error is saved and restored around every entry: these run inside X4's calls.

## 2026-10-28: reattachment across X4's Load

The configuration has two modes, read from the agreed preimage's suffix: mode 1 configures once before the load
(boot phase 0), mode 2 (ACK2) may configure again after X4's own Load lifecycle (phases 1..3) and must then match
the earlier configuration, the creation RNG's acknowledgements and the attach state exactly. The prepared ACK2
identity is published only under the exclusive creation lock; the registry lock is not held, and no native original is
called. The stop also closes a configuration that already checked the creation state but has not yet taken this
module's lock.

## 2026-12-02: one gate for both X4 builds

Find's pin, the map global and the four fault addresses go through the build table.
