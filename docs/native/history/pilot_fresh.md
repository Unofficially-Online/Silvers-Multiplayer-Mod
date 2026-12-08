# Pilot fresh: history

The module: `players/input/pilot_fresh.h`. Newest last.

## 6 Dec: read the steering cursor again before the report

X4 reads the mouse for cursor steering early in a step (`0xd88a10`, inside the ship's update). The record is built in
slot 6 and leaves when the step is over; input_times measures both gaps. The window procedure keeps the cursor's
place up to date all the while, so where it is at the end was known and was not used.

On the main thread at the gate's tick (the step over, the MoveWorker parked, every pass joined), `0xd88a10` runs once
more as pstk_cursor runs it, and its three outputs replace the record's: in the proposal about to be sealed and in
this client's own copy (the prediction's and the echo's).

Limits, and why:
- Only cursor steering (the states `0xdd200` asks for and the mode `+0x9053`), whose outputs come from the cursor
  alone. Direct mouse steering adds up the mouse's way and clears it as it reads, so it is left as it was.
- Only a record that has a cursor already, with this client's controls active (no menu, no map) and its window in
  front.
- What the step left in the three outputs and the flight control byte is put back; no other engine byte changes, and
  `0xd88a10` draws no random number. Every client applies what the permit carries, so nothing else can tell.
- Not read again: keys (X4's slot 4 turns them into actions, menus' too), pads, the gun's aim.
