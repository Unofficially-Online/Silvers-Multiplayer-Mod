# UI faction: history

What was found, and why the code is the way it is. The modules: `players/factions/ui_faction.h` and its Lua surface
`players/factions/ui_faction/ui_faction_lua.h`; the Lua half is `X4LAN_UI_FACTION` in tools/dev/native_gate_ui_replay_core.lua. Newest last.

## 1 Nov 2026: the faction family of the UI replay

The player faction's settings for every slot, in coop and in factions mode. It is a family of the UI replay (bit
32768 of `native_gate_ui_replay`; on by default since the session defaults turn on every family whose prerequisites
hold). It claims hooks of the UI guard and stops with the replay's stop reason, 164.

- Claims: the UI guard hooks every inventoried entry. This family claims its FFI entries by name (the faction group,
  the per-controllable rules and responses of the fleet group, the trade rules, supply overrides and module pause of
  the trade group; later the commander, wing-group and fleet-name entries and "Mark as hostile"). In a local phase the
  call becomes one record of this client's slot, the menu gets a predicted answer, and X4's function does not run
  here. Everything else (MD, AI, the probe's own frame, an apply) passes as the guard lets it. New claims go at the end
  of the table: a claim's index goes over the wire.
- Records: one claimed call is one record (claim, token, arguments by spec), sent as parts (op 0x5a, all or none)
  through the replay's queue. Every client reassembles it per slot and runs it at capture tick + delay in the probe's
  frame, in slot order and call order, through the entry (the guard passes an apply, the trampoline runs X4's).
- Arguments arrive by a spec of one letter per C argument. A struct the stock prototype takes by value arrives by
  pointer (Win64: larger than 8 bytes). The stock struct layouts (menu_playerinfo.lua, helper.lua,
  menu_station_overview.lua ffi.cdef) are checked by static asserts here and by `ffi.offsetof` in the Lua half.

## Rule IDs (9.00)

Blacklists, fight rules and trade rules live in three world managers (globals 0x6cf1850, 0x6cf1878, 0x6cf17d8). A
create takes ++counter (the manager's first dword) as the new ID, and the rule's owner is g_PlayerFaction at the call
(blacklist create 0x371370, CreateFightRule around 0x179285, trade rule create 0x807760). The same creates in the same
order give the same IDs on every client.

Manager layout (from the listers 0x371280 and 0x807670 and the lookups of RemoveBlacklist 0x1b62e0, RemoveFightRule,
RemoveTradeRule): +0 the ID counter, +0x10 the tree's header (+0x18 root, +0x30 leftmost, +0x38 count). A node: +0
parent, +8 left, +0x10 right, +0x20 the ID, +0x28 the rule. A rule: +0 its owner faction.

The capturing menu reads the ID at once (menu_playerinfo.lua: the defaults right behind the create; the edited rule
keeps it). So it gets a token (0x7f000000 | slot << 16 | sequence), and every client keeps token -> X4's ID when the
create runs. Any later record of that slot naming the token (the defaults in the same click, an update, a removal, a
controllable's rule) runs with the real ID. A token nobody created is skipped (token); one whose create answered 0 too
(depends). The same everywhere.

## Faction scope and authority

- Coop: every slot is `player`; the shared player faction's settings change for everyone.
- Factions mode: each slot's records run in its faction scope (the trade family's scope: g_PlayerFaction = the owner of
  the slot's ship for the call). So what X4 does "for the player" (the rule's owner, the faction's defaults and name)
  is x4lan_player<k>'s. A faction ID argument "player" (and "player" in a rule's faction list) becomes the slot's
  faction ID; another faction's ID is refused (not_owner).
- A rule named by ID must be the slot faction's (else not_owner; a rule that is gone: gone). A component subject
  (controllable, container, module) is checked by the Lua half: the slot faction's, no other slot's ship. "Mark as
  hostile" is the exception: its subject is another faction's object, so the Lua half lets anybody's through.

## Player entity settings

Seven settings live on the player entity (+0x8a6a8..+0x8a720: ships wait, taxi waits, global loadout level, trade
loop cargo reservation, illegal wares; logo, paint and clothing theme through the entity). The setters (0x1f0e70,
0x1b9980, 0x1dcf40, 0x1b99b0) write `[[g_Universe 0x3d198f8] + 0x230] + offset`. The canonical apply changes X4's own
player, the one the simulation reads. Coop: every slot. Factions mode: only a slot whose faction is the player faction
(slot 1); others are refused at capture and skipped at the apply (player_entity), unless the player settings per slot
module holds slot k's own values. Then slot k's record runs with X4's player holding slot k's values (its cover = slot
k's faction, for the logo), the result goes back into slot k's table, and the view shows them.

## The faction view

In factions mode, on this client's own menus only, g_PlayerFaction is this client's slot faction for the length of a
stock menu function the Lua half wraps (the player information menu, Helper's rule lists). The stock queries (the rule
lists and their defaults, the faction's name, its money) then answer the slot's own faction. Only on the UI thread in a
local phase, never during an apply or a trade scope; a pass never finds it open.

## Receipt

`UIFAC_1:<each manager's counter and size>;<each slot faction's rule counts>;<the player entity's settings>;<hash over
every record run or skipped>` joins the pilot receipt, so a rule or setting that took on one client only is a digest
mismatch at that tick. 'x' is a slot without a faction, '?' a manager that cannot be read, 'w-' no player.

## Fail closed

A claim the guard table does not hold or another family holds, a pin that differs (the managers' code, the entity
setters, the trade family's scope pins), a malformed record, references that differ, a fault in a replayed call.
