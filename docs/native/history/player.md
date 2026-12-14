# Player probe: history

The module: `players/player.h` (Lua calls of the protocol-2 player probe). Newest last.

## Late Oct: singleton controls for the two-player fixture

Built for the two-player fixture of protocol 2, to act on X4's own player through the same native setters the input
dispatch uses, and to read what they change. It installs no hooks of its own (the observers it reports on do).

X4's throttle and trigger state is process-wide, one per PC. So the probe exposes only the existing player 1
context, fails closed when the controlled object changed (the caller names the saved ID it expects), and two calls
are never evidence of two independently owned ships.

## How the context is found

X4's own player's PlayerController comes from the game object (`0x9fc550` on `0x3d196f0`); its vtable must be
PlayerController's and its `+0x28` component's runtime ID must map to a saved ID. The input setter (`0xd8fb60`)
takes the controller, an action id and a value; the trigger handler (`0x7e8ef0`) takes an action id and pressed.

## The observers (player_observer, player_fire, player_rng)

- player_observer swaps two vtable entries for wrappers that call X4's own function exactly once: the
  PlayerController update (vtable slot 33, `0xd97e80`) and the player's shoot call (`0x7e8bc0`). It installs only
  after the first admitted UI frame, so earlier updates are not covered. It never creates a context, replaces
  input or switches player globals. The shoot call returns a native bool: only its low byte is meaningful.
- player_fire attributes shots at the existing weapon, bullet and damage wrappers. A gun is the player's when its
  parent chain reaches the observed player object. The trigger is pressed through X4's native input handler once
  per admitted tick, and released by the cleanup call before the probe ends.
- player_rng was a separate experiment: it seeds the thread RNG word around one gun call, keyed by tick, ship, gun
  and call count, and restores the caller's word after it. Bullet movement stays native.

## Removed (8 Dec 2026)

The module, its Lua methods, switches, tests and tools were removed with the cut of the get-up fixture and the
protocol-2 player probe (group 3 of the 8 Dec cut proposal, accepted by the owner). Its stop reason number, if it
had one, stays reserved. The code is in the history before that commit.
