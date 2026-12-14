# World trace: history

What the world trace records and why it reads X4 the way it does. The modules:
`src/native/engine/diagnostics/world_trace/world_trace.h` and its Lua surface `world_trace_lua.h`; the watch list
taken before the load is `world_trace_early.h` (`world_trace_early.md`). Newest last.

## Watched ships after a load (27 Oct 2026)

After the session's save loads, watched ships moved differently on two clients from the first ticks. The trace
wraps the movement calls X4 makes for a watched ship (the ship's own update, the navigation controller, the
pathing agent, the steering and spline flight models, the first AI step) and records a snapshot before and after
each call: the RNG word, the thread's game time and view, which pathing state bank is read and written (the two
globals must sum to one, and must not change during the call), both state banks, the agent's parameters and state,
the obstacle-probe deadline, the controller's state, the flight model, the slot passed in, and the pathing
manager's pass values. The manager's values include local wall-clock budgets: they are evidence for reading, not a
key to compare across clients. Each wrapper calls its original exactly once, even if tracing fails.

Only complete layouts are read: the flight model must be one of the three known classes (steering `0x3a0` bytes,
spline `0x4b0`, linear `0x270`), else the snapshot fails rather than counting as coverage. The layouts belong to the
exact build verified before the gate installs; six functions are pinned whole: Agent::SetFlightControlModel (model
selection and allocation), the linear model's constructor and update, the Agent update that encloses them, and two
functions it calls. No getter is called, no extra site patched, no actor registered, nothing written.

## Command queues (27 Oct 2026)

The agent consumes two vectors of 0x90-byte movement commands (`+0x6a8` and `+0x6c0`) before it updates its model.
Each vector is copied twice and its bounds read again; no queue accessor is ever called. A command's vtable becomes
an RVA and its target's runtime ID a portable key; an unknown target fails the snapshot.

## Travel snapshot (29 Oct 2026)

The travel snapshot patches one byte of the Agent update, so that pin is taken over the function as it is without
the patch (`tsnap_unpatched_hash`).

## Nesting and storage

A trace record notes its parent (the record open on the same thread), so nested calls (an AI step inside an agent
update) can be put back in order. Raw blocks contain local pointers and padding: they are for reading by eye, never
for a portable hash. The record storage is allocated once and never reset or reused, also after the stop or an
incomplete record, because a hooked call may still hold a record.

## Arming and rows (27 Oct 2026)

Without the early list, `gate.world_trace(last)` arms at tick 1, from the world hash's watched objects
(`native_gate_world_hash_watch`), once the world hash has scanned without failures and the ship, navigation, agent,
flight and spline hooks are in. A watched object that is an actor of the session is refused. A baseline snapshot of
every watch is taken at once. With the early list (`native_gate_world_trace_early`) the same call only checks that the
early watches are the world hash's watches, in the same order, with the same objects, and takes the baseline.

A loading-UI reload repeats `gate.world_trace_config`. The exact same list is accepted as a read-only retry; this is
why that call does not use `accept_ui` (the loading UI is not yet the simulation's UI).

One record is exported as 27 rows: `WORLD_TRACE_EVENT` (the call: hook kind, thread, parent, order, dt, time,
cheap and player flags, caller, script, program counter), then for "before" and "after" one `WORLD_TRACE_STATE` row
(RNG word, TLS time and view, the bank indices, the model's class and size, the stage reached, the queues' counts)
and twelve `WORLD_TRACE_DATA` rows: the raw bytes of the state banks, parameters, agent state, model, slot,
controller state, timer, manager, both command queues and their portable references. The raw blocks contain local
pointers and padding: they are for reading by eye, never for a hash compared across clients. The export only reads
the records: the state hashes do not change.

Status schema 3 (`WORLD_TRACE_STOP`) added the early fields.
Removed in cut group 4 (8 Dec 2026): the load-time world trace chain, dead in play.
