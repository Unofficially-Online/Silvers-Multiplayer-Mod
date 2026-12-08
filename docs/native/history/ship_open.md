# Ship open: history

What was found, and why the code is the way it is. The module:
`src/native/engine/presentation/ui/ship_open.h`. Newest last.

## How X4 muffles a sound (X4 9.00)

X4 muffles a sound between its emitter and the listener room. The listener is the sound manager's room
(`[0x6cf15b8]+0x88`): the cockpit of the player's ship. XSfx's placement (0x14f1120) asks the emitter's interface
slot 7 (0x3e89b0) for a factor. The factor is the product of every component's transmission on the way from the
emitter and from the listener up to their common ancestor: slots 790/791 of each (U::Positional 0x34fe60/0x34fe80,
which read the macro's `+0x250`/`+0x254`). Below 1 the voice takes the manager's occlusion curve and its low-pass
filter (0x14f1af0, 0x14f9450).

A ship's and a cockpit's own slots 790/791 (U::Ship 0x7dca80/0x7dcac0, U::Cockpit 0x3ca5d0/0x3ca650, the cockpit
asking its class-0x75 ancestor) answer 1 when ship slot 1147 (0x7dcb00, vtable offset 0x23d8 in the six ship vtables;
the space suit has its own) says the ship is open. It is open when its pilot post holds an entity that controls it
(GetControlEntity 0x44d680: the ship's control entities at `+0x418`, at the pilot post's index, an entity of class
0x2c whose controlled-object vector names the ship there).

## Why players 2..N heard everything muffled (2 Dec)

X4's own player sits at slot 1's post. A slot player P_k (k = 2..N) is no child of its ship (pilot_slots keeps
upward pointers only), so slot k's ship was closed. On client k every sound outside its own cockpit came through slot
k's closed hull and cockpit: muffled and quieter. A render-parity run with player 2 alone showed the battle's weapon
loops, boosts and engines low-passed at every reading on client 2 and never on client 1 at the same spot. A player's
ship heard from another client was the same.

## Why the vtable entries and not a code patch

The four calls of slot 1147 in the image are exactly those four transmission slots (0x3ca630, 0x3ca6b0, 0x7dca8c,
0x7dcacc), so the slot serves the sound alone. The module swaps the six vtable entries (a data compare-and-swap, as
ship_sound does for slot 1143): a seated slot's ship answers open, as a ship whose pilot sits at its post does; every
other ship gets X4's own answer. The same on every client. Pinned: 0x7dcb00, the four transmission slots and their
call bytes. The tick check is the player sound package's (stop 221, pilot_death's psnd_check): an entry that is no
longer ours names `open_slot_lost`.
