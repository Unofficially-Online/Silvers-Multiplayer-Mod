# World queue: history

What was found, and why the code is the way it is. The modules:
`src/native/engine/diagnostics/world_trace/world_queue.h` with its parts in `world_queue/`, and its Lua surface
`diagnostics/world_trace/world_queue/world_queue_lua.h`; the load-state sample is `world_queue_phase.h` (`world_queue_phase.md`). Before the move the
module was `lockstep_world_queue.h`. Newest last.

## 2026-10-27: what is traced

Ships' path orders reach their agents in three steps, and the module hooks each:
- `U::Path::PathingManager::AddOrder` (`0xeacd40`, entry): a script or AI hands the manager (g_PathingManager
  `0x6cf21c8`) an order for a runtime ID. After the call the manager owns the order: the module never reads it on
  the return path, not even to validate it.
- the agent's append of a pending record (`0xe89e40`, entry), which ApplyQueuedOrders' dispatch calls;
- the dispatch call inside `PathingManager::ApplyQueuedOrders` (`0xeacf60`: `mov rax,[rcx]; call [rax+8]`, native
  return `0xeacf66`).
The order types recognized by vtable: AddTargetPointToPathOrder (`0x2c513d8`, 0xb0 bytes: a FlightPoint record at
`+0x10`, vtable `0x2c4f578`, its reference runtime ID at record `+0x10`; a related runtime ID at `+0xa0`),
AbortPathOrder (`0x2c513b8`: related ID at `+8`), SetRollResetOrder (`0x2c51538`), SetRequireFinalRotationOrder
(`0x2c51518`), SetRequireFinalPositionOrder (`0x2c514f8`: a byte 0 or 1 at `+8`) and SetFlightControlModelOrder
(`0x2c51c38`: a mode 0..6 at `+8`). Other types are not decoded.

## 2026-10-27: ownership and lifetimes

An enqueue's order belongs to the manager after the original call returns. The module keeps a ledger of order
lifetimes: transferred at enqueue, claimed at dispatch, retired after it. A dispatch must claim exactly one
transferred lifetime of the same runtime ID, and its decoded order must equal the enqueued one. A receipt for an
observer (the player transition module) is issued before ownership moves, because the consumer may dispatch before
enqueue returns. The receipt is valid only after a complete typed copy of the order and an exact check of the
manager and the recipient; it is never inferred from error bits after a partial read.

Observers get a copy of the event on the stack, never a ledger entry, and never a right to keep or read a
transferred order. The transition observers (schema 2) are independent of the ledger: they never change it and
never call the original, and the enqueue's end gets no order pointer.

A dispatch still owns its order until X4 destroys it after the call site, so the order is read again after the
call. An append's source record is deleted by the dispatch only after the append returns, so it too is read again.

## 2026-10-27: the exact nested origin

The append runs inside the dispatch. To prove that an append came from that dispatch, the dispatch call site is
rewritten into a call through a resident pointer (`ff 15`), to a forwarder on the gate's thunk page that makes a
proper ABI call. The forwarder has registered unwind data (`RtlAddFunctionTable`, a 0x28-byte frame), so the append's
return address is exact and stack walks through it work. A per-thread scope (TLS) links the append to the open
dispatch; a nested dispatch replaces the scope even when it is not traced, so an inner call never borrows an outer
order's lifetime. `world_queue_emit` is an independent emitter of the same trampolines, kept for the test harness.

## 2026-10-27: the source of an order

The current script ExecState (`Scripts::g_CurrentExecState` `0x38f4c60`) names who queued it: its tag at `+0x38`
(0x66 an AI script, context at value - 0xa8; 0x5d, context at value - 0xb0), the context's lifetime at `+8`, the
program counter at `+0x18`. For AI scripts the script name and the entity (`+0x120`, runtime ID at `+8`) are read
twice and must agree. MD naming stays unsupported. The NPC provenance guard proves only its current live ExecState;
a false answer means "not bracketed", whatever the thread or view.

The source status in the rows: 0 no ExecState, 1 stable but not bracketed, 2 bracketed by the NPC provenance guard,
3 a Value of another kind, 4 unreadable, 5 changed between the two reads.

## 2026-10-27: admission and restore

Hooks admit a call only while the trace is enabled, not restoring, the session is active and the tick is inside the
trace window. Open calls are counted; the restore first closes admission, keeps the peak of calls still open, then
puts the three 8-byte entry words back by compare-and-swap.

The NPC provenance trace may ask whether the current call is early (before admission, inside the boot bound). That
answer is wired only after the queue trace configured, and true means a bounded early context, never "inside Load".

## 2026-12-02: one gate for both X4 builds

Vtables and callers are compared as 9.00 RVAs after mapping from the running build.

## 2026-12-04: the boot bound

The early context's time bound is the gate's boot limit (`boot_limit_ms()`), which is the portable wire's startup
bound when that is on.
Removed in cut group 4 (8 Dec 2026): the load-time world trace chain, dead in play.
