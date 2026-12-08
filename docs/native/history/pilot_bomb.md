# Pilot bomb: history

The module: `players/slots/pilot_bomb.h`. Newest last.

## 4-5 Dec: no player could throw a limpet bomb

No player threw a bomb from the suit's bomb launcher, X4's own player in slot 1 included, though the suit held the
launcher and its EMP bombs (pilot_death's suit kit).

What X4 does for its player (9.00, read in the image): a bomb launcher (U::BombLauncher, vtable `0x2b5fce8`) in the
active group of a ship its player pilots gets a PlayerBombLauncherShootController (vtable `0x2b7d2c8`; `0x4e62b0`
through the launcher's slot 999). The launcher's Move (slot 674, `0x849440`) first runs Weapon::Move `0x8132d0`, whose
shot asks the controller's slot 14 (`0x7e5c20`): yes when one of two global bytes is set, `0x38f072e` or `0x38f072f`,
which only X4's input handlers of the primary trigger write (`0x7eb0ee`: states 0x18 and 0x30; `0x7eb160`: the trigger
axes). The shot's target is the controller's slot 17 (`0x7eadc0`): the component of the universe's player's camera pick
(player `+0x6c60` point, `+0x6c70` vector, `+0x6c80` distance (< 0: none), `+0x6c88` component; `0x717ed0` writes it
every frame from the local camera). The throw (BombLauncher slot 998, `0x849620`) registers the new bomb with the
universe's player (its list `+0x6a40`) and aims by the same pick. After Weapon::Move the launcher's Move tests the
secondary trigger's two bytes `0x38f0730` / `0x38f0731` and, when one is set, detonates every bomb in the universe's
player's list (`0x710970`: each after a short random delay, the list emptied).

What went wrong: in a session the trigger states and axes are refused on every client (the held trigger rides the
record instead), so the four bytes stayed 0 and no launcher ever shot or detonated; and the record's trigger reached
only the leased guns (pilot_fire: exactly U::Weapon, and U::MissileLauncher for the secondary one). Letting X4's
handler write the bytes would not do either: they are one client's, every PlayerBombLauncherShootController on that
client would answer them, and the pick and the bomb list are the universe's player's (slot 1's) on every client.

The fix, on every client at the same tick, from the replayed records only: the launcher's Move (BombLauncher vtable
slot 674) finds the slot whose vehicle the launcher belongs to (the slot's resolved ship or suit). For a slot 2..N it
enters the slot's scope, where the universe's player is P_k; the player's camera pick is the slot's recorded one of
this tick (the capturing client's own pick on a tick with the primary trigger; none otherwise), and the four bytes are
the slot's triggers of this tick. X4's Move runs as for its own player; the bytes and the pick go back and the scope is
left. X4 itself decides the shot, the cooldown, the ammunition, the target, the throw, whose list the bomb goes in, and
the detonation of P_k's own bombs. A launcher of no slot (an NPC's) and a call off the frame thread run X4's Move as it
is. A slot whose scope cannot be entered runs X4's Move with the bytes 0 (counted).

Outside the live pilot window every launcher runs with the bytes 0: live with three clients, at the window's end a slot
scope entered after the slots were let go could not be left and the session stopped. No trigger rides a record there
anyway. The stop number became 258 (257 is turret_boot's).

The pick is captured on the capturing client from the camera pick of the player it presents (the slot's player, else
X4's), its component by portable ID. X4 picks from the cursor ray (`0x717ed0`, the raycast into player `+0x6be0`,
copied to `+0x6c60` in the weapon mode), so a test window without the focus picks nothing (a solo test had 66 trigger
ticks and no pick). For tests only, gate.pilot_bomb_script(1) uses the presented player's soft target as the pick (its
origin in the player's zone frame, the vector toward the player, the distance between them); no session arms it.
A pick's component is found by the hit module's lookup, so objects made in the session are found too (a scripted
target made by the fixture had no saved ID and was lost on every client).

## Details kept from the source (8 Dec)

- The secondary trigger's bytes come from X4's input handlers `0x7eb0ab` and `0x7eb160` (the stores at `0x7eb0dd`
  and `0x7eb182`); the primary trigger's stores are at `0x7eb145` (keys) and `0x7eb198` (axes).
- The bomb a slot's launcher throws is its suit launcher's ammunition from pilot_death's suit kit (psuit_ammo).
- The pick is captured in the capturing client's step slot 6 (pilot_stock's capture, only with the trigger). The
  scripted test pick takes its origin in the frame of the player's `+0x6c60` (as pilot_stock's aim sample reads it).
- Arming checks four pinned functions (the launcher's Move, the controller's slots 14 and 17, the throw) and that the
  controller vtable's slot 14 is X4's; any other image refuses the arming. Stop 258 comes when the launcher's vtable
  slot is no longer ours or a slot scope could not be left.
