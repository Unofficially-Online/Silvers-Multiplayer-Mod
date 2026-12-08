# Build rows: history

What was found, and why the code is the way it is. The module: `src/native/engine/diagnostics/census/build_rows.h`
(native_gate_build_rows, diagnostic). The shipyard choice that parted two clients, and the three decisions the rows
watch.

## Job ships (30 Oct 2026)

A long test run parted at tick 16127 on a choice between waiting job ships: ships without a parent, waiting at a
shipyard for their job. At 16200 one client had a saved ship in a docking bay where the other had a newly created
ship. After 270 activations that agreed, pairs of ships then swapped docks at one census capture. The way there:

- `md/job_helper.xml`: find_waiting_subordinate and find_waiting_job_ship fill `$ShipsToBuild`, then shuffle_list.
  The find is one action (FindWaitingJobShipAction `0xbbef00`), over the job's vector (`[job+0x528]+0x30`) in
  insertion order; the find order fix does not see it.
- `aiscripts/build.shiptrader.xml`: add_build_to_construct_ship makes a task per ship (`0x3a92c0`), queued on the
  container (`+0xa68`, a first-in first-out list of task IDs kept by `0x3ae820`; only the player's tasks go ahead
  of others).
- The same script walks builds.queued and starts what the station's resources allow: process_build (`0x393990`).

So the list could differ, the adds could come in another order, or a start could skip other builds because a
shipyard's resources differ. One row per step tells which: `kind=find` (the script, the list as X4 built it, its
count, an order-sensitive and an order-free hash, the first IDs, and the RNG word, the shuffle's input), `kind=add`
(the task and the ship it builds), `kind=start` (the task, the processor, whether it started). IDs are portable; one
without a portable ID is its runtime ID with bit 62 set.

The three calls go through stubs and do what they did. The pins are the 32 bytes around each call with the original
displacement. A changed site loses its rows and the status says so; the gate does not stop for it.

No outcome of the investigation is recorded with the module.
