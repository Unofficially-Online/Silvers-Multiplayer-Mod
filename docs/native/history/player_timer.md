# Player timer: history

The module: `players/player_timer.h` (Linux twin: `linux/gate_player_timer.h`, same logic, its own slot, offsets,
pins and hook). Newest last.

## 29 Oct: the fleet rebuild timer

`U::Player::vfunc674` `0x7113e0` (the player entity's Move: vtable `0x2b329a8` slot 674, entry `0x2b33eb8`; called by
Positional::Move `0x748650` inside the occupied ship's keyed scope) checks the deadline Player `+0x8a538` against the
thread's game time (TLS slot 0 `+0x300`) at `0x71335b`. Once due it walks the fleet rebuild records (tree `0x6cf1870`,
`0x56f800` per record: 'reconstitute_fleet' for player-faction fleets) and re-arms it as time + 60 + FloatState(TLS
`+0x318`, 10) at `0x7133e0..0x71340b`. The first deadline comes from the Player constructor `0x6fa8e0` (time + 10 +
FloatState(word, 10) at `0x6fae62..0x6fae91`, drawn unkeyed while loading), and the save import (vfunc568) does not
restore it, so each client starts with its own.

Seen with the draw watch in a long run: the first check ran at tick 707 on client 2 and 1135 on client 1 (both 10..20
s after loading), each one FloatState draw in the ship's scope on that client only, so the ship's word parted.

The fix points the vtable entry at a wrapper (data only, no thunk; a CAS from the original) that, at the first call
per Player object on the MoveWorker in an admitted frame, sets the deadline to that frame's time + 15 s (the
constructor's 10 s plus half its jitter) before running X4's Move. The first check and its re-arm draw then come on
the same tick on every client, and the re-arm draw is keyed by the scope it runs in. The autopilot failure deadline
(`+0x8a540`, 'autopilot_epically_failed' `0x72c720`) also starts from a constructor draw, but the import restores it
(`0x6fd6be`); it is left alone and reported (autopilot_due=).

## 4 Nov: Linux twin

The Linux gate got the same timer on game time.

## 16-17 Nov: the players' Moves

Players 2..N are U::Player objects too. The wrapper became the place where their Moves run in their own slot's scope
(docked seats, walking), where the Moves X4 itself does not reach in a frame (parked slots) run after X4's own
player's, with X4's per-object driver's work (`0x748120`) run before each.

## 27 Nov and 5 Dec

The hazard check's hooks run before and after every player's Move on the UI thread. A slot's crowd agent gets its own
index right after its scope opens (the stuck NPC walk at a station without player 1). A slot's player has no portable
ID; its place in this module's table stands for it as the key of its Move's draws (the players' Moves come in slot
order).
