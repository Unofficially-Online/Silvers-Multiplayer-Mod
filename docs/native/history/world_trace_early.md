# Early world trace: history

Why the world trace got a watch list before the load. The trace itself: `world_trace.md`.

## The early manifest (27 Oct 2026)

The plain world trace arms at tick 1 from the world hash's watch list, so it starts after X4 has already run the
load's first movement work. To see the inputs from the end of the load through the first AI step, the watch list is
configured before the load. Each watched ship is remembered when the load imports it (its object and runtime ID
only: the agent and controller are not complete then and are never read during the import). At the first admitted
frame on the main thread the trace binds: the saved ID must map to the same runtime ID, the ship must be no actor,
and its controller, state banks and agent must agree. Then the first snapshot is taken (`loaded`). After that the
gate takes a snapshot of every watched ship just before and just after the pathing join of each step
(`path_before`, `path_after`), up to the configured last tick.

A loading-UI reload repeats the configure call; the same list is accepted without touching the trace's storage.

Any failure of the bind or a boundary snapshot stops the session with reason 74, shared with the snapshot fixture,
the player origin and the get-up observers. The early trace needs a boot at tick 0, so a hot joiner refuses a
session that has it (`boot_bind:world_trace`).

It became the base of the other load-time traces of the same days: the world queue trace, the world wait trace,
the world action trace, and the get-up transition observers all require it.
Removed in cut group 4 (8 Dec 2026): the load-time world trace chain, dead in play.
