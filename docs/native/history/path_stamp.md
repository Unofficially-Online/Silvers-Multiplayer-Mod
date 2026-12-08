# Path stamp: history

The module: `determinism/navigation/path_stamp.h` (before the move `lockstep_path_stamp.h`). Newest last.

## 2026-12-06: why
The walk of the navigation stamps (`path_determinism.h`) took 1.3 to 1.5 ms of a step after the pathing join: 0.7
to 0.8 ms to walk and sort the batches' members, 0.6 ms to refresh about 10,000 controllers. Before it the MoveWorker
waited 4 to 5 ms for the pathing pass doing nothing, and then, on 60% of a battle's steps and 76% of a busy save's,
for the radar pass that runs beside it.

## What it does instead, in the gate's path release
1. In the wait for the pathing pass: once `ppar_run_pass` has laid out its batches (`ppar_lists_event`), their lists
   stand still until the next release (the pass's own walk check stops the gate otherwise), and the MoveWorker, which
   alone changes objects and controllers, is here. It makes the walk's sorted list now (`path_det_collect`, reads
   only). The cursors the walk's hash covers are those the pass leaves (`ppar_jobs`' `cursor_after`).
2. Right after the pathing join, before the radar join: the plain stamps. X4's refresh of a controller whose stamp is
   older than the step and whose cursor is not the read bank writes the stamp and the cursor, and beyond that acts
   only on three things of the read bank: a pending transition (its entry: PostTransitionEvents does nothing else
   for none), a waypoint time over the limit (-0.9999) and an arrival not yet told. The pathing pass writes the other
   bank, and it is joined; with none of the three, the refresh is those two stores, into fields only the refresh
   reads and writes. They are made here without the call. A controller already current or not due is taken as the
   walk takes it.
3. Where the walk was (after the radar join, the settles and the temporary-zone grant): X4's refresh for every other
   controller, in the walk's order, so every event is posted where, when and in the order it was.

The order and stamp hashes are the walk's: what X4's refresh will store for a controller of step 3 is known at step 2
(the step's time, the read bank); one that stores something else is counted (`unexpected=`). So a client with this
switch and one without compute the same world: a client's own choice, as `native_gate_path_parallel`.

Off for a step (counted, the walk runs whole where it was): the pass did not lay out its batches (`inline=`), the
list could not be made, a phase of the local hold or a watch window is open (`held=`), or the early-read test switch.
An identity table that changed since the list was made: the list is made again (`remade=`).

'check' stores nothing at step 2, only what would be stored (each controller's kind); the walk then runs whole where
it was and every refresh is compared: the list (`check_list=`), the kind at the walk against the kind at 2
(`check_kind=`), and what X4's refresh changed in the controller and the bank's three things against the kind
(`check_store=`). `failures=` is their sum.

The waypoint time limit is read from the refresh's own `movsd` load (a RIP-relative constant), so it is the running
build's value.

## 2026-12-06: a session default (merged the same day).
