# Transition rows: history

What was found, and why the code is the way it is. The module:
`src/native/engine/diagnostics/transitions/transition_rows.h` (native_gate_transition_rows, diagnostic). Why the
highway entry's transition events were logged, and what the question turned out to be.

## Two ships warped one tick apart (29 Oct 2026)

In a long census run two ships warped into an unkeyed space one tick apart on the two clients (one at 1990 on
client 2 and 1991 on client 1, the other the other way round), with every warp row before them equal. A highway
entry was the first suspect. It runs through three queued events:

- The ship's pathing transition names the entry gate. `RefreshFromPathingState` (`0xea2a20`, at the path stamping
  after the pathing join, at the synced time and in portable order, or earlier on a lazy transform query at the
  querying thread's time) calls `PostTransitionEvents` (`0xea35e0`). That posts a `TransitionEvent` (vtable
  `0x2ba9f90`: `+0x18` the ship's ID, `+0x20` a flag) to the gate with the thread's game time. It is not
  immediate: it waits in the gate's own time-ordered queue, first in first out for equal times.
- `ProcessDueEvents` (`0x99bb50`) delivers it through `TransitionEvent::Dispatch` (`0x9abe30`) to the gate's slot
  29 (`HighwayEntryGate` `0xd9fb50`, `Gate` `0x5cdbb0`). The highway entry gate's handler posts the ship's
  WarpEvent into the highway's zone, again queued with the thread's time.
- The next pass delivers the WarpEvent (the warp RNG rows).

An event carries the time it was posted, and a pass delivers every queued event whose time is not after its own.

The module points the TransitionEvent dispatch entry (vtable slot 2 at `0x2ba9fa0`, the image's only reference to
Dispatch) at a wrapper. It logs one row per delivery before running the original: tick, ordinal in the tick, the
gate's key and class, the ship's key, the flag, the event's time, the delivery time (the thread's game time) and
whether it ran on the UI thread. The delivery time is the thread's game time at TLS `+0x300`. Joined across
clients with the warp rows, which carry the WarpEvent's time too, they name the link where the two clients part:
the transition's post time (the stamping's synced time or a lazy query's), its delivery tick and order at the gate,
or the warp. Nothing is changed. The pin is the Dispatch function.

## The answer: new temporary zones

The next run had no transition rows for those ships (warp time 0), and the image showed new temporary zones made by
the pathing jobs instead. The fix was the temporary zone order (determinism/navigation/tempzone_order.h, on in every
session since). The transition rows stayed as an opt-in diagnostic.

## Stop reason (1 Nov 2026)

The stop reason was 144, shared with the tempzone order, until 1 November 2026; it is 145 since
(docs/LOCKSTEP-REGISTRY.txt).

## Removed (8 Dec 2026)

The module, its Lua methods, switches, tests and tools were removed with the cut of the get-up fixture and the
protocol-2 player probe (group 3 of the 8 Dec cut proposal, accepted by the owner). Its stop reason number, if it
had one, stays reserved. The code is in the history before that commit.
