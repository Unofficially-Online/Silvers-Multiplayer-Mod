# Interrupt faults: history

What was found, and why the code is the way it is. The module:
`src/native/engine/determinism/scripts/interrupt_faults.h`. Newest last.

## 2026-10-30: observers no longer end a session

A long play session stopped both clients after about 518 s of game time (stop reason 68) because the NPC action
table, which nothing drained unless native_gate_npc_lifecycle was on, reached its 16384 rows. The AI observers only
watch: a failed read, a full table or an exception passing through changes nothing in the game, so none of it may end
a session. Since then:
- a full table stops recording and counts (`*_dropped`) until the row drain empties it;
- anything else is a fault: counted per site, and the first four rows of each site name it (site, tick, actor, PC,
  depth, script), shown as INTERRUPT_FAULT_ROW and INTERRUPT_FAULTS_STOP;
- only native_gate_interrupt_rng keys draws from these samples, so only with it does a fault stop the gate (reason
  68). It then fails alike on every client, because the same read fails on every client.

The same change added native_gate_play_mode (off by default; on in the launcher's play sessions), which skips the
observer rows altogether.
