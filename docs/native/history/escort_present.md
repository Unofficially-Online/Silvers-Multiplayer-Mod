# Escort present: history

What was found, and why the code is the way it is. The module:
`src/native/engine/presentation/render/escort_present.h`. Newest last.

## What was required (25 Nov 2026)

A story wingman (the Terran cadet start's wingmate, X4's ProtectShip order on that player's ship) must show green, as
an ally, on its player's screen, for every player alike.

## How X4 colours a target (X4 9.00)

X4 colours a target green only when the player faction owns it.
- The HUD's target system and the target monitor ask the UI exports GetRelationStatus, GetRelationStatus3 and
  GetRelationStatus4. Their "own property" status (5) comes from 0x8c71e0: the owner is the player faction and it is
  not the player's own ship (that test is 0x3e88d0). The three exports are the only callers of 0x8c71e0 (call sites
  0xafe421, 0xb06517, 0xb068ce).
- The map's and the HUD radar's icons (U::UniverseMapBehavior, and U::RadarBehavior built on it) take their colour
  in 0xdb6770, which calls 0x3e88d0 itself at two places (0xdb6823, 0xdb6865).

The wingmate belongs to the Terran faction, so it was blue for every player, player 1 included: two runs of 24 Nov
with the stock scripts on X4's own player showed the same.

## The fix: two answers, this client only

For the ships of this client's escort set, both answers are "own property":
- the entry of 0x8c71e0 jumps to a stub on the module's own near page; the stub's trampoline holds the first
  instruction (`mov [rsp+0x20],rbx`, 5 bytes) and jumps back after it;
- the two calls of 0x3e88d0 in 0xdb6770 call a stub on that page instead, which calls 0x3e88d0 for every other object.

Nothing in the simulation asks 0x8c71e0, and 0xdb6770 only draws. The owner, relations and every other test of "the
player's own" stay X4's: no set_owner, and no script sees a change.

## The set

The set is this client's own player's escorts. The probe reads the ships that protect that player's ship (the list
the ProtectShip order keeps on the player's entity; tools/dev/native_gate_player_escort.xml, `$X4LAN_Escorts`) every
half second and hands their IDs over (gate.escort_present_set). A component is matched by its ID (component +8).
The hooks may run on another thread, so a new set first drops the count to 0 and sets the new length last.
