# Transition queue: history

What was found, and why the code is the way it is. The module:
`src/native/engine/diagnostics/transitions/transition_queue.h` (part of the transition observer). Why model commands
get tickets, and how a ticket moves.

## Deferred model completion (27 Oct 2026)

When the player stands up or sits down, X4 swaps the ship's controller at once but changes the ship's flight model
later: the controller queues a SetFlightControlModel order with the pathing manager
(`PathingManager::QueueSetFlightControlModel`), and the manager applies it in a later pass
(`PathingManager::ApplyQueuedOrders`). So a controller change is only complete when that order has been applied.

With the saved watch (schema 2), each such order of a watched ship gets a ticket. At the enqueue: the order's first
16 bytes are copied twice (they must agree and start with the order's vtable), the mode (0..6) decoded, the manager
must be X4's pathing manager, and no open ticket may hold the same command address. The ticket (state 1) is
complete before X4's original takes ownership of the command. At the dispatch: the only accepted caller is the
return address inside ApplyQueuedOrders (`0xeacf66`); exactly one open ticket must match the command, its bytes,
the ship's runtime ID and agent; then state 2, and after the original returns, with the bytes copied again, state 3.

A ticket links back to the transfer and publication events of the same ship, so an applied model can be joined to
the controller change that caused it. A zero model alone is never a takeover acknowledgement: consumers must join
the explicit transfer, publication and enqueue records.

## Separate from the raw world queue

The tickets are private to the saved watch. They never create raw world queue rows and never change the world
queue's coverage or which of its errors are accepted. Commands of other classes count as `queue_other`, unknown
recipients as `queue_unknown`, and a call on an imported ship before the bind as `prebind`.

## Removed (8 Dec 2026)

The module, its Lua methods, switches, tests and tools were removed with the cut of the get-up fixture and the
protocol-2 player probe (group 3 of the 8 Dec cut proposal, accepted by the owner). Its stop reason number, if it
had one, stays reserved. The code is in the history before that commit.
