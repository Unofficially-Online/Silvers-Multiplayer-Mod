# Draw watch: history

Why the draw watch was made, how its breakpoint mechanism was made safe, and what it found. The module:
`src/native/engine/diagnostics/watches/draw_watch.h`. Newest last.

## Ship mode (29 Oct 2026)

In long test runs the player's own ship scope took one draw on one client only, at ticks that varied between runs
(669 and 786, then 777 and 1106). Sound starts (slot 1143) were already excluded. The static candidates reached from
that scope were PlayerController::vfunc33's manual-flight branch (`0xd98244`, `0xd9a410`, XSfx `0x14e94f0`,
`0x14eed60`, then Random::FloatState on the thread word) and Ship::Move through `0x7dc650` to SpawnEffect `0xd73e00`
(FloatState, U32, an inlined PCG). Inlined draws have no call to hook, so the store itself is watched: while a watched
ship's scope is open on the MoveWorker, debug register 0 holds an 8-byte write breakpoint on the thread's word
(TLS `+0x318`). Rows carry six callers, since the player's sound path is six frames deep.

Found (29 Oct): the per-client draw was U::Player vfunc 674, the player entity's Move. Its fleet rebuild check runs once
the game time reaches `Player+0x8a538` and re-arms it as time + 60 + FloatState(word, 10). The first deadline comes from
the Player constructor, an unkeyed draw while loading, and the save import does not restore it, so the check ran at
tick 707 on one client and 1135 on the other. Fixed by the player timer (players/player_timer.h,
`native_gate_player_timer`, now a session default): the deadline is re-based at the first admitted call.

## Making the mechanism safe (29 Oct 2026)

- A thread cannot load its own debug registers directly, so a raised exception lets this module's first vectored handler
  load Dr0 and Dr7 into the thread context, and clear them again before the scope restores the caller's word.
- An early attempt crashed with an unhandled single-step exception while loading. Since then the watch is inert until
  the first admitted frame, and a single-step on the thread that held the breakpoint, or one showing breakpoint 0 in
  this module's pattern, outside an open scope is a stray: cleared and counted.
- A later run counted about 23 strays a tick on both clients. Under load the test gate showed strays with Dr6 B3, a
  breakpoint 3 this module never set: the load and clear had kept Dr1-Dr3 and Dr7 bits from the exception's context.
  Every load now writes Dr0-Dr3, Dr6 and Dr7 whole, only a breakpoint 0 hit is a store, and contexts that arrive with
  foreign debug state are counted (`foreign_dr=`) with the first one kept. With the fix: no strays, rows equal on both
  clients.
- The first admitted scope proves the mechanism on a local word (exactly one store caught, none after the clear), else
  the gate stops (141).
- Strays are classified in the status by Dr6: our breakpoint hit (`stray_b0=`), breakpoints 1-3 (`stray_b123=`), a
  trap-flag single step (`stray_bs=`), or no status bit at all (`stray_none=`: Windows reports Dr6 = 0 for a thread
  without debug state). Also counted: Dr7 held our pattern, not the thread that held it, in an admitted frame. The
  first 16 strays and every 1024th after them keep a `DRAW_WATCH_STRAY` row with the caller chain.

Effect on the simulation: none on data or floating-point state (MXCSR, the x87 control word and the upper ymm halves
come back unchanged), but not on timing. Each watched store and each scope's set and clear is a kernel exception round
trip on the MoveWorker, and the handler runs on that thread's stack. One run with the watch and the player timer had one
client compute other values for a physics body's inverse inertia of two fixtures before tick 2, while runs with only
one of the two passed. Diagnostic runs only.

## Frame mode (30 Oct 2026)

With the frame's own word seeded per admitted frame (`native_gate_seed_rng`), the word the probe read still differed
between clients on 5 and 46 of 1800 ticks, always by one draw or a few, often on the other client a tick later. The
frame mode opens where the path release writes the frame's seed and closes when the probe's update starts. A store is
a row only if it is a draw at frame level: the word before it was the frame's and its value is one PCG step further.

Found: over 3,600 ticks all 7,244 frame-level draws were identical on both clients (docs/LAUNCHER.md, the soak profile).
seed_rng became a session default.

## Removed (8 Dec 2026)

The module, its Lua methods, switches, tests and tools were removed with the cut of code no game reaches (group 1
of the 8 Dec cut proposal, accepted by the owner). Its stop reason number, if it had one, stays reserved. The code
is in the history before that commit.
