# UI bulk: history

What was found, and why the code is the way it is. The module:
`src/native/engine/presentation/ui/menus/ui_bulk.h`. Newest last.
Lua half: tools/dev/native_gate_ui_replay_core.lua (K.bulk_encode, K.bulk_decode, S.bulk_open, S.bulk_close, S.apply).

## A selection's order as one batch (14 Dec 2026)

The owner's report of 14 Dec: "assigning ships to stations happens 1 by 1 which is quite slow when a player does a bunch
of orders it should be in bulk". X4's menus call the order entry once per selected ship in one frame; an assignment is
about ten calls (the loop's reset, CreateOrder, seven SetOrderParam, EnableOrder). Each ship's order went out as a unit
of the Lua core's waiting list, a unit only when the send queue had room, the queue leaving about five calls a step.
Measured in the owner's game: 21 ships took 103 steps and 42 s, 18 ships 82 steps and 30 s.

Now the click's events are held natively and packed by the Lua core into one record: one template unit and, for each
further ship whose calls are the same but for the ship and its order's index, 16 bytes (K.bulk_encode writes a repeat
only where rebuilding it gives exactly the ship's own events). The record travels as parts (op 0x4b) and runs on every
client at one step, in the sender's order. The transfer has the shape of the station plan's long batches (ui_build.h):
part head seq/index/count, the length and FNV-64 in part 0, the stall sweep, the hot join's hold.

The port line (Dec 2026): the release's general waiting list for every per-ship order entry (K.SPREAD, S.wrap_spread)
is not on this line yet; the hold opens from the per-ship entry the port has (the interact menu's orderRemove).
