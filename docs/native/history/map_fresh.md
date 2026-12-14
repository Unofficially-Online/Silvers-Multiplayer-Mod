# Map fresh: history

What was found, and why the code is the way it is. The module:
`src/native/engine/presentation/ui/map_fresh.h`. Newest last.

## 6 Dec: the map showed a ship where it was not

map_specs refuses the refreshes a client's map and radar ask X4 for, because the simulation reads what they publish.
Alone that left the map wrong: away from the players X4 publishes an object's pose when it is attached to a zone and
not again before the next zone. The zone's every-step specification (kind 3, at 0x844063 in U::Zone vfunc 701) exists
only at a visible attention, and a connect's kind 7 is a one-shot. So a ship that came through a gate stayed drawn at
the gate. Found in a hand test on 6 Dec.

## What the map asks for (X4 9.00, static reading)

One request per sector it draws with something to show (U::UniverseMapBehavior vfunc 144, 0xdc3a00, at 0xdc8d5d) and
per highway (0xdc8dd0, at 0xdc99da): kind 8, flags 9 (the cached parent and the pose), truncation class 0x49 (the
objects of the zones, nothing below an object), interval -1, which BuildCache takes off after two builds (it adds 0.5
a build: both banks). 0xdcaa90's two requests are for a docked ship: its docking bay (class 0x28) and the children two
above it. They stay refused: docking attaches the ship, which publishes it.

## The fix

A refused request for a sector or a highway is noted with its tick (map_specs' mspec_note, client-local). The probe
sends the places asked for in the last second as input (tools/dev/native_gate_map_fresh_core.lua, section 'mapview').
On every client the same tick's apply calls X4's AddCacheSpecification with the map's own arguments for every
player's places (mfresh_add, through map_specs' trampoline). So the published poses there are fresh, and the same,
everywhere. A place travels by its runtime ID, the same on every client, as the UI replay's references do. A place
without a portable identity (made on this client alone) is not sent, and every client takes an ID only for a sector
or a highway.

## The diagnostic rows

native_gate_map_fresh_rows = N writes MAP_FRESH_ROW on every client at the same ticks: for each of those places, how
far the published pose of every object there that moves (one with a controller at `+0x200`) is from the simulated one
(GetWorldTransform 0x3dde10 against GetTransformRelativeTo 0x3db8a0), sector relative. 'moved' counts objects that left
the place in the simulation but not in the cache. 0x3db8a0 may refresh a ship's navigation controller, so the rows
run on every client alike, never on one.
