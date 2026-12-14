# World position receipts: history

The modules, all in `src/native/engine/diagnostics/world_trace/world_position/`: `world_position.h` (observation),
`world_position_hooks.h` (patches, pins, arming), `world_position_lua.h` (rows), `world_position_passive.h` (the
second observer's callback table), and the GetSafePos receipts in `world_safe_position.h` /
`diagnostics/world_trace/world_position/lua/world_safe_position_lua.h`. Before the move all were `lockstep_world_*`. Newest last.

## 2026-10-28: receipts, not evaluations
Added during the hunt for script random draws that differed between PCs at load time. The MD action CreatePosition
(`Scripts::CreatePositionAction::Execute`) evaluates a position through one outer function that calls, in order,
`Component::GetTransformRelativeTo` for the space object, the radius of a random range, and inside that
`Random::WithDistribution` for the draw. The module patches the outer's entry, the two call sites in the outer and
the sampler's entry, and records what each call read and returned for actions the world action trace selected.

It is a receipt and nothing more: no evaluation of its own, no random-state write, no reference taken on an X4
object, no identity made canonical. Addresses in a row are local evidence and never shared IDs. A receipt is a fixed
little-endian record, cut into rows of 256 bytes.

The guard words around each call are a bounded partial reread of the action's execution record, context, script
descriptor, program and node (not a hash of the whole program). The offline parser must join each receipt to its
completed parent action receipt. Between the guard before and after a call only the random state may advance; X4's
real time must stay equal.

The stack slot T of each frame is supplied by the wrapper (its own return-address slot), never guessed from a
helper's frame. The stack bounds of the sampler's frame and the outer caller's frame must stay the same between
before and after.

Only the branch with one sampled range is supported; exact, list and failed-range paths are marked as unsupported
(`WP_TYPE`).

Cleanup (the RNG experiment's and the passive callbacks' finish, then the event's completion) runs in a `__finally`
before the event is published, even after a failed read or an X4 exception, and never takes `wp_lock` there.

Each of the four patch sites keeps its protection and cache-flush debts apart from whether its bytes are ours, so a
failed protection restore or flush is retried at the stop even when the swap itself succeeded.

## 2026-10-28: optional branches and stack intervals
The optional branches (space, reference, range kind) are read from X4's own inputs (`wp_branch`), not inferred from
which calls happened, and checked against the calls that did happen (`wp_branch_counts`). The radius call without a
transform call is checked by a witness of its frame (`radius_witness`).

## 2026-10-28: the passive sidecar and GetSafePos
The GetSafePos action evaluates a candidate through the same outer. Instead of a second set of patches, the wrapper
calls an optional, immutable table of passive callbacks (`world_position_passive.h`); `world_safe_position.h` fills
it and records the candidate of one selected action (the session snapshot's `move.idle`, version 4, index 51).
The callbacks only watch: the wrapper keeps the one call of X4's original, and it calls them for every invocation,
also for a denied scope and in the exception cleanup. The GetSafePos record starts with the position receipt's
encoding; that prefix does not mean the position receipts admitted the call. Both frames of a GetSafePos record
must lie in the same thread's stack interval: a stack switch or a grown interval between the copies is not
supported. Its status reads the position receipts' patch state under their own lock, which is never taken from a
passive callback.

## 2026-12-02: both X4 builds
The 9.00 addresses map through the build table to the hotfix build like every other module.

## 2026-12-04: load-time bound
The guard accepts the load phase only within the boot time limit (`boot_limit_ms`).
Removed in cut group 4 (8 Dec 2026): the load-time world trace chain, dead in play.
