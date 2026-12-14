# UI guard: history

What was found, and why the code is the way it is. The module:
`src/native/engine/presentation/ui/replay/ui_guard.h`, its table `ui_guard_table.h` and
its Lua surface `presentation/ui/replay/ui_guard/ui_guard_lua.h`. Report: reports/LOCKSTEP-UI-GUARD-20261101.txt. Newest last.

## Why a guard (early Nov)

The UI replay captures the stock UI actions family by family. Everything it does not take yet is containment's job:
every world-changing stock UI entry point of the inventory (tools/dev/ui_guard_inventory.py, generated into
ui_guard_table.h against the pinned X4.exe: FFI exports and the Lua C functions the engine registers as globals, P0
left-overs to P3) is refused while a person's UI runs it on one client, unless an armed replay family captures it
below the entry.

## When a call is refused

Only in the local phases, by the replay's own rule (uirep_local_phase: slot 6, render slot 10, the slot 4 dispatch of
presentation ids, an open presentation scope); not in the probe's own frame (rid_probe_frame,
gate.runtime_ids_probe), and not while the replay applies (uirep_replaying). Simulation code (MD, AI, jobs) calling
the same functions passes untouched. A call with its check-only flag set is a query and passes.

## What a refusal returns

The function does not run. It returns zero (false, 0, NULL, 0.0), an empty string for const char*, a zeroed struct
with empty strings for a struct returned through the hidden pointer, and no Lua results for a Lua C function. Each
refusal is counted per entry (status), queued for the probe's log (UI_GUARD_REFUSED) and its info line.

## The hook

A five-byte jump at the entry (one compare-and-swap in its 16-byte block) to a stub that loads the entry's index and
jumps to one shared routine. The routine saves the argument registers and xmm0..3, asks uiguard_decide, restores them,
and either jumps to the entry's trampoline or returns the refusal value. The trampoline is the prefix copied with its
RIP-relative displacements moved and a conditional branch pointed at an absolute jump to its target, then a jump
behind the prefix; an entry that is a tail jump goes to its target. Nothing of ours is on the stack while X4's function
runs, and the shared routine has an unwind entry. The region is allocated near the image so every entry reaches its
stub with a rel32 jump.

## Named rows

A row of AddUITriggeredEvent names its screen and control, one of SignalObject its signal. They are read from the Lua
call's stack the way the stock function reads them (lua_tolstring of arguments 1 and 2, or 2).

## UI-only events

AddUITriggeredEvent of a (screen, control) pair in uiguard_ui_only runs where it was made: no MD cue of the base game
or a DLC listens for it (tools/dev/ui_guard_inventory.py UI_ONLY_EVENTS). It is counted (allowed=) and logged.
TopLevelMenu '' is Helper's show of the HUD's top level menu: every client at the first game plan change after a load
(menu_toplevel.lua), after an undock, and whenever a menu closes in flight (helper.lua closeMenu).

## Lifetime

Armed after the replay (gate.ui_guard). The pins of every entry are checked first (prefix bytes and a SHA-256 of the
function's first bytes); any mismatch refuses the arming. Installed with the replay at its first pass, checked intact
every pass (a lost patch stops with 164), removed behind the window.

## Claims

Replay families that capture in this hook claim entries (ui_build: build, assets; ui_missions: missions,
conversation; ui_compslot, ui_inventory, ui_faction, pilot_foot_guard; docs/LOCKSTEP-REGISTRY.txt section 3). Each
entry holds at most one family's handler. A claimed entry is installed whatever the groups say; in a local phase its
handler answers first (1: handled, its value returned), otherwise the guard's own rule applies. A family claims at its
arming, before the install, and never an entry another family holds (claim_taken) or one an armed family covers with
its own hook (claim_covered: two patches at one entry).
