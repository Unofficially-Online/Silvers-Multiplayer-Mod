# Pilot inputs, Lua surface: history

What was found, and why the code is the way it is. The module: `src/native/engine/players/input/pilot_inputs/pilot_inputs_lua.h`.
The modules behind its calls have their own histories. Newest last.

## How the file grew

It began as the Lua surface of the piloting prototype (players/input/pilot_inputs.h, off by default) and took the
gate.pilot_* calls of every pilot module that came after it, plus a few calls of other modules that were armed at
the same point of the probe (cutscene ready, crash note, the launcher's early second). Its sections follow the
modules the calls belong to; each section is meant to move beside its module as that module's Lua part, included
at this file's place in core/gate.c so the move stays text only.

## The status buffer

The pilot inputs status row carries the stock, slots, presentation, death and foot parts together and can pass 4 KiB;
its buffer is 16 KiB (nil when it does not fit).

## gate.pilot_why: every stage in one short line

A status row is not written after a stop, and a live test that stopped at tick 37 (stop 185) lost its foot module's
why that way. `gate.pilot_why` gives every piloting module's stage and why in one short line for the probe's STOP path.

## gate.crash_note arms the player-gone guard

The probe arms the crash note as soon as the gate is loaded, before gate.start names the UI thread: it is process-wide
and binds to no thread, so it does not ask accept_ui (which refuses before the start). With it goes the player-gone
guard (player_gone), once X4 is verified: after a gate start (a UI reload), or else at the start. Its refusal leaves
X4's calls and the note as they are.

## gate.arm_early: an earlier common second

A snapshot session's clients wait in the start menu for one agreed UTC second (native_gate_arm_at), budgeted before
any of them is started. When all of a PC's clients have reached their menus, the launcher writes "<early second> <arm
second>" into a file of every profile; the probe asks every frame while it waits. The answer is the early second, or 0
(no file, not this session's arm second, not earlier than it, or unreadable: a file half written reads as 0 this frame
and right the next).

## gate.pilot_foot_floor and gate.pilot_foot_place (test readings)

The floor name is the connection name of the part a walking player stands on: its FirstPersonController's floor part
`+0x398`, that part's connection `+0x170`, its name an MSVC string at `+0x10` (size `+0x20`, capacity `+0x28`,
inline up to 15). X4's transporter menu is opened for a transporter's component and this name, and
TransportPlayerToTarget starts from it. The place is the walking player's transform in a station's frame (the game's
GetTransformRelativeTo at the thread's game time), then the x and z of its forward axis there (the transform's third
row: the way it faces, for the room tests' look at a transporter's button). A walking player's figure walks after it,
so the figure's place is not the player's while it moves, and for a slot 2..N the UI's own player is not that slot's
player object.

## 3 Dec: another player's container magnet

X4's case of the player's input handler `0x71c640` for INPUT_STATE_LOOTMAGNET (`0x71c79e`) is SetLootMagnet(the
universe's player, value) (`0x735d80`), then the input feedback `0x1257a20` on this PC's screen: the ticker "Container
Magnet activated" / "deactivated" and its voice. In slot k's scope the universe's player is P_k, so the flag was always
the slot's own; the feedback was every client's: in a three-player game each player saw and heard the others' magnet
go on and off. SetLootMagnet also starts the magnet's loop sound on the player's sound source (`+0x30`) when the flag
goes on and stops it when it goes off: on another client that hum was the other player's too.

Another slot's key (slot 1: no scope, on a client of slot 2..N; slot k: its scope, on any other client) now sets only
the flag SetLootMagnet would have set on the same player (Player `+0x8a68c`, what U::Player's update `0x7113e0` tests at
`0x713248` before the pull `0x735e80`): no hum here. A hum of that player's that already plays here (none in a session:
X4's case never ran for it on this client) is stopped by SetLootMagnet itself. Then X4's input feedback runs with the
case's own arguments (the manager `[0x6cf1890]`, 0x50, 2 on / 0x14 off, 0x4d, 0.0), which input_feedback answers for
the key's player: no ticker on this client, the voice line queued on every client (simulation state) and heard on the
key's own client. This client's own key runs X4's handler as before. Pins (else X4's handler, counted plain): the
case's `movzx edx, bl; mov rcx, r8`, its calls of SetLootMagnet and of the feedback, SetLootMagnet's head (the flag's
offset).

The test reading gate.pilot_magnet() gives `K=F.S` per player: F the flag at Player `+0x8a68c`, S 1 while its loop
sound (`+0x8a690`) plays; then `notices=own/kept/plain`. Nothing is read when SetLootMagnet's head is not the known
one (another layout).

## gate.pilot_input_bank (test reading)

What X4's flight control reads at this moment, for the highway tests' controls check (was a slot's stick applied?).
In a scoped op on client k the bank is slot k's (the presentation scope copies its store over X4's), elsewhere X4's own
player's. Fields: flight control `0x2f4b828` (the stick steers only with it); the autopilot target `0x2f4b7d8` (the
autopilot steers, the stick does nothing); the digital steering states 2..5 as X4's state handler `0xd870b0` stored
them at `0x2f4b7e8..0x2f4b7eb` (in the slot's scope: the replayed record's keys); the key ramps
`0x2f4b72c..0x2f4b734`; the processed yaw, pitch and roll `0x2f4b750..0x2f4b758` (what `0xd95180` hands on); X4's
steering and throttle input locks `0x38f4dc9` / `0x38f4c31` (MD lock_flight_steering_input / lock_all_flight_input:
the state handler drops a steering state while the first is set); the scope, `pres:K` in client K's presentation
scope, `sim:K` in a slot's simulation scope, `-` outside.

## 8 Dec: the calls moved to their modules

The sections moved, as whole definitions in their order, into each module's own Lua file: the players modules'
into their folders' `lua/` (or a split module's parts folder, `pilot_slots_lua.h` and `pilot_death_lua.h` got a
section of their own), ship open's into `presentation/ui/lua/ship_open_lua.h`, cutscene ready's into
`determinism/attention/lua/cutscene_ready_lua.h`, the crash note's into `diagnostics/lua/crash_note_lua.h`.
core/gate.c includes them right after this file, in the old order, so the unit's code stayed the same (digest
identical). `pstk_unhex` went with pilot stock, and the UI replay's Lua files still find it before them. The notes
above on gate.crash_note, gate.pilot_foot_floor and gate.pilot_foot_place, and gate.pilot_input_bank describe calls
that now live in `crash_note_lua.h`, `pilot_foot_slots_lua.h` / `pilot_foot_transport_lua.h` and
`pilot_stock_lua.h`. What stays here: the pilot inputs' own calls, gate.pilot_why, and two calls whose module is
not settled: gate.arm_early (the launcher's early second) and the container magnet (proposed: a module of its own
beside the slots).
