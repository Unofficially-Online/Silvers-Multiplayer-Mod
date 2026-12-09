# Transition observer: history

What was found, and why the code is the way it is. The module: `src/native/engine/diagnostics/transitions/transition.h`
and its Lua surface `diagnostics/transitions/lua/transition_lua.h` (native_gate_player_transition_observer, diagnostic, part of the get-up
fixture). What a player's stand-up does inside X4, and how the observer records it without trusting a pointer.

## Controller transitions (27 Oct 2026)

When a player stands up from a ship's seat or sits down, X4 changes the ship's controller: the PlayerController
(`0x2c39488`) and a NavigationController (`0x2c51158`) take turns. Three X4 entries carry the change:

- the transfer `0xea4c00` (next, old, player flag, extra): a new controller is built from the old one and takes the
  agent; afterwards the old one must not own the agent and the new one must, with the player flag as given;
- the owner publication, the movement-controller setter in ShipSmall's vtable slot 829 (`0x6cd8b0`): the ship gets
  its new controller; the old one may already be destroyed when it returns, so it is never read on return, and the
  new one may have been refused, so the published controller is read first;
- the input activation `0xd88710` (context 8, SPACE): turns the player's flight input on or off (the byte
  `0x2f4b828` before and after).

The observer is independent of the world trace's fixed NavigationController binding, whose lifetime failures stay
strict. It calls no X4 getter, and its sequential reads are diagnostics, never a lease on an owner or a generation.

Then the ship's flight model follows later through the pathing manager's queue (see `transition_queue.md`). A
completed model change alone is no takeover acknowledgement: consumers must join the explicit transfer,
publication and enqueue records.

## Reading the ship (27 Oct 2026)

Only small ships of the watch are read (vtable ShipSmall `0x2b7feb8`): the ship's ID must map to its saved ID, its
owner getter (vtable `+0x1620`) must be GetTrueOwner, and its owner faction (`+0x348`) must have a lowercase ID
string. The controller (`+0x200`) must be one of the two classes and point back at the ship (`+0x28`), its slots
(`+0x30`) must be the agent's state banks (agent `+0xad0`), the agent (`+0x40`) must point back at the ship
(`+0xef0`), the owns-agent byte (`+0x58`) and the agent's player byte (`+0xf79`) must be 0 or 1, and a model
(`+0xf10`) must be in the image and point back at the agent (`+0x10`). Each state is read twice and must agree. A
stock slot's PlayerController counts as a PlayerController (30 Oct, `pslot_canonical_vtable`).

## Scopes and order (27-28 Oct 2026)

Each observed call opens a scope on the thread (a TLS chain), so an event knows its parent, including an excluded
nested callback, which shadows its parent. The native owner binding can activate input synchronously after the
publication but before the publication returns, so a model event looks up the open publication ancestor too.
Every call counts as open from admission to return; the stop records how many were open (`restore_open`).

When X4 throws through a hooked call (28 Oct), the direct scopes are cleaned up in a `__finally`, an unfinished
event is closed with error bit 64, and the unwind is counted (`direct_unwinds`). Queue unwind coverage is separate
and not established by these counters (`queue_exception_cleanup=0`).

## Both X4 builds (2 Dec 2026)

The RVAs are the 9.00 image's; on the hotfix build they map through the build table.

## The Lua rows and status (27-28 Oct 2026)

`PLAYER_TRANSITION event=..` is one observed call: its kind (controller transfer, owner publication, input
activation, model enqueue, model dispatch), tick, order of entry and exit, parent event, thread, caller, error bits,
the queue receipt it joined, the transfer and publication it links to, the controllers before and after, and the
watched ship's state before (`s0=`) and after (`s1=`). A state block is the saved and runtime IDs, the ship, its
controller, agent, slots, faction, model, the controller's and model's class, whether the controller owns the agent,
whether the agent is the player's, and the owner faction's name.

With the separate saved watch (status schema 2) two more row kinds exist. `PLAYER_TRANSITION_WATCH` is the watched
ship's state at the bind with its macro and owner. `PLAYER_TRANSITION_TICKET` is one model command the pathing
manager queued for it, with its bytes before and after the dispatch. Ticket rows are exported only after the stop,
when no hook is open, so a ticket is never read while it can still change.

The status row carries several fixed zeros (`atomic_lease`, `generation_exclusion`, `faction_exclusion`,
`early_import_coverage`, `raw_world_coverage`, `queue_exception_cleanup`) and `raw_pointers=1`. They state on every
run what the evidence does not cover, and the adapter requires them. The direct-call counters (`exception_schema=1
direct_calls direct_returns direct_unwinds`) were added on 28 Oct, when the hooks learned to clean up when X4 throws.

## Removed (8 Dec 2026)

The module, its Lua methods, switches, tests and tools were removed with the cut of the get-up fixture and the
protocol-2 player probe (group 3 of the 8 Dec cut proposal, accepted by the owner). Its stop reason number, if it
had one, stays reserved. The code is in the history before that commit.
