# Transition prebind receipt: history

What was found, and why the code is the way it is. The module:
`src/native/engine/diagnostics/transitions/transition_prebind.h` and its Lua surface `diagnostics/transitions/lua/transition_prebind_lua.h`.
The command X4 queues before the watch exists, and how its return is proven.

## The early command (28 Oct 2026)

While the session's save loads, the input activation of the player's context (the SPACE callback, context 8, at
boot phase 2) calls the PlayerController's slot 51 (`+0x198`, `0xd8dd00`). That function queues a model command for
the player's ship with the pathing manager, from the return address `0xd8dd26`, before the transition watch is
bound. The normal tickets begin only after the bind, so this command had no receipt, and the get-up action at tick 30
could not prove that the ship's model state came from an initialization that had returned.

## Three phases

- Phase 1, the enqueue: the only candidate is the single saved watch's runtime ID from that caller, inside the open
  activation event on the same thread, at boot phase 2, tick 0. The command is copied (mode 0), the manager must be
  X4's, the slot must still hold `0xd8dd00`, and the ship's state (PlayerController, owns its agent, player flag)
  and registry slot are read twice and must agree. The receipt reserves the command and writes ticket 1 (state 0).
- Phase 2, the acknowledgement: the enqueue returned normally on the same thread, the event complete and clean.
- Phase 3, the bind: at boot phase 3, tick 0, with exactly one open scope, the activation event complete with input
  off before and on after, the phase clocks in order inside it, the bound watch's state and registry equal to phase
  1's. Then ticket 1 becomes state 1 and the receipt is final.

A second command, a dispatch before the bind, a changed watch, binding or digest, or any failure poisons the receipt
with a reason bit (1, 2, 4, 8, 16, 32, 64), and the bind fails. The tick-30 action checks that ticket 1 was then
dispatched and completed in an admitted step before the action (state 3, a clean dispatch event), and records the
action's tick and clock once.

## Partial load and repeated dispatch (28 Oct 2026)

A loading-UI reload repeats the configure; it must find the same run, image, thunk, start time, port, timeout,
digest and all three hook words. A partial load refuses, and a retired ticket dispatched again poisons the receipt.

The receipt never uses the copied rows of the queue evidence, and its identity guards are sequential reads, no
lease on the object or its owner. The receipt is a local observer's prerequisite. It is not a record that the model's effect happened, and it is no
lease on X4's objects: every status row carries `atomic_lease=0`.

## The Lua rows (28 Oct 2026)

Added with the prebind receipt of the get-up diagnostic. In that fixture one client loads the session's save with
the scout ship of the identity plan as the player's ship. While the load activates the player's input context, X4's
PlayerController initialization queues a model command for the ship before the transition watch is bound. The
receipt records that command in three phases: queued (phase 1), returned normally (phase 2), bound to the watch at
the end of the load (phase 3). The get-up action at tick 30 then requires that the same command was dispatched and
completed first.

The rows are exported once each and in order, so the adapter can check its cursor against the status `rows` count
and a log analyser can tell a missing row from a repeated one. The status row ends the receipt at the stop
(`PLAYER_TRANSITION_PREBIND_STOP`). Several status fields are fixed zeros
(`atomic_lease`, `allocation_generation_known`, `queue_exception_cleanup`): they state on every row that the
receipt is an observation, not a lease on the X4 object
and not a record of queue clean-up after an exception. The adapter (`tools/dev/native_gate_transition.lua`) and the
analyser (`tools/dev/native_transition_prebind.py`) both require them to be zero.

## Removed (8 Dec 2026)

The module, its Lua methods, switches, tests and tools were removed with the cut of the get-up fixture and the
protocol-2 player probe (group 3 of the 8 Dec cut proposal, accepted by the owner). Its stop reason number, if it
had one, stays reserved. The code is in the history before that commit.
