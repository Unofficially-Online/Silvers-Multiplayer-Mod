# Map watch: history

Why the map watch was made, what X4's map does, and what the row holds. The module:
`src/native/engine/diagnostics/watches/map_watch.h`. Newest last.

## The map slew report (3 Dec 2026)

In a two-PC game player 1 (the host) found its map seemed to slew after player 2's sharp turns. The watch was made to
say which of the map's inputs moved in a step where only player 2 turned.

## What X4's map does (9.00 and the hotfix: the same code)

- The map is a `U::HoloMap` that AddHoloMap (`0x22c270`) hangs in the player's room. Its camera's controller is a
  `U::HoloMapCameraMovementController` (vtable `0x2c3fba0`, slot 49 `0xda25a0`), anchored on the holomap
  (controller `+0x90`).
- The camera is built from the holomap's centre `+0x320`, its rotation rows `+0x360`, `+0x370`, `+0x380` and its
  distance `+0x3dc`.
- The holomap's Move (slot 674 `0xe18f30`, slot 3) eases them toward their targets (`0xe1e230`): the centre's target
  `+0x330` comes from the focus `+0x2e0` through the behaviour's slot 18, the rotation's `+0x390`, `+0x3a0`, `+0x3b0`
  from the map's own input, the distance's from `+0x3e0`. A focused ship that moves is followed, with that easing.
- The rotation target is set by `0xe1d810` from the map's own input only: the ranges 0x19..0x1c, 0x26 and 0x27 at
  `0x38f4d80..0x38f4d94` (handler `0xe1c710`), the states at `0x38f4dac..0x38f4db3` (handler `0xe1c280`), and the mouse.
  The hotfix keeps these globals in another order, so each is read by its own RVA.
- The universe map never turns with its focus (UniverseMapBehavior slot 23 answers no; the HUD radar's does).
  menu_map.lua focuses the player's soft target at the opening, else the player's own object; a double-click focuses
  another object.

## What the runs showed (3 Dec 2026)

Eight runs, all in sync to about 7,450 ticks, with stick turns, mouse turns, boost, the throttle wheel, travel mode, on
the pinned 9.00 build, on the hotfix and with the gate of the reported game. Player 1's map centre, rotation, distance
and drawn camera stayed unchanged in every step of player 2's turns, near and in another cluster. With player 1 in the
cockpit its drawn camera stayed unchanged in every frame. Player 2 fighting with guns on put no shake on player 1's
camera chain. Only a map focused on player 2's ship followed it, eased, which is X4's own focus behaviour. The slew was
not reproduced.

The drawn-bank counters (`r10=`, `p10=`) were added for this: sampled in slot 10 with every display swap in place, how
often the map camera's and the player camera's banks changed between drawn frames, and whether a display layer or the
radar wrote the map camera's bank in that frame.

## The head (7 Dec 2026)

The report came back on a later build: player 2's flying moved player 1's map through the head movement option. X4
sways a seated player's head (option Head Movement Intensity, config cockpitcamerascale, `0x2f4b9c8`) with the
cockpit head link on the player camera's chain, computed from the PlayerController that link was made for. `0xd895a0`
makes one for a controller when the camera has none and X4's player sits in the ship it controls, and a
PlayerController's end drops the camera's first head link, whoever's it is (`0xd89840`). Slot 2's stand-up dropped
player 1's head on client 1, and its next seat made one there for player 2's controller, so player 1's camera swayed
with player 2's ship. Its pose reached player 1's UI camera, a walking player 1's eye and the zoom.

The fix is the head-own module (presentation/render/head_own.h, `native_gate_head_own`, a session default): a head is
made only for this client's own slot, and a controller's end drops only its own head.

The row gained the head: the option's value (`hmi=`), whose controller each head link on the camera is for (`head=`),
the first head's pose (`hp=`, as a move in micrometres and a turn in microradians from the identity), the largest pose
in a drawn frame since the last row (`hmax=`), and what the UI's camera got of a head or shake link (`ui=`, counted by
players/camera/fpc_base.h). The mapsway action test checks these, and runs with `native_gate_head_own=false` to show the
state before the fix.
