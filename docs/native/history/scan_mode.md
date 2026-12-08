# Scan mode: history

What was found, and why the code is the way it is. The module: `src/native/engine/presentation/ui/scan_mode.h`. Newest last.

## Why

X4's scan mode is an activity of the player (3; md/modes.xml sets it when the mode's key, input action 0x130, is
pressed). With it on, signal leaks show and open, and the ship's deep scan and a suit's module scan are offered. In a
session the key was refused for everybody (pilot_stock: the mode once followed a soft target that was each client's
own), and the activity for players 2..N (md/modes.xml listens on player.entity, which stays player 1's for MD). The
scan key on a target (input action 0x147) was refused too.

## The mode

- The key: 0x130 rides the stock record like the travel key and reaches X4's own handler (0xd86c80, its case at
  0xd86d53: stop when the activity is 3, start otherwise) at the slot's replay of the tick, slot k inside its scope, on
  every client.
- The activity: the handler ends in the two activity functions the UI replay already answers. For player 1 that is
  X4's own path (the signal to md/modes.xml); for players 2..N the adapter there sets the activity on the slot's player
  after the script's one check (the player sits in a ship; a suit is one).
- The end: md/modes.xml ends a mode when its player leaves the room it was started in or the ship is gone. Nobody does
  that for a slot's player, so each slot's replay of the tick ends the mode here when the slot walks or sits in another
  ship than the one the mode was started in.

## The deep scan

A ship scanned for its cargo and crew; police and "find the ship that carries ..." missions wait for
event_scan_finished. In the stock game the client's UI offers a scan action for the target; its key handler (0x357370)
performs it (ScanAction::Perform 0x3581f0), which calls U::Player's start 0x735000(player, target, data, force): the
can-scan test 0x734e50, the target into player +0x8a668, progress 0 into +0x8a678, the Scan Started events. The
progress is then computed in U::Player's per-frame update (0x712c27..0x712f19 of vfunc674): while the target is in
range and in the ship's forward cone it grows by half the frame's time (two seconds on target); two seconds off target
abort it (0x735330); a changed target aborts it at once; at 1.0 the finish 0x735550(player, target, level) discovers
the target and posts the Scan Finished events. That update runs once per frame for player 1 and at no agreed moments
for a slot's player, and its "changed target" test asks for the universe's player's target.

Here:
- The start: 0x147 is this client's own key again. The start it ends in is one of the UI replay's generic calls
  (StartScan, ui_replay): captured on the pressing client, run on every client at the slot's replay inside its scope,
  with no data and no force (data is read only by the block below).
- The progress: X4's block is switched off by two pinned jumps (0x712c34 je -> jmp over its abort tests, 0x712c90
  je -> jmp over its body). Each slot's replay of the tick does the step, slot 1 canonical, slot k inside its scope: the
  target still in the world (its +0xd1) and X4's can-scan test true (asked with the player's target field empty: it is
  the test for a start) -> progress += half a tick; else two seconds of grace (the player's own +0x8a680, as X4 keeps
  it), then X4's abort; at 1.0 X4's finish. The state is the player's own fields: nothing here for a join.
- X4's can-scan test also says no for the target the universe's player already scans (0x3ebaf0 compares it with that
  player's +0x8a668), so the field is emptied for the question.

Differences to the stock game, on purpose: the can-scan test (range 1.5 times the scan range, in control, target
scannable) stands for the range and cone tests of 0x75bf40, so the target need not stay ahead of the ship; changing the
target does not abort the scan; the HUD's three-colour scan state (+0x8a688) stays at its start value.

## 17 Nov: live, two clients

The mission matrix's deep scan type (X4's own scan library with a ship and the explicit scan): player 1 and player 2
each scanned a ship 300 m ahead in 60 ticks, the library heard the scan finish for each, and every row was equal on
both clients. The start went through gate.scan_start (the wrapper the UI's action ends in); the action's own key, which
needs the UI to have offered the scan, is left to a test by a person. Three things met on the way were fixed where they
belong: the receipt's and the UI replay's view of a target that is out of the world (ui_replay, uirep_target_sweep).

## Open at the time

The mode's cockpit tint, overlay effect and sounds for players 2..N (md/modes.xml's actions on player.entity); the tint
came later with mode_tint. A hot join while a slot's mode is on: the activity is the player's own field and comes with
the world; the ship it was started in is taken from the slot the first time a frame meets the mode on without one.
