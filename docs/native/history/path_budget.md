# Path budget: history

The module: `determinism/navigation/path_budget.h` (before the move `lockstep_path_budget.h`). Newest last.

## 2026-10-30: a count instead of the clock (a cost cut)
X4's `UpdateBatch` walks a batch's agents from its cursor. Once the wall-clock time since the pass began (pathing
manager `+0x210`, from QueryPerformanceCounter) reaches its budget (`+0x218`, 1 ms), the remaining agents get a cheap
update and the next pass starts at the first of them, so full updates go round the batch. That split depends on the
clock. `native_gate_path_determinism` bit 2 first lifted the budget so every agent got a full update every tick:
about 9,800 agents in a busy game, a pass of 3.3 ms on a fast PC and much more on a loaded one, where the join stalls
the MoveWorker.

This module keeps X4's round robin and replaces the clock with a count: after N full updates in a batch, the rest of
that pass is cheap. The decision then follows the batch list and its cursor, which must agree between clients
(the PATH_DETERMINISM `walk=` field shows them per tick). A flagged batch keeps X4's guarantee of its first 101 agents.

The clock block (0x56 bytes) becomes: compare the loop index with N-1, then the block's own two exits (stay full,
turn cheap); both jumps stay inside the same function, so a 32-bit displacement always reaches. The block is pinned
whole and written with every other thread suspended and none inside it, checked every gate tick and restored at
the stop. Other modules' pins over UpdateBatch read the original bytes through the gate's patch view.

The old comment said "default off"; since the defaults of 1 November it is on in every session with N = 100.

## 2026-10-30: Linux gate
The same budget was added to the Linux gate (now frozen).

## 2026-12-02: both X4 builds
Addresses map through the build table to the hotfix build; the jump displacements are computed in the running build.
