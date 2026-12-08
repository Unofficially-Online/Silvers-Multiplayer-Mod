# Player settings: history

What was found, and why the code is the way it is. The module:
`src/native/engine/presentation/ui/menus/player_settings.h`. Newest last.
The study: reports/LOCKSTEP-UI-FACTION-20261101.txt section 13.

## What X4 keeps on its single player (9.00)

Factions mode: every slot k whose faction (the owner of its ship, the pool faction of slot k) is not the player faction
needs its own values of eight settings X4 keeps on its single player object or reads through it. U::Player
(Universe+0x230): +0x6bb8 paint theme, +0x6bc0 the last valid one, +0x6bc8 clothing theme, +0x6bd0 the last valid one
(theme library objects; 0x70a720 / 0x70a910 set them); +0x8a6a8 global loadout level, +0x8a6ac quantity, +0x8a6b0
quality (floats), +0x8a6b4 ships wait, +0x8a6b5 taxi waits; +0x8a6d0 the illegal wares (a vector of ware pointers: 4
inline, capacity +0x20, size +0x28; push_back 0xcb8c0); +0x8a720 trade loop cargo reservation. The logo is the owner
faction's (faction data +0x280, +0x578 file, +0x598 personal): SetPlayerLogo writes the faction the player's vfunc 706
answers (+0x2c8 the cover, else +0x2c0).

Not a slot's: +0x8a6ac global loadout quantity and +0x8a6b0 quality. X4's player constructor writes the level and the
waits (0x6faffe, 0x6fb004) and never these two; the load (0x6fdb79, 0x6fdba8/0x6fdbc0) and the save (0x701757,
0x7017cc/0x7017f5) skip them; only their setters (0x1dcf93/0x1dcfc3, called by no stock Lua or script) write them. So
they hold heap bytes of each process: in a census run client 2 had a garbage value and client 1 zero, and the slot
receipt differed from tick 1. They stay X4's: not in a slot's table, never exchanged, not in the receipt or the rows.

## Where a slot's values live

In a side table here (`pss_slots`), not on the slot's own player object P_k (pilot_slots). No reader ever reads P_k's
copy (the simulation's readers resolve the owner faction, never the singleton P_k), P_k exists only while slot k is
seated and is built anew per seat, and the ware vector owns X4 heap memory. A slot's table is filled once, when its
faction is first known, from X4's player's own fields (the save's values, also while a scope holds another slot's in
them; the vector copied through X4's own push_back), the same on every client whichever slot it presents.

## Scopes

The canonical player's settings fields hold slot k's values for the length of:
- apply: the faction family's replayed entity setter of slot k (uifac_run, every client, inside slot k's faction
  scope), with the cover +0x2c8 = slot k's faction (SetPlayerLogo writes slot k's faction's logo); the result goes back
  into slot k's table;
- view: the faction view (client k's player information menu, uifac_view_enter), with the cover;
- present: the presentation scope (pilot_present, client k's whole UI, every frame), no cover.
Every byte is back at the scope's end. A UI scope that changed one is counted (refused=) and discarded. The ware vector
is always copied back after an apply, because X4 may have moved its heap block and the table owns what the field holds.

## Readers

The simulation reads the settings per owner faction through three functions, replaced or continued at their entries
(an E9 jump to a stub on a near page, CAS, pinned whole bodies):
- 0x6d83b0, paint theme of (object, faction): build processor 0x393d70, ShipGenerator InitializeShip 0xc7e820, the
  setter's repaint 0x70a720, gamestart, ventures; replaced in C.
- 0x6bf530, clothing theme of (NPC, faction): NPC vfunc 179, NPC generator 0xc76bc0, the setter's 0x70a910; the theme
  is chosen in C and X4's body continues (0x6bf5ad, the default at 0x6bf59d).
- 0x8fa710, is ware illegal to (ware, faction, licence holder): every legality check (scans, trade filters, MD/AI ware
  lists, Lua IsWareIllegalTo, WareFilterByLegality); replaced in C.
Each resolves the faction: slot k's (k >= 2, its table in use) answers slot k's value (the live field while slot k's
scope is open); the player faction while a scope is open answers X4's player's saved value; everything else exactly as
X4 does. The same world gives the same answer on every client.

Not readers of slot k's ships (from the scripts): ships/taxi wait (move.undock, order.wait.signal, orders.base) and
the global loadout level (interrupt.restock, player.loadoutlevel) are read only for `isplayerowned` ships through the
`player` keyword (Scripts::EvaluateKeywordProperty 0xcd5910 -> 0x1548b0..0x1548f0); the trade loop cargo reservation
(+0x8a720, the per-ship overrides +0x8a730) only by GetShipTradeLoopCargoReservationSetting (the map's menus). Those
are stored, replayed and shown per slot.

## Menus

In the view and the presentation scope the stock getters read slot k's fields (GetPlayerPaintTheme,
GetPlayerClothingTheme, ShouldPlayer*WaitForPlayer, GetPlayerGlobalLoadoutLevel,
GetPlayerGlobalTradeLoopCargoReservationSetting, GetWareData "playerillegal"; in the view GetCurrentPlayerLogo through
the cover). Four getters by faction ID answer slot k's faction for "player" (an entry stub rewrites the argument:
GetDefaultResponseToSignalForFaction2, HasDefaultResponseToSignalForFaction, GetAskToSignalForFaction,
GetFactionDefaultWeaponMode). The build method: GetPlayerBuildMethod reads g_PlayerFaction (0x1d73b0), which the view
makes slot k's.

## Receipt

`;P<k>:<ships wait><taxi waits><reserve>.<level>.<wares>.<paint>.<clothing>.<logo>` per slot 2..N (float bits, FNV-1a
32 of the theme IDs and the logo file; x = not in use) joins UIFAC_1. The family's ;w (X4's player) reads X4's own
values while a scope holds a slot's.

## Unwind entries for the stubs (27 Nov)

Each stub is jumped to from its function's first byte (the caller's return address on top) and calls the gate from
the page: paint and illegal push r9..r11 and sub rsp,0x80; clothing and the faction ID arguments push rcx, rdx, r8,
r9 and sub rsp,0x28 / 0x68. A live audit (tools/dev/check_stub_unwind.py) found them missing; they are registered now.

## Fail closed

A pin that differs (the readers' bodies, the setters and getters whose fields the scopes exchange, the owner vfunc, the
Player vtable slot), an entry not as pinned at the install, a patch lost (stop 164 player_settings_hook_lost), a scope
left open at a pass or changed inside an apply (player_settings_scope*).
