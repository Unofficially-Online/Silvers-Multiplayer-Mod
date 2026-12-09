# Pilot camera: history

What was found, and why the code is the way it is. The module: `players/camera/pilot_camera.h`. Newest last.

## Why it exists (piloting prototype, late Oct 2026)

In the first piloting prototype a client whose pilot slot ship was not the ship X4's player occupies had no view of
that ship. The module asks X4 for the stock external target view of the slot's ship, the same call the stock UI makes
for "target view" (menu_interactmenu.lua `buttonExternal`, menu_map.lua F3).

The X4 path, read statically:

| Function | 9.00 RVA | Role |
|---|---|---|
| SetPlayerCameraTargetView(UniverseID, force) | 0x1b9230 | the export the UI calls; Find 0xced70, then the worker |
| IsPlayerCameraTargetViewPossible | 0x1b3750 | the same worker with check_only=1; returns at 0x9fac24 before any change |
| target view worker (target, force, check_only) | 0x9faad0 | does the switch |
| GetExternalTargetViewComponent | 0xafd280 | reads the player camera (universe +0x3d0), its target +0x770, then +8 |

## The view switch is not presentation-only

By static reading the worker also posts the player event `event_player_activated_external_target_view` (its only MD
listener is in scenario_tutorials.xml), calls the player and GameClient view hooks, inserts into the zone's recent
trees (0x8419b0, pruned by Zone::Move), requests the external camera input contexts 0xd and 0xe, and draws from the
thread's random stream (0x97f5b0).

So the wrapper keeps the calling thread's random word (thread record +0x318) as it was before the call: the draws
land on a discarded copy, as in the render split. It counts AutoIDMap insertions (the map at global 0x6cf1500, its
counter +0x38) during the call, so `ids=0` and `steps=N` in the status show what the switch did on this client. The
IDs the call makes are this client's alone (`rid_scope`). The event, the view hooks and the zone-tree insert are not
undone; they were reported as unverified in docs/LOCKSTEP-SANDBOX.txt.

Rate: one attempt at most every 60 ticks and 64 attempts in all; a held view costs one getter call per tick. Never
called for the occupied ship: its cockpit view is already right.

## Replaced by pilot_present

`native_gate_pilot_present` (client k presents slot k: camera, HUD, UI) replaced this follow camera. The session
defaults list `native_gate_pilot_camera_follow` as excluded, and the option checks refuse it together with
`native_gate_pilot_present` or `native_gate_camera_anchor`.

## Removed (8 Dec 2026)

The module, its Lua methods, switches, tests and tools were removed with the cut of code no game reaches (group 1
of the 8 Dec cut proposal, accepted by the owner). Its stop reason number, if it had one, stays reserved. The code
is in the history before that commit.
