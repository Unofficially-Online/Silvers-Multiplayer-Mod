# World wait: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/scripts/world_wait.h`
(with world_wait_rng.h, determinism/scripts/lua/world_wait_lua.h, world_wait_pins.h). Newest last.

## 2026-10-27: observing chosen saved Waits
Saved AI scripts that were blocked in a `<wait>` are put back while the save loads. The observer hooks
WaitAction::Reattach, the restore method X4 calls for each blocked action, and records for a manifest of chosen
saved Waits (owner, script, version, saved start, bounds) what X4 read and wrote: the Wait's expression, the
context's wake flags, reason and deadline, the thread's RNG word, before and after. It changes nothing: X4's own
call runs once on every path. Only calls from the importer's return address count as restores; other callers
are counted as foreign. Owners are matched shallowly first (context, entity, saved ID), without calling X4's
script getters.

## 2026-10-27: trampolines before the hook
The thunk is written while its page is still private and writable, before any X4 code jumps to it. The entry is
swapped with one aligned 8-byte compare-and-swap, under the restore lock, so a stop that races the install cannot
miss the installed bit.

## 2026-10-27: pins
The arm checks whole functions: the importer, the saved-slot selection, the Wait constructor and Reattach, the
blocking predicate, the timed-wake path, the range evaluation and its RNG calls, and the saved XML time reader
with its decimal parser, digit classifier and four floating-point constants. The manifest's saved times are that
reader's bits, so a manifest and the portable decimal reader (native_gate_decimal) refuse each other.

## 2026-10-29: shared entry
The load-time AI Wait RNG (ai_wait_rng.h) uses the same entry and thunk. If the trace is not configured it
installs the entry itself with the same compare-and-swap. Other modules that read code bytes see X4's original
bytes under our entry jump, so their fingerprints still match.

## 2026-10-28: an anchor observer for the FindComponent experiment
`world_wait_anchor_observer` lets the scoped FindComponent RNG experiment (world_find_rng_config.h) see each
observed restore before and after X4's call. The observer never calls X4's function itself.

## 2026-10-29: our entry jumps and other modules' pins
With the portable decimal reader armed first, the AI Wait RNG was refused: its pins hash the stock decimal reader
whole, and the decimal module had replaced that function's first five bytes. Since then other modules' pins read
X4's original bytes under our entry jumps, so both arm together in either order.

## 2026-12-02: both X4 builds
Addresses map to the hotfix build through the build table.

## 2026-12-04: one boot bound
Load-time calls are keyed only within the boot bound. Each load-time keying module (this one, world_queue,
world_action, world_position) had its own fixed 120 s, shorter than the portable wire's 600 s startup bound, so a
load between the two would have left calls unkeyed without a stop. `boot_limit_ms()` is now the one bound for the
gate and these modules; a call past it is followed by stop 26 at the next boot frame.
Cut group 4 (8 Dec 2026): the trace half removed; the Reattach hook, its thunk and pins stay for the AI wait RNG.
