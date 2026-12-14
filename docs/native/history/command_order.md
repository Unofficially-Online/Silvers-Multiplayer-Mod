# Command order: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/scripts/command_order.h`. Newest last.

## 2026-10-29: what X4 does
Events posted with `EventSource_PostEventDeferred` become commands {+0 kind (3 = insert event), +8 source runtime ID,
+0x10 event, +0x18 time} in the payload (+0x10) of 0x40-byte nodes of the std::list `g_EventCommandQueue` (sentinel
+0, size +8), under its CRITICAL_SECTION. `PathingBatchJob` collects its batch's commands privately and splices them
at the tail of that list under the same lock, so the pass's segment is in job completion order: thread timing.
`FlushCommandQueue` inserts each event into its source's time multimap, FIFO on equal times, and the event order
fix (event_order.h) keeps native order inside a source run. So two events of one source at the same time from
different batches are delivered in completion order.

## 2026-10-29: why it was looked at
In a long census the only keyed attention differences in 3000 ticks were three pairs of low-attention small ships
whose ConnectTo swapped by one tick, each pair in unrelated sectors, after an event order hash difference with
equal counts.

## The census
Each admitted frame the queue's tail is noted before the pass is released, and the segment appended up to the join
and path determinism's stamping is read under the lock (the stamping's RefreshFromPathingState posts transition and
waypoint events: one of the ships connected from a WarpEvent, through WarpEvent::Dispatch, Space::AddChild and
ConnectTo). Per source (grouped by runtime ID) the commands are taken in queue order. Status: segment size, sources
with two or more commands (multi), pairs out of (time, event type) order (unsorted) and equal in both (ties: only
the payload could order them), commands of sources without a portable identity (local), an order-free set hash, a
hash of every source's sequence (portable keys; local sources count with key 0), and the same hash with every
source in canonical order (canon: equal on all clients unless ties remain).

'sort' gives each multi source whose segment commands are all inserts its own commands in (time, event type,
queue) order by exchanging payloads among that source's nodes; no node moves, other sources keep their places, and
groups with other kinds are left (mixed).

## 2026-10-29: trace rows
In the next census the set, sequence and canonical hashes parted at the same tick with four commands on both
clients and no multi source, so the differing command had no row. The trace rows give every source of the segment
a row, with per command its kind, queue position and up to two portable keys found among the event's qwords
+0x8..+0x40 (the event's targets: a ship, a gate, a zone).

## 2026-10-29: after the stamping
The segment is read after path determinism's stamping, whose refreshes post events of their own.

## 2026-12-02: both X4 builds
Addresses map to the hotfix build through the build table.
