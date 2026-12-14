# Dock store: history

The module: `determinism/flight/dock_store.h` (before the move `lockstep_dock_store.h`). Newest last.

## 2026-12-06: a docked ship with player 2 aboard went into the station
In a two-player game, player 2's ship landed on a station's pad, rested there, and was 540 m away inside the station
between ticks 10520 and 10580, the same on both clients, while player 2 sat in the pilot's seat (the stand-up came
much later, in the ship already in the station's internal storage).

What X4 does (9.00, read from the code). A container clears a pad by putting the docked ship into its internal
storage (`0x4184b0`). Nine calls ask first whether it may (`0x418250`: container, ship, three flags): 0 while its
player is aboard (the player's parent chain `+0x70` reaches the ship) or stands where that pad would move it (its
FirstPersonController's `+0x390` is the pad's ID and the area at `+0x398` has flag `0x10` at `+0xe8`). Two of the
nine, in the search for a pad for a ship that wants to land (`0x416220`), then skip the ship the player flew last
(`U::Player +0x6a30`, an ID). All of it asks the universe's one player: player 1, or inside a slot's scope that
slot's. So a ship with players 2..N aboard was anybody's.

The fix, on every client alike (simulation): the nine calls go through a page of this module near the image. The
rule takes X4's answer; when that is "may", it answers 0 for a ship with any player 1..N aboard, for the pad a slot
2..N on foot stands on, and, at the two pad searches, for a ship a player flew last (that player's `+0x6a30`, or the
ship slot k's seat is in). Every other rule stays X4's: a ship its player has left can still be stored by the calls
that store player 1's too. It reads only and opens no scope. 'observe' (for tests) counts what it would refuse and
gives X4's answer.

The pins (they refuse the arming): three windows of the rule without references, the two reads of `+0x6a30`, and
the nine calls as X4 has them. Installed before the snapshot load by compare-and-swap; every gate tick checks the
sites (`why=site_lost`); the stop restores them. The status (DOCK_STORE) gives calls, X4's "may" answers, refusals by
reason (aboard, pad, last), per slot, and the first and last refusal as `reason:slot@tick`. Not covered: the Linux
gate (no twin).

## 2026-12-07: merged as a session default.
