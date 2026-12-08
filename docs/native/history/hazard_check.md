# Hazard check: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/scripts/hazard_check.h`. Newest last.

## 2026-11-27: why
Two clients in a sector while a hazardous region's damage wave ran desynced in bursts of 20 mismatching ticks out of
every 31. The part was the shared runtime ID word: one client was one ID ahead in the bursts, while hull and shield
values agreed. The extra ID was the instance of the MD notifications cue that reacts to the engine's signal
'entering_hazardous_region' to player.computer: it sets the cue's last-hazard time and speaks Betty's "Danger!
Hazardous region detected". It ran at different ticks on the two clients (20 ticks apart, every 31). The player
scope's RNG draws parted as well (382 against 392 after the wave): the warning click's.

## What X4 does (9.00, U::Player vtable slot 674: the Move X4 runs for every player object each frame)
- Clock: TimerBase's REAL time (0xe9f90, under its lock). Under the gate it advances by the session's fixed step, but
  from each process's own boot time (pilot_foot.h).
- Check: when real time passes Player +0x8a4e0, X4 takes the player's transform in its space and queries the
  hazardous regions within the warning distance (parameters.xml hazardwarning, 1000 m): any region the engine counts
  as hazardous, the wave's damage field and the base game's radiation, electrostatic and scrap fields alike. Inside
  one, it posts 'entering_hazardous_region' to the player's computer at the thread's game time, and sets the click
  interval +0x8a4f0 by strength between the sound's minimum and maximum delay (0.25 s, 2 s), else -1. The region's
  music uses a hold deadline +0x8a4f8 (compared with real time). Then the check re-arms at real + 1.0. So it runs
  once a real second (31 ticks of 1/30 s), at a phase set by the first check, which runs in the loading frames (the
  constructor's -1.0, not restored by the save import): the phase is each client's own.
- Click: when the interval is set and real time passes +0x8a4e8, the warning sound plays and the next click is due
  at real + a random fraction of the interval, a draw from the thread RNG word that the player scope keys
  (move_rng.h). So a click on one client only moves every later draw of that Move (the fleet rebuild re-arm, the
  body's animation picks).
A slot player's check posts to its own computer, which no MD cue hears, but its click draws in its Move as X4's own
player's does.

## The fix (data only, in player_timer.h's wrapper of that Move, for every player object)
Before each call the check's deadline is -1.0 (X4's own "check now") on ticks where tick % tick_hz == 0 (once a game
second; one call per object and tick, its place in the timer's table), and real + 1.0 on every other call (real time
does not move within a frame, so the comparison fails). The click's deadline is set the same way, so a click and its
draw come only right after a check, on the same tick on every client: once a second while the player is within
warning distance (X4: every 0.25 to 2 s of real time). Both rules read only the session tick, so a hot joiner checks
and clicks on the same ticks as everybody from its first frame. On a check tick a music hold within 1e-6 of the real
time is set to the real time, so every client gets the same answer where X4 would compare two equal sums of
different bases. Calls outside an admitted tick (boot phases, before the first tick, an unreadable TLS) get the
blocking values: no check and no click before the session ticks. After a call the module counts a check (X4 re-armed
the deadline), a warning (interval set after a check) and a click. Only finite values are written, so once the gate
stops X4's own schedule goes on within a second.

Left on real time (presentation: no event, ID or simulation draw): the music hold set by the music system, the fade
of an on-foot teleport (pilot_teleport.h), the click's sound. Not handled: SETA's ramp (it reads real time and posts
its start and stop events; SETA is not supported under the gate's fixed step) and the statistic time_seta_saved.

Pins: the block from the clock call to the click's re-arm whole, the constructor's -1.0 stores, the clock. A pin or
the timer's wrapper lost at a gate tick stops the gate with reason 253 (block_changed, timer_lost). Stop reason 251
was first chosen, then moved to 253 because 251 was taken by another branch's present RNG.

## 2026-11-28 and 11-29: the warnings of players 2..N
The computer's hazard and atmosphere warnings reach players 2..N, each on its own client, and a player's warning
click sounds at that player (pilot_death.h). That module re-points two sites inside the pinned block: the six bytes
before the signal post's call become a jump to its stub, and the click's sound call a call of its wrapper. The
block's hash reads each site as X4's while it holds exactly that patch.

## 2026-12-02: both X4 builds
Addresses map to the hotfix build through the build table.
