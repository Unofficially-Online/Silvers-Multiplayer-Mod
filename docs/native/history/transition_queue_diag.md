# Transition queue evidence: history

What was found, and why the code is the way it is. The module:
`src/native/engine/diagnostics/transitions/transition_queue_diag.h` and its Lua surface
`diagnostics/transitions/lua/transition_queue_diag_lua.h`. Why the get-up diagnostic copies queue commands, and why it trusts none of them.

## Copied evidence (28 Oct 2026)

The transition observer accepts a model command as a ticket only after its watch is bound. Commands the pathing
manager queued before that (during the load) were invisible. The queue evidence copies every model command of a
watched ship's runtime ID at the enqueue (kind 1, `PathingManager::QueueSetFlightControlModel`) and at the dispatch
(kind 2, `PathingManager::ApplyQueuedOrders`): the command's first 16 bytes twice, which must agree, its class, its
mode, the recipient, the manager, the open transition scope, and for a dispatch the one enqueue row it matches.

A row is an observation, never a ticket, an allocation generation, a native reference or an authority receipt. The
status says so on every run (`allocation_generation_known=0 ticket_authority=0 atomic_lease=0`). Its selection
never calls the observer's own lookups, so it cannot move their counters. An unknown recipient is counted and its
command is never read: a command address seen before is no permission to read it again. An ambiguous match reads
nothing more.

Decode codes: 1 a model command, 2 another class, 3 type unreadable, 4 outside the image, 5 first copy unreadable,
6 second copy unreadable, 7 the copies differ, 8 the copied type changed, 9 mode out of range. A failed or partial
read publishes no bytes, and no read after X4's own call belongs to this diagnostic.

## Configuration bound to one run

The configure call carries the run's token. It is accepted only if the run's initial state digest equals the digest
of the session's snapshot with the diagnostic get-up plan and the queue evidence suffix, on slot 1 with the fixed
boot options, the fixed watch manifest and last tick 120, before any failure. A loading-UI reload repeats it; the
repeat must find the same image, thunk, start time, port, timeout, digest and run, and all three hook words still
ours.

## Atomic outcomes

Calls, unknown, unreadable and ambiguous counts are published together with the row under the lock, so a status
read while a capture is in progress never mistakes a borrowed read for lost evidence. The open-scope count covers
the whole capture, the stop included.

## The Lua rows (28 Oct 2026)

Added with the copied queue evidence of the get-up diagnostic. A row is one model command seen at the pathing
manager: kind 1 when it is queued, kind 2 when it is applied. It holds the copied command bytes (two copies,
which must agree), whether the recipient is the watched ship, and the link from an applied command back to the
queued one (`source`, `byte_match`). The rows are copies only. They never stand for a ticket the observer
accepted, so the status row states `ticket_authority=0`, `allocation_generation_known=0` and `atomic_lease=0`
on every run, and both the adapter (`tools/dev/native_gate_transition.lua`) and the analyser
(`tools/dev/native_transition_queue_diag.py`) require those zeros.

Rows are exported once each, in order, so the adapter can check its cursor against the status `rows` count. The
status row closes the evidence at the stop (`PLAYER_TRANSITION_QUEUE_DIAG_STOP`).

## Removed (8 Dec 2026)

The module, its Lua methods, switches, tests and tools were removed with the cut of the get-up fixture and the
protocol-2 player probe (group 3 of the 8 Dec cut proposal, accepted by the owner). Its stop reason number, if it
had one, stays reserved. The code is in the history before that commit.
