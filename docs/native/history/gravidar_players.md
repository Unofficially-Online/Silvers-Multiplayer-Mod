# Gravidar players: history

What was found, and why the code is the way it is. The module:
`src/native/engine/determinism/scripts/radar/gravidar_players.h`. Newest last.

## 2026-12-06: why every player's sector

X4's radar pass (Gravidar::Run `0x10ae0e0`) scans the player's sector in every pass and, of the other sectors (152
in the save measured), a tenth in turn (max(1, count/10), from a cursor). The player's is the entry +0x68d0 of the
worker's sector list, which the Gravidar's update `0x10b1810` takes from the one player object (universe +0x230):
player 1. A radar unit is due again 0.5 s plus a draw after its last scan and is served by its sector's next scan, so
a ship around player 1 looks around as soon as it is due, one around players 2..N only at every tenth step. Read from
a running two-player game on both clients at 35 Hz: player 1's sector was scanned every 0.029 s, every other sector
every 0.286 s; a unit's contacts (and the event_gravidar_has_scanned that wakes fight scripts) renewed every
1.03-1.06 s around player 1 and every 1.17 s elsewhere, always on that coarse clock.

## How

Each pass scans, after player 1's sector, the sector of every other latched view point (the players' ships, the same
on every client) in slot order, each sector once, by X4's own block for the player's entry; the turn of the other
sectors leaves those out as X4 leaves out player 1's, and its cursor moves as ever.
- At the kick (MoveWorker, the 'shadow' publish just made, the worker's ready lock held so the woken pass waits; the
  sector list in its portable order) X4's own +0x68d0 and the list indices of the others go into a table.
- In the pass, where it turns from the player's entry to the others (a ten-byte constant load), while an index is
  left it becomes +0x68d0 and the player's block runs again; then X4's index is put back.
- In the pass, at each sector of the turn (the test against +0x68d0), the listed indices are left out too.
- After the radar join nothing is listed, so a pass the gate did not kick finds nothing listed.
The two sites jump into stubs on a private page within 2 GB, without a call, so no frame of ours is ever on the
stack. Run is pinned; the sites are written with every other thread suspended and none inside them; their bytes are
checked at every gate tick together with gravidar_shadow's, and the gate stops when another has them.

## 2026-12-06: a measurement switch, then off by default

native_gate_gravidar_players_test = N turns it on and off every N ticks and the status splits the radar join's wait
by passes with and without extra sectors. Proven in sync, but in a busy save it cost 1.3 ms a step, so it is off
(excluded) until the other sectors cost less.

## 2026-12-06: scanned sectors (native_gate_gravidar_scanned)

gravidar_wide puts the zones of every sector in a portable order for the pass and back after it: 0.87 ms a step of
the MoveWorker in a battle, mostly cache misses over about 2,500 zones. The pass reads the zone groups only in its
sector scan, which Run calls for the player's entry (and, with the module above, the other players') and for
max(1, count/10) entries from the cursor. Both are known at the sort: the list stands in the pass's order, the pass
waits for the ready lock, and ai_schedule has just checked the cursor. The other sectors keep X4's order, which
nobody reads meanwhile. Marking too many changes nothing; a step whose cursor is not known sorts every sector (all=).
The simulation is the same, so it is a client's own choice. It became a session default later the same day.

## 2026-12-06: the radar turn

gravidar_turn's restore is called from here, so one restore ends all three.
