# Faction present: history

What was found, and why the code is the way it is. The module: `players/factions/faction_present.h`. Newest last.

## 19 Nov 2026: player 2's map showed player 1's property as its own

Two clients, a faction per player, each with a station of its own: player 2's map listed player 1's station and ships
under "Property Owned" and drew its own station as a foreign one. X4's menus and HUD ask for the faction named
"player" (193 places in the stock UI's Lua: `GetContainedStationsByOwner("player")`, `faction == "player"`, ...) and
for "is this the player's" (g_PlayerFaction), and both are player 1's faction on every client. The presentation scope
gives client k slot k's ship and player; this module gives it slot k's faction.

## X4's faction table (9.00)

X4 keeps its factions in one tree, ordered by the FNV hash of the faction's id. The faction object lies inside its node
and carries the hash and the id text itself:

| What | Layout |
|---|---|
| table | pointer at image + 0x6cf15f8; the tree's anchor at table + 0x10 (a node's first three words: its own address as the root's parent, the root at +8); the leftmost node at anchor + 0x20 |
| node | +0 parent, +8 left, +0x10 right, +0x18 colour, +0x20 key (the hash), +0x30 the faction |
| faction | +0 vtable, +8 the hash again, +0x10 the id (a string of 0x20 bytes; both ids here are short, held inside it) |

The lookup is inlined wherever a faction is named: GetNumAllFactionShips (0x198910) from 0x198977 on; the id is read at
+0x10 in 0xafe073. The hash (0x19894b): 0x811c9dc5 in a 64-bit word, times 0x1000193, xor the sign-extended byte. Read
from a running client: 148 factions, each key equal to the hash inside its faction ("player" 71c3ba713fbe3c2a,
"x4lan_player2" 9a39ab21d5e005a0).

## The exchange

For the length of a presentation scope of a slot whose faction is not the player faction, the two factions change
places: the two nodes exchange their place in the tree and their keys, the two factions their hash and id, and
g_PlayerFaction names the slot's. Inside the scope "player" finds the slot's faction, the slot's faction says its id is
"player", and player 1's faction is the one named x4lan_player<k>. At the scope's exit the same exchange again puts
every byte back, before any simulation code runs. The probe's own frame runs outside the scope (the presentation
pause), so every replayed call and every gate module sees the canonical names, the same on every client.

A world-changing call a menu makes inside the scope is captured, not run. Where it names its own faction it says
"player", which the families already send as the slot's own (ReserveBuildPlot, the faction family's tokens). Not
covered: a captured call that names player 1's faction by id from client k (a trade rule that lists it) would carry
the exchanged id.

Refused (nothing changes, counted): no faction for the slot, the player faction not named "player", a node the tree
does not find under its key. `changed` counts a scope at whose exit g_PlayerFaction was not the slot's any more;
`broken` an exit after which the tree did not find the player faction.

Other threads: the exchange is a few pointer writes on the frame thread, inside the UI's, the render's and the pick's
part of the frame. A faction lookup by id from another thread in that moment would be unsafe; none is known (ids are
named by scripts, the UI and the loader, all on the frame thread).

## Shared knowledge: "known to"

The map stays the session's one map. X4 keeps "known to" per faction: an object or a space holds the set of factions
that know it, and "is it known to the player" asks that set for g_PlayerFaction (IsKnownToPlayer 0x1b3290 -> virtual
+0x1798 -> 0x4b73b0(set, faction): a flag for all at +0x72, the owner, else a small list of factions). Only X4's player
faction ever discovers anything, so with the exchange alone player 2's map named every sector "Unknown Sector" and
every station but its own "Unknown Station".

0x4b73b0 has eleven callers: the three virtual "known to" functions (objects 0x6d3d50, spaces 0x7ed7c0, 0x554f00) and
eight direct ones, among them a space's name (Space::GetSpokenName 0x7edc60: the name, or "Unknown Sector"). With the
three virtual ones alone the sectors stayed unknown. So the entry of 0x4b73b0 goes through here: its first two
instructions on a trampoline (the short `jne` as a near one to 0x4b7411, its `mov al,1; ret`), X4's own code does the
test. Inside the scope a question about the slot's own faction is also asked about the simulation's player faction:
known when either knows it. The slot's own things are its own; the rest is what the session has discovered.

