# Pilot collect: history

The module: `players/slots/pilot_collect.h`. Newest last.

## 6 Dec: deployables picked up again by players 2..N (L7)

X4 9.00 (read in the image): a deployable of the player faction (a satellite, a nav beacon, a resource probe, a laser
tower) that a ship touches goes back into that ship's hold only when the ship is X4's player's occupied ship. The test
is inside the touch handler, slot 539 of the deployable's vtable (the collision report: this, the other object, the
time, the toucher, eight more):
- NavBeacon `0x6b6600`, ResourceProbe `0x76b3e0`, Satellite `0x778580` (one body, 0x33e bytes each): this == other,
  not dying (`+0x1560`), its macro's ware (`+0x1c8`) set, its owner (`+0x1620`) the player faction; then
  `0x55b150(g_Universe+0x230, &out)`, the player's occupied ship, compared with the toucher; then the ware into the
  toucher's hold (`0x4e1120`), "collect_drop" (`0x14e8ec0`, a 2D sound), U::CollectedAmmoEvent on the toucher and on
  the universe's player (deferred posts), the deployable removed (`+0x1548`, reason 13); the tail calls
  Object::vfunc539 (the collision event and its effect).
- Ship::vfunc539 `0x7ce490` (U::Ship and its five size classes): the same branch for a ship whose macro's kind
  (`0x328f30 +0x1410`) is 6, the laser towers, after a part about the player's own ship hitting something.

The touch runs in the simulation outside every scope, where the universe's player is player 1: a ship of slot k >= 2
never took its own deployables back, and X4's sound played on every client for player 1's.

The fix: slot 539 of those vtables points at a wrapper that, when this == other and the toucher (or a parent up the
`+0x70` chain) is the ship slot k sits in (seated, not on foot, not X4's own player's ship), runs X4's handler inside
slot k's scope, where the universe's player is P_k: X4's own test asks for P_k's occupied ship, and the event goes to
P_k (delivered in its scope like every deferred event of a slot's player). For a ship, only when the touched ship is of
kind 6, as X4's branch asks: the player's-ship part before it must stay player 1's. Every client decides alike from the
slot table. Each handler's sound call goes to a wrapper that plays it only on the client of the slot whose scope is
open (slot 1 outside) when the sound words are split (local_audio).

## 6 Dec: ware containers (L6)

Collectable::vfunc539 `0x3cbba0` (U::CollectableWares' slot 539; the other collectables share it): this == other,
the toucher made its ship (`0x7ad1e0`), then X4's player's controlled ship (`0x9f9250`) asked; the take (vtable
`+0x2168`, `0x3ce170`) puts the wares into any toucher's hold, but posts U::CollectedWareEvent on the universe's player
only for that ship, U::PlayerOwnedObjectCollectedResourceEvent on the universe's player for any ship of the player
faction, and hands inventory items to the toucher's control entity (`0x44d680`: nobody for slot k's ship outside its
scope, so they were lost). The "cannot take it" notice (`+0x2178`) is for X4's player's ship only. CollectableWares'
entry now goes through the same scope, so its events, its notice and its items go to P_k. Its collect sound is
local_audio's. The ammo, power-up and shield drops stay as they were (pilot_death tells slot k's player of those).

## 6 Dec: collect_diag

X4's own tests of each touch (the flag, the owner, the occupied ship) are counted per outcome, for player 1's ship and
for a slot's ship in its scope, to see which test refuses a pick-up.
