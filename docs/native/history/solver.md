# Solver observer: history

The modules: `diagnostics/traces/solver.h` and its scope type `solver_scope.h` (before the move
`lockstep_solver*.h`). Newest last.

## 2026-10-27: observing the motion solver with proven ownership
X4 flies a ship by handing a motion solver four inputs (acceleration, local velocity, pose, velocity). The player's
controller holds its own solver block (`+0x3b0`) and calls it from its integration; a navigation agent holds one at
`+0xf80` and calls it from its flight update. The observer patches the solver's entry and claims a call only when
exactly one owner matches and its saved identity checks out: the player's controller (owner 0) or one of the saved
fixture ships (owners 1..12). Every other call, including those of dynamic registry ships, passes through and counts
as excluded coverage, not as a failure.

A call is also checked against its bracket: the return address must be the owner's known call site, the arguments
must be the owner's own fields, and the scope opened by the flight wrapper or the player observer must be the
current one on the same thread and tick. Evidence that is missing or contradicts the bracket counts as a failure and
never silently narrows what is compared.

The solver header is read as selected fields without virtual tables or self-pointers; alignment bytes the
constructor never writes are kept, so raw equality stays strict and a difference there is reported, not excluded.

The prologue moved to the trampoline is the verified six bytes `push rbx; sub rsp,0x60` with no RIP-relative operand;
the trampoline carries unwind data for exactly that prefix so an exception unwinds through it. The shared thunks are
sealed before the entry jump is published.

Flight callbacks the observer excludes run inside a kind-0 scope, which shadows them without claiming owner 0 or
publishing an outer owner's last result.

## 2026-10-27: why the scope type is a separate file
The flight wrapper (`flight.h`) and the player observer open a scope around the X4 call they wrap, so the scope type
must exist before `flight.h` is included, while the implementation sits in `solver.h`, which comes later. A scope is
owned by the stack of the thread that opened it and is only an observation bracket: it is never passed to X4 and
never used as an X4 context.

## 2026-12-02: both X4 builds
Addresses map through the build table to the hotfix build.

## Removed (8 Dec 2026)

The module, its Lua methods, switches, tests and tools were removed with the cut of the get-up fixture and the
protocol-2 player probe (group 3 of the 8 Dec cut proposal, accepted by the owner). Its stop reason number, if it
had one, stays reserved. The code is in the history before that commit.
