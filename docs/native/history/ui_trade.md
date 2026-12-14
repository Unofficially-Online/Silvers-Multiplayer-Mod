# UI trade: history

What was found, and why the code is the way it is. The module:
`src/native/engine/presentation/ui/menus/ui_trade.h`. Newest last.
The study: reports/LOCKSTEP-UI-TRADE-20261101.txt.

## Where X4 keeps the player's money (Nov 2026)

X4 keeps the player's money on the player faction, not on the player entity. GetPlayerMoney, AddPlayerMoney and
TransferPlayerMoneyTo / TransferMoneyToPlayer read g_PlayerFaction (0x38f4bd0): its account sits behind +0x280, +0x2e0
(a handle that 0x3178a0 resolves; the null account 0x38f4bd8 when there is none), the balance in cents at the
account's vtable slot 2 (+0x10). A container has its own account handle at +0x700 (+0x708 own). So coop (every slot
`player`) shares one wallet, and in factions mode the pool faction of slot k has its own account.

## The faction scope

Slot k's events run with g_PlayerFaction = the owner of slot k's ship (U::Object::GetTrueOwner, vtable slot 708).
Everything the stock function does "for the player" (whose money pays, whose ownership counts) is slot k's faction for
the length of the call, on every client at the same tick. Coop and slot 1 (`player`): nothing changes. The scope
opens only inside an apply (uirep_replaying) on the frame thread, with no slot or presentation scope open; it is
checked at its close (a call that changed g_PlayerFaction inside stops the replay), and a pass never sees it open.
The scope also switches the research view (research_owner), because the call reads and changes that faction's research.

## How events travel

- Lua-run ops (UITRADE_OP_LUA): a Lua C global the Lua core wraps (X4LAN_UI_TRADE.GLOBALS: AddTradeToShipQueue with a
  portable trade offer reference, TransferPlayerMoneyTo, TransferMoneyToPlayer, the price and stock overrides, the
  budgets, the docked trade's SignalObject, the trade menu's virtual cargo mode).
- FFI ops (UITRADE_OP_FFI, applied here through gate.ui_trade_run): an FFI export of the trade group, hooked at its
  entry with the UI guard's prefixes and pins (the generated table, looked up by name, covered by this family: the
  guard leaves them alone while it is armed). Captured in the local phases (not the probe's own frame), passed
  through everywhere else; the apply calls the trampoline. Arguments are encoded by a spec per export.
- Both run in call order in the probe's frame, slot order, after the authority check in Lua (the subject belongs to
  the slot's faction and is no other slot's ship).
- Receipt: UITRADE_1:<each slot faction's balance>, joined by the Lua half's rows (ship accounts, trade loop flags): a
  trade that took on one client only is a digest mismatch at that tick.

## Pool factions get an account of their own

Only the player faction has an account in a save. The identity plan's pool factions resolved to X4's dummy account,
from which money is created and into which it vanishes. A faction's own account is now made as X4 makes a container's
(0x3f8720: SMem::Allocate(0x28, 16), the AccountClass constructor 0x34c780(account, 0, 0, 0) takes a slot of the
account registry, +8 = its handle). Every client does it at the same tick of the probe's frame, so the registry gives
the same slot everywhere.

SMem::Allocate takes the size in rcx and the alignment as the fifth argument ([rsp+0x28] at entry; rdx, r8 and r9
unused), as 0x3f8720 calls it. A two-argument call left a stack word as the alignment and X4 panicked.

## Reading a balance must not draw

GetPlayerMoney falls back to the dummy account (0x38f4bd8) when a faction has none, and U::DummyAccount's balance
getter (0x96e0a0) draws from the thread's RNG. A read here compares the account with the dummy and the getter with
0x96e0a0 and never calls them: a status row would otherwise move the simulation's RNG on one client.

## The owner every slot ship answers

The ship's vtable slot 708 is checked to be the pinned GetTrueOwner (the vtable is relocated), so calling slot 708 on
a slot ship is the pinned function.