## Own property's information

"Is this piece of information unlocked for the player" (the export IsInfoUnlockedForPlayer and eleven more callers ->
0x643ef0(manager, kind, component)) compares the kind's threshold with the object's revealed share. A station keeps
that share as one number (+0xd68, virtual +0x1940 with -1), which X4 sets to 100 for the player faction's own. A station
of x4lan_player<k> has 0 there: its owner's own "Logical Station Overview" showed "???" in every node, and so it
showed on player 1's client. The entry of 0x643ef0 goes through here: an object whose owner is a player's own faction
(x4lan_player<k> by its id, or the slot's own while the exchange holds its id) is unlocked, for every kind, on every
client and in every part of the frame alike. The answer does not depend on whose client asks, so a script gets the
same everywhere. Players see each other's stations in full, as they do in coop.

## Builds of a player's own faction

X4's build processing asks what "the player" may build: the blueprints of X4's one player, for X4's player faction.
Any other faction is an NPC faction, which builds what its ware lists hold. In a test on 19 Nov player 2's "Confirm
module changes" ran on both clients, X4 made a valid build task, and the station had no planned module at the next
reading: the processor dropped the plan of a faction that is no player's.

The simulation's own call of "bring this container's builds up to a time" (0x4280e0, the entry the UI lazy module
already holds), for a container whose owner is slot k's own faction, runs with that faction as g_PlayerFaction and slot
k's library in X4's player (the research module's exchange). Both go back when it returns. The same on every client:
it depends on the container's owner alone.

## A player's own faction has people

X4 picks the character of a new person (a station's or a build storage's manager, a ship's crew, a hired hand) from
the definitions in libraries/characters.xml whose category lists the person's faction. The stock lists name
`faction.player` and never a faction of this session. That was the root cause of the dropped plan above (19 Nov, both
clients): at player 2's plot X4 logged "Failed to create 'manager' of 'buildstorage_gen_base_01_macro' as no character
definition was found with tags 'manager' or 'officer'", so the build storage had no manager, nothing ran its script
build.buildstorage, and the build task nobody processed was dropped.

The lookup 0x98c5c0(definitions, tags, ?, factions, flag, ?) (six callers: the control entity's creation 0x44e760
twice, MD's people, the crew generators) takes the faction list as a small vector (inline capacity 2: +0x10 capacity,
+0x18 size, the same layout as the "known to" set). Its entry goes through here: a list of one faction that is a
player's own (x4lan_player<k>, or the slot's own while the exchange holds its id) is asked as the simulation's player
faction, so a player's faction draws from exactly the player faction's people (the DLCs' too). The answer depends on
the faction alone, on every client and every thread.

## 1 Dec 2026: a player's own faction discovers where its player goes

In a manual test with own companies, player 2 went through a jump gate into a sector nobody had seen. Its HUD and map
said "Unknown Sector", the map had no own-ship icon there, and the autopilot did not take that sector as its start.

X4: a zone a player-owned object enters is made known to the player faction (Zone slot 129 0x83a4b0; Sector slot 129
0x785040 the same for a sector; 0x6df090 the object, its zone, sector and cluster at an owner or player ship change),
each asking 0x6defa0 "owned by g_PlayerFaction" and calling Object slot 758 SetKnown(g_PlayerFaction). In coop every
player's ship is the player faction's and that is enough (measured: players 2 and 3 flown by hand into the sector,
known at once, Zone and Sector slot 129 each set it). In a factions session player k's ship is x4lan_player<k>'s:
nothing became known to anybody, and the "known to either" rule had nothing to find.

Here, after X4's recompute of a view point's ship at each re-parent (view points, the same on every client), a ship
owned by a player's own faction other than X4's player faction has its zone, sector and cluster made known to that
faction by X4's own SetKnown (slot 758, as 0x6df090 does). That faction knows what X4's player faction would. Not
covered: a pool faction's NPC ships (their scripts' set_known names the player faction), the gates X4 reveals near X4's
own player only (Gate slot 703).
