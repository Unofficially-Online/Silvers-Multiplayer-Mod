# Player origin: history

The modules: `players/player_origin.h` (the ledger), `player_origin_native.h` (the X4 sites), `player_origin_pins.h`,
`players/lua/player_origin_lua.h`. Newest last.

## 28 Oct: the get-up provenance fixture

Built with the exclusive native GetUp request fixture (protocol 2, two players on one ship's fixture), to prove that a
get-up reaching X4's player came from GetUp and nowhere else, before any multiplayer use of the get-up path. It is an
observer, not a second player implementation: it never calls GetUp or any getter, never writes a context, never
rebinds a raw watch, and holds no ownership of X4 objects (no atomic lease).

## How X4 delivers a get-up

GetUp (`0x1aba30`) posts a GetUpEvent with `U::EventSource::PostEvent` (`0x99a3f0`) from one call at `GetUp+0xd0`
(return address `0x1abb0c`, flags 1, receiver = source = the player). The event system delivers it later through
`U::EventSource_DeliverEvent` (`0x99c470`), whose two dispatch calls return to `0x99c5b0` and `0x99c614`, into
`U::GetUpEvent::Dispatch` (vtable slot 2, `0x152870`). A delivery to another receiver is counted, not ticketed.

## Rules the ledger keeps

- The capture callback does guarded reads only. The event may already be destroyed when a call unwinds, so the
  abnormal path touches only the observer's own storage.
- X4's reference counters in the event may change after posting, so only the event's construction image is compared
  byte for byte at the post; the delivery requires only the exact event type.
- The after-sample reads the controller published now, never the old one.
- A transition edge is a separate record: it never edits or re-binds the transition receipt, and an excluded or
  nested delivery scope cannot inherit its parent's edge.
- `capture_complete` in the status row is diagnostic only: consumers validate every exported record and the native
  restore and transition receipts themselves.

## Removed (8 Dec 2026)

The module, its Lua methods, switches, tests and tools were removed with the cut of the get-up fixture and the
protocol-2 player probe (group 3 of the 8 Dec cut proposal, accepted by the owner). Its stop reason number, if it
had one, stays reserved. The code is in the history before that commit.
