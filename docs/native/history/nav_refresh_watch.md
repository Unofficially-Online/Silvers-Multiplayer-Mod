# Nav refresh watch and local hold: history

What X4's navigation refresh does, why it is hooked, and what each user of the hook found. The modules:
`src/native/engine/determinism/navigation/nav_local_hold.h` (the hook and the hold) and
`src/native/engine/diagnostics/watches/nav_refresh_watch.h` (the watch and the store counts). Newest last.

## X4's refresh (9.00)

RefreshFromPathingState `0xea2a20` (rcx the controller) refreshes when the calling thread's game time (TLS `+0x300`)
is past the stamp `+0xc0` and the read selector `0x38f4ee4` differs from the cursor `+0xc8` (the tests at `0xea2a55`..
`0xea2a75`). It then stores that thread's time into `+0xc0` and the selector into `+0xc8` (`0xea2aa6`, `0xea2ab3`),
re-parents the ship (`0xea35e0`) and posts events. Any transform query (GetTransformImpl `0xea5a90`) or Move runs it
first, on whatever thread asks. Path determinism bit 1 stamps the batched agents on the main thread after the pathing
join; the others stay lazy.

## The watch (6-9 Nov 2026)

On a joiner Zone::GetSafePos's ship boxes differed in rotation without breakpoints and were equal with them. The
watch asked which thread refreshes a controller first after each pathing bank flip. The hook counts and records only:
the entry's first five bytes (`mov [rsp+0x20],rsi`, no rip operand) become a jmp rel32 to a stub on our page, and the
trampoline replays them and jumps to `0xea2a25`. Each call counts by thread and, predicted from the original's own
test, whether it refreshes. A refreshing call in the window writes a row: tick, thread, caller, the controller's
object ID (`[+0x28]+8`), selector, cursor and stamp before, the caller's time, and whether it won (`+0xc8` equals the
selector after the original: 0 when another thread stored after it).

- 9 Nov: the probe's arming block runs twice, so arming again with the same window answers 1.
- 9 Nov: `native_gate_nav_refresh_watch_owner`, rows for one object's controller with its stack, to see who reads a
  slot ship's transform on a joiner from H-1 (its PlayerController refreshed every tick there, its stamp still the
  session's).
- 9 Nov: `native_gate_nav_refresh_watch_handover`, the window around the handover tick H once H is known.

Installed and restored with every other thread suspended (portable math's freeze) and none inside the 5-byte window.
The pin is the whole function's 537 bytes, the same pin the join and the world hash take.

## The local hold (3 Dec 2026)

In a three-player game, from tick 18440 (two ticks after player 2 came into the sector where player 3 flew with a
wingmate) until 21681, the path determinism walk on client 2 found exactly one controller more already current in
every frame than on clients 1 and 3: the stamps hash parted, the order hash stayed equal. Something on client 2 alone
read the wingmate's transform between the bank swap and the walk and refreshed it at its own thread's time. The census
timing root of that ship differed at 19800 and 21600, the relay counted 3,600 mismatched ticks, and the next census
agreed again. It is the same class as an earlier release-check split: a client's presentation reading a ship it does
not hold in its view cache, whose first call is this refresh. What the refresh writes is simulation state: the stamp
and cursor the census hashes, the re-parent, and the transition and waypoint events, at the reader's moment instead of
the walk's.

The hold: on the UI thread inside one of the client's own phases (the UI's slot 6, the slot 4 dispatch of its
presentation IDs, an open presentation scope, the render's slot 10, a client-only view call), a call that would refresh
returns at once, as the original does when the cursor is current. The claims' damage inside those phases is the
simulation's and passes. The walk refreshes the controller in its order at the step's time on every client. The reader
gets the same transform where GetTransformImpl reads the bank by the selector (`0xea3e10`); otherwise the cached pose
(`+0x60..+0x9f`) of the walk's refresh, one pathing step older, for that read only. It became a session default. The
reader rows go to the probe's log, not the crash notes.

## Store counts and the store owner (4 Dec 2026)

In a two-player game with the players apart, the census of 12600 parted on one NPC ship only, timing root only: the
refresh stamp `+0xc0` was one step apart, everything else equal. The store counts asked whether a thread other than the
walk's refreshed it: every call that would refresh outside the walk, counted per thread with its name, stored or held,
batched or not, and its first callers. Three runs from that game's save, at 60 and 30 Hz, 21,641 ticks each: one
thread only, the MoveWorker (which is also the gate's UI thread), from GetTransformImpl (`0xea5af5`) and `0xea786b`,
the same counts on both clients at every status tick. No pass, job, render or main thread asked. The store owner (only
the walk's thread may refresh) held the load's refreshes (21,888, the same on both clients) and nothing after. What
parted 12600 was a refresh before the walk on client 1's own MoveWorker, fixed by the walk's restamp in path
determinism.

## The walk's direct call (5 Dec 2026)

`native_gate_path_det_fast` (a session default): the walk calls X4's original through the trampoline when the hook
would run its calls unchanged: installed for the hold alone, no watch window, and the walk's thread in none of the
hold's phases.
