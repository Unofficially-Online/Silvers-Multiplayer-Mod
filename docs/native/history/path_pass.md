# Path pass: history

The module: `determinism/navigation/path_pass.h` (before the move `lockstep_path_pass.h`). Newest last.

## 2026-12-06: why
Stack samples of the pathing thread in a 62-ship battle (9,860 agents): X4's RunPass walks every agent three times on
the pathing thread alone, 1.4 ms of a step. Before its batch jobs, under the manager's write lock (`+0x40`): the
agents' batches (an agent whose flight model became kind 3, or stopped being it, goes to the other sort of batch) and
the map of all agents (`+0x130`) with the per-agent sync (`0xe8f020`: the waypoint events of the write bank nobody
took, the own copy of the read bank, a flag). After them, under the lock again, the map once more: the path length's
count into the write bank (`+0xb90`). Each visit reads and writes its own agent only.

## What it does
Run's call of RunPass comes to `ppass_run`, which does what RunPass does, in its order:
1. the write lock; the new agents dealt into batches by X4's own calls (AssignAgentToBatch for each; then the list
   is cleared);
2. the batches laid out (path_parallel's walk) and, in its key stage on every thread of the pass, X4's per-agent sync
   for each agent with a list of its own, at the pass's game time, and the batch test;
3. the events of step 2 into the command queue in the map's order (ascending runtime ID); the write lock down to a
   read lock;
4. the agents' updates (path_parallel: groups, splices, cursors);
5. the write lock; the counts, on every thread of the pass, after every update is over; the lock left.

X4's RunPass itself runs instead (counted) when an agent is in the wrong sort of batch (`moved=`: X4 moves it; what
step 2 did it would do again without effect), when the agents of the map are not those of the batches (`sizes=`), when
a new temporary zone waits in X4's slot (`slot=`), when a list could not be laid out (`walk=`), and while the gate
does not run the session's passes (`outside=`). A step's passes are the same simulation either way: a client's own
choice, as `native_gate_path_parallel`.

'check': RunPass runs, and after it every agent of the map is compared with what this module rests on: the agent is
in the pass (`check_set=`), its key is its object's runtime ID (`check_key=`) and the count is step 5's
(`check_tail=`). A test switch runs 'check' until a tick and then the pass itself if nothing differed.

Fail closed: RunPass, Run, the per-agent sync and AssignAgentToBatch are pinned; the call site holds our bytes at
every gate tick, else stop reason 242 (path_parallel's, `why=pass_site`); a fault inside the per-agent sync on a
worker stops the gate too. The call lies across two cache lines in one of the builds, so no single locked write
covers it: it is written with every other thread suspended and none on its bytes.

A thread X4 never set up would set its TLS up inside the per-agent sync and lose the pass's time, so the TLS
initialization is called first.

## 2026-12-06: the parked temporary-zone slot
The temporary-zone slot is parked for every pass by tempzone_order (its flag set, no zone): that alone is no reason
to leave a pass to X4.

## 2026-12-07: a session default; a pass that cannot arm stays off and the game plays.
