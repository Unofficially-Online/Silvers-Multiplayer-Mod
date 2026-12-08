# Spline flight: history

The module: `determinism/flight/spline.h` (before the move `lockstep_spline.h`). Newest last.

## 2026-10-27: tracing spline flight, fresh obstacles, joined results
Ships on routes fly with a SplineFlightControlModel. The module swaps the model's Update entry in its vtable. For a
fixture ship it records the model and the pathing-state slot before and after (raw bytes: they hold pointers, so
they are diagnostics and never portable hashes), the flight parameters (Agent `+0x340`) and the front of the pending
request deque.

`native_gate_spline_refresh` forces fresh obstacle geometry before each fixture update: the same X4 helper as
steering refreshes it, but spline flight keeps its obstacle publication time at `+0x108` and its vector at `+0xf0`;
setting the time to -1 makes the helper rebuild. Contact membership and every avoidance calculation stay X4's.

`native_gate_spline_join` waits before a fixture's update until its front route request is published. The pending
deque (`+0x428`: proxy, map, map size, offset, size; two request pointers per block, a power-of-two block map) is
owned by the pathing owner; the front request's status (`+0xa8`: 0 pending, 1 published by the calculator or set
inline by the request builder) and flags (`+0xac..+0xaf`) are read under the result critical section the calculator
publishes under. The update consumes the front request (its route replaces the provisional segments and spline
progress restarts) in the first update that finds it published, so without a wait the consumption tick follows
wall-clock completion. The wait copies nothing, cancels nothing and runs no job: X4's calculator produces the
route and X4's update consumes it; the publication lock is released between reads so the calculator can finish.

## 2026-11-01: every spline ship (cause B)
In four-client long runs a courier left a station's pad and started a path identically on all clients; its next
update gave another pose on one client while target, path, Agent, flight parameters, cache and previous pose were
equal. The spline request the path started (slot 4, the request builder, into the calculator queue) was published
before that update on one client and after it on the other, which then flew its provisional segment one tick
longer. The calculator thread is one FIFO worker, and four X4 processes on one PC starve it unevenly.
`native_gate_spline_join_all` extends the bounded wait to every spline model's update (`SPLINE_JOIN_ALL_TIMEOUT`).
A timeout, an unreadable deque, an unknown status or an unavailable calculator stops the gate (reason 58). The
motion watch's request rows were added for watched ships at the same time.

## 2026-11-07: the spline phase
Under the spline phase (`spline_calc_watch.h`) the calculator publishes only at the frame's phase points, so a
request's status in a pathing pass is the same on every client and an update consumes a route exactly when a phase
published it. The joins do not wait then: an update waiting for a request of its own pass held the pathing join past
its 5 s (stop reason 23).

## 2026-12-02: both X4 builds
Addresses and code literals map through the build table.
