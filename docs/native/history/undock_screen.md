# Undock screen: history

What was found, and why the code is the way it is. The module:
`src/native/engine/presentation/ui/undock_screen.h`. Newest last.

## 2026-11-21: one player's undock closed the other's dock menu
In action parity tests (both players docked at one station, their dock menus read every 10 ticks), either player's
undock closed the OTHER player's dock menu while that player stayed docked (player 1 undocked at tick 3848, player 2's
menu closed at 3856; swapped, player 2 at 4684, player 1's at 4688). After its own undock, player 2 never got the
HUD's top-level menu back.

What X4 does (9.00, read from the code). Two Lua events of the UI, both raised by `UI::LuaEventSink_Raise`
(events, name):
- `playerUndock`: UndockPlayerShip's core raises it after it started `move.undock` on the ship. The UI replay replays
  that core on every client (slots 2..N inside the slot's scope), and the undock key's record runs it there too, so
  `menu_docked.lua`'s close and the menu helper's "undocking" ran on every screen.
- `playerUndocked`: the end of an undock raises it only for the ship `GetPlayerOccupiedShip` calls the player's:
  outside a slot's scope that is X4's own player, slot 1. `menu_toplevel.lua` opens the top-level menu on it and the
  helper's "undocking" ends. So slot 1's undock showed on every screen, and a slot 2..N's on none.
Both are UI: their handlers open and close this client's menus.

The change: the raise's entry is ours (its first instruction moved to a trampoline on the slots' near page, as the
animation listeners do). A call from one of the two sites (known by its return address) is the undock of the slot
whose scope is open (none: slot 1) and goes through on that slot's client only; on any other client it is held and
counted. Every other event is X4's. The simulation is untouched: `move.undock`, the undock's end and all their other
calls run on every client as before. A slot 2..N has no `playerUndocked` of X4's: the UI replay core raises it on that
slot's own client, in its presentation scope, at the tick its ship is out of the dock. The call sites themselves are
not re-pointed: one site's five bytes lie across a 16-byte block, which the gate's atomic patch does not write.

## 2026-12-06: getting up and sitting down
X4's stand-up of its own player (simulation: slot 1's runs on every client) does two things to the UI of whatever
process it runs in; its sit-down and its teleport do the second:
- `playerGetUp`, raised by the stand-up: `menu_docked.lua` closes an open dock menu on it. Player 1 getting up closed
  every other player's. It is a third site of the same raise, with the same rule. A slot 2..N's stand-up does not run
  X4's; its own client closes its menu (the UI replay core's getup watch).
- The game plan: the UI controller's second vtable, entries 1..3 (the player sits, is on foot, stands up). Each sends
  the UI "gameplanchange", and `menu_toplevel.lua` closes the HUD's top-level menu at "firstperson". On another player's
  client the pilot presentation puts the plan back in the same tick, but that menu stayed shut: player 1 got up, client
  2's top-level menu closed in that step while its player stayed seated. A slot 2..N's suit and seat changes run them
  too, in that slot's scope, on every client. The three entries are ours while armed: a call for the slot whose scope
  is open (none: slot 1) runs on that slot's client only. A client of slot 2..N that is not presenting its slot keeps
  X4's (nothing would put its plan right otherwise); the presentation's own calls go to X4's functions directly.

Fail closed: the raise's first bytes, the three sites' chunks (each with its `lea` of the event's name), and the three
handlers are pinned; the names and the vtable entries are read; everything is restored on stop.

## 2026-12-02: both X4 builds
The call targets and the pins of the copies are checked in the running build.
