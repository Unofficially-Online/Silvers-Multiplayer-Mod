# Creation trace: history

What the construction observer followed, the rules it keeps, and where it stands. The module:
`diagnostics/traces/creation_trace.h` (old `lockstep_creation_trace.h`); its contract and wrappers:
`creation_trace_contract.md`, `creation_trace_forward.md`. Oldest first.

## The construction fixture (27 Oct 2026)

In the construction test an MD command reserves one ship at tick 5 of the fixture world: the builder
`ship_arg_xl_builder_01_a_macro` for the player, handle `0000000500000003`. The trace follows that one construction
through X4's own code, call by call, to show what a deterministic construction would have to cover. It only
reads: X4's objects, random state and queues are untouched. A reservation is joined to the arguments X4 lends
and to later returns; none of this enrolls an actor or proves that no worker thread touched the ship.

The command reserves at tick 5, and MD runs the queued Setup action either in that tick or in the next native tick.
The trace joins that event's own tick to the one reservation still pending, instead of relabelling the reservation
tick as the execution tick. That is admission for the diagnostic, never a bind.

## Two phases

Phase 1 (the MD Setup action, on the UI thread): Generate, InitializeShip, the pilot creation, and the setter that
publishes the ship's Static movement controller (`U::StaticMovementController`, vtable `0x2a34b38`, at the ship's
`+0x200`). Exactly one of each. Phase 2 (the same tick): the NavigationController create (vtable `0x2c51158`), the
Agent constructor, the setter that replaces the Static controller by the NavigationController, and the builder's
deferred bind callback, which closes the window. Exactly one of each again.

Checks that are the way they are for a reason:
- The ship must be a `U::ShipExtraLarge` (vtable `0x2b99a88`) with the fixture's macro, whose runtime ID (`+0x8`) is
  not yet in the saved-ID map, read twice equal; its true owner (`+0x348`) is the player.
- The Static controller has no audited owner member: only its exact type and the ship's published pointer are read,
  never navigation fields.
- A freshly allocated controller has not installed its vtable yet. Those partial reads are kept explicit; only a
  completed return demands the full relationship: controller `+0x28` the ship, `+0x30` the Agent's banks
  (Agent `+0xad0`), `+0x40` the Agent, and the Agent's `+0xef0` the ship.
- The token gains an Agent only after its constructor returned.
- Each snapshot is taken twice and must be equal: the thread's game time (TLS `+0x300`), view (`+0x314`), random word
  (`+0x318`), the pathing bank selectors (`0x38f4ee4`, `0x2f4b6f4`), the identity, the controller's refresh time,
  cursor and parameter deadline (`+0xc0`, `+0xc8`, `+0xd0`), and the Agent's probe deadline and banks.
- Only the reserved UI creation window is observed. A covered call on another thread that names the candidate ship is
  recorded as an unsupported access.
- Draws and setter calls by other callers inside the construction (the loadout, NPC and Positional code) are recorded
  as ancillary, with their call sites checked against the contract.

## Exceptions and restore (27-28 Oct 2026)

A fault inside a hooked original closes nothing from its arguments, its thread storage or its out-references, whose
lifetime the exception may have ended: the record is marked unwound and incomplete, never closed with a made-up zero.
A failed page-protection restore or cache flush is counted apart from whether the compare-and-swap took the word, so a
rollback keeps ownership of a word it changed. The optional NPC execution, pilot and deadline stacks have no complete
closure contract for an abnormal exit, so the trace refuses while any of them is on; they are off in the fixture.

## Outside the window (27 Oct 2026)

The trace's entry checks first read the window flag and return, so creation calls outside the reserved window cost
one atomic read. Matched callbacks of a foreign Agent creation are kept as foreign; stale callbacks never close the
window.

## What followed (28-29 Oct 2026)

An opt-in construction random-state intervention (`determinism/random/creation_rng.h`) and a provisional constructor
identity (`determinism/creation/registry_creation.h`) were built on the trace's records and lock. On 29 Oct the
ship-loadout key (`native_gate_spawn_rng`) took the same Generate entry for every ship creation and became a session
default; since then the trace refuses whenever the spawn RNG is installed. The fixture's tools
(`tools/dev/native_creation_trace.lua`, `native_creation_evidence*.py`, `build_native_management_overlay.py`) have not
changed since 28 Oct.

## Rows

Local diagnostic only: pointer addresses and the physical bank order are never portable identities or lockstep
hashes. A record has 18 bounded parts (call, arguments, two snapshots, four identity samples, eight raw bank and
parameter dumps, the origin scope, the phase and draws). An unfinished record can be read only after the trace closes,
and stays invalid.
