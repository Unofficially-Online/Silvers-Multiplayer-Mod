# Engine event: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/scripts/engine_event.h`. Newest last.

## 2026-12-06: why
A fighter that player 2 had flown crossed a gate under its NPC pilot and crawled on at 153 m/s with its travel drive
on and 300 km to go. It had no pending UpdateEngineParametersEvent; with that one event put back into the save it
flew at 1.4 to 1.8 km/s.

## What X4 does (pinned 9.00)
A ship far from every player takes its engines' parameters (the travel drive's factor among them) only from that
event: the controller's listener refreshes them and posts the next event 8 to 10 s on, a chain that stays broken
once broken (near a player the controller's upkeep refreshes too). The chain starts where a controller binds to a
ship and ends where one lets go (ClearOwner removes the event).

At a take or a release of the controls the ship already has a controller: the new one is built from it (the
transfer constructor takes over the ship, the pathing agent and the listening, and clears the old one's "owns the
agent" flag +0x58; nothing is posted). The ship's set-controller then tells the OLD controller it has no owner:
ClearOwner sees by +0x58 that the pathing agent is no longer its own and leaves it, but removes the event, which is
the new controller's. The new one is told its owner, which it already has: no bind, no post. So X4 itself loses the
chain at every stand-up in space and every seat taken from an AI, for player 1 too. Plain X4 mends it whenever a map
shows the ship (posting one due now); in a session that is blocked, because it happens on one client only
(ui_lazy.h, the target "map"), so a lost chain stayed lost until the ship docked.

## The fix
- Keep: ClearOwner's removal call goes through a stub (it passes the controller) to `eev_clear`: a controller that
  handed its agent on removes nothing. Every other ClearOwner works as before.
- Repair: 30 ticks into the window and every 9000 ticks (5 minutes) from there, on every client (a joiner too), each
  ship with a pathing agent whose controller (class 0x2e, owner = the ship) is bound and that has no such event
  pending gets one, due one second on. That is X4's own rule: in a save of 6 Dec all 9,691 other ships with such a
  controller had one. The map's mending was every ship's, so is this, whatever lost the event. A joiner takes over
  the session's events (join_world.h) and checks at the same ticks. Nothing is written for a ship that has its event.
Pins: ClearOwner, the transfer constructor, the removal and the post. The site is checked every gate tick with the
other sites.
