# HUD events: history

What was found, and why the code is the way it is. The module: `src/native/engine/presentation/ui/hud_events.h`. Newest last.

## 6 Dec: the weapon panel of player 2

A player 2 bought guns at a wharf; they shot, but the flight HUD's weapon panel did not show them.

What X4 does (X4.exe 9.00, read in the image). The crosshair script (ui/core/lua/crosshair handling.lua) counts the
ship's weapons and turrets in initWeaponPanel only: at the UI's load, when its presentation is unlocked (a sit-down),
on 'weaponGroupChanged' and on 'teleportSucceeded' (the radar's script takes the latter too). Those two come from
listeners (0xb1fc10, 0xb1fa30) tied to the universe's player of the moment the UI loaded: player 1 on every client.
X4 posts the group event (0x4e54c0, 0x4e5880, 0x4e6730) on the universe's player, and only for a ship with a player at
its controls, so a slot 2..N's event never reaches its own panel.

MD's raise_lua_event does not reach it either: it queues the name without the 'named' flag (0xb3af30 ->
UI::CUIController slot 0x200 -> 0xb39a50), and the UI's frame (0xb380f0) hands such a name on as 'genericEvent', which
only the menu scripts take. Client 2's panel kept asking for player 1's guns after it.

The fix: the same slot 0x200 is called with the flag set. The UI's frame then fires the event by its own name on every
presentation's contract (0xb39970, as X4 fires 'shootinput'), in this client's presentation scope, where the scripts'
questions are answered for the slot's ship. The queue has X4's own lock. Which event and when is the UI replay core's
hud_watch (native_gate_ui_replay_core.lua). Refused on client 1 (X4's own events), off the UI thread, and when a pin or
the controller's class is not X4's.

## 6 Dec: the active mission of player 2

In a continued game, player 2's mission progress looked reset. X4's HUD looks at the mission manager's active mission
when it is set up and at two of the manager's events: the mission panel (ui/core/lua/monitors.lua) at
U::MissionInfoUpdateEvent (posted by 0x113b5a0), and the yellow mark's UI::ICom::MissionObjectiveScanner at
U::MissionObjectiveHintUpdateEvent (type 0x100, the mission at +0x18). At a load or a join that first look finds X4's
one active mission, player 1's, before a client of slot k presents slot k; slot k's own is put in the gate's table,
which posts nothing. Screenshots showed player 2's panel and mark on player 1's mission for 30 s, right from the moment
X4 posted both. A player without an active mission has no call of X4's that makes it look again:
SetActiveMission(none) over none does nothing.

The fix: the probe asks here once, at the same tick on every client (the window's start, a joiner's handover). X4's own
post of the first event, and the second one made as X4 makes it (0x113cde0), with the mission the manager shows: in
this client's presentation scope (slot k's, none or not), on client 1 as it is. Both are dispatched at once to the UI's
listeners; the thread's random word is put back. Nothing of a mission changes.
