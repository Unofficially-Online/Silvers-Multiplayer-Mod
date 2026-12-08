# Head own: history

What was found, and why the code is the way it is. The module:
`src/native/engine/presentation/render/head_own.h`. Newest last.

## 3 Dec and 7 Dec: another player's flying moved this player's map

First seen on 0.25.1 (3 Dec), confirmed on the 0.26.3 line (7 Dec) in a two-player internet game: with player 1
parked and its map open, the map moved and scaled while player 2 flew (sharp turns, boost, travel drive). X4's game
option "Head Movement Intensity" decided how much (config.xml `cockpitcamerascale`, 0..1, X4's default 0.5; the
global 0x2f4b9c8). See also docs/PLAYTEST.md, "Player 2's flying and player 1's map, through the cockpit head".

## What X4 does (9.00, pinned)

- A seated player's head sways with a U::CockpitHeadCameraMovementController (class 7, vtable 0x2bae898) on the chain
  of the player camera (Universe +0x3d0, then the camera's chain at +0x20; see pilot_walk_camera).
- Its pose (slot 49, 0x988af0) comes from the PlayerController it was made for (link +0x90): that controller's
  pathing state (slot 68: the bank at g_PathingStateBufferIndex, +0x60 and +0x70) and the travel and boost shakes it
  owns (Shaking links made with it by 0x987b20, weighted by the controller's 0x60 and 0x1c8), all scaled by the option.
- 0xd895a0(controller) makes one when the camera holds none and X4's player sits in the ship it controls (Player slot
  906 with 0), and puts it on this client's camera for that controller. It is called from a ship's take of control
  (0x4500a0 -> 0xd83550 / 0xd83ae0) and from the player's seat and camera changes (0x71a560, 0x71abd0, Player slot
  217, the load).
- A PlayerController's end (0xd84730, the call at 0xd849e3) drops the camera's FIRST class 7 link (0xd89840),
  whoever's it is. 0x9828a0(camera, link) takes a link off the chain and frees it (0x675f50).
- The head's pose reaches the UI's camera (U::Camera::UICameraBridge slots 2 and 3, which take every head and shake
  link off: since native_gate_fpc_base the eye has none, so the UI moved instead; see fpc_base), the eye of a walking
  player (Camera::GetOffset 0x97a300 applies the chain off a seat) and the zoom (0x97c140 reads the first link's pose).

## Why it went wrong in a session

In a session X4's player is slot k's P_k inside slot k's scope, and slot k's PlayerController C_k is made and ended
there (its take of control at every sit-down, its release at every stand-up, a dock, a death, the session's end), on
every client and against that client's camera (pilot_slots). So on client 1, slot 2's stand-up dropped player 1's own
head (C_1's), and slot 2's next seat made one for C_2. With player 1 off its seat (walking, docked) when slot 2 sat, the
head made was C_2's at once, and it was kept when player 1 sat down (a head was already there). From then on client
1's camera swayed with player 2's ship, as strong as the option says. Client k (2..N) the same way with every other
slot's seats.

## The fix: two hooks and a sweep

- 0xd895a0's entry: the head is made for a slot's player: the slot of the scope open on the frame thread, else the
  slot whose controller it is, else X4's own player's (slot 1: outside every scope X4's player is slot 1's on every
  client). When that slot is not this client's own, X4 makes no head on this client's camera (`skipped`); else X4's
  function runs (`made`).
- 0xd89840 at a PlayerController's end (the controller from 0xd84730's entry, pilot_slots' `pslot_ending`): that
  controller's own head link goes off if this camera holds it (`dropped`); the others stay (`kept`: the camera held a
  head, not this controller's). Called otherwise (a camera's making, 0x71a560): X4's rule, the first class 7 link
  (`plain`). The links are walked and unlinked with X4's own calls (IsOfClass slot 3, the next link slot 20,
  0x9828a0), as 0xd89840 does.
- The sweep, every gate tick outside every scope: a head on this client's camera made for another slot's controller
  (the load's, made before the hooks: on client k X4's own player's, slot 1's) goes off with 0x9828a0 (`swept`), so
  client k's camera gets its own slot's head at that slot's next take of control. A head of no known controller is
  left as it is.
- Presentation only: the camera and its chain are this client's; the simulation reads neither (the canonical
  player's base is its seat, fpc_base). It costs nothing: a head is X4's own player's, as in single player.
- Pins at the arming: 0xd895a0's first 0x40 bytes (of 0x29a: a pinned allocation site lies further in), 0xd89840 and
  0x9828a0 whole. Both hooks are checked every gate tick (lost: stop reason 263) and restored at the stop. Another
  module's pin of these functions sees X4's own bytes through `hown_pin_view` (fpc_base's `fpcb_pin_hash`).
