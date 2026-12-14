# Gravidar turn: history

What was found, and why the code is the way it is. The module:
`src/native/engine/determinism/scripts/radar/gravidar_turn.h`. Newest last.

## 2026-12-06: why a slower turn

X4's radar pass (Gravidar::Run) scans the player's sector and max(1, count/10) of the other sectors in turn, so each
of those every tenth pass. They are most of its work: stack samples of a busy save showed 14 of the radar thread's
18 ms a step there, and the step waits for that thread. With this turn the pass takes count/20 (or count/40). A
radar unit in such a sector, due again 0.5 s plus a draw after its last scan, is served by its sector's next scan,
up to 20 passes away instead of 10. The players' sectors are scanned in every pass (player 1's by X4, the others'
by gravidar_players), so what the players see around them is not touched.

## The one byte

The turn is the shift of X4's division: `shr rsi,3` (bytes 48 c1 ee 03) takes the high half of a product >> 3 for
count/10; >> 4 gives count/20 and >> 5 count/40. The MoveWorker writes it in `ai_sched_frame` when the worker has just
been seen idle, before the publish that kicks its pass, and ai_schedule's model of the radar cursor takes the same
divisor from that pass on. A hot joiner gets its saver's cursor with the package and the divisor with the session.
Run is pinned; the byte is checked at every gate tick together with gravidar_players' sites. Other modules'
fingerprints over Run read X4's original byte through the gate's copy helpers.

## 2026-12-06: excluded

Together with native_gate_gravidar_scanned the slower turn split a battle between clients, so it is excluded from the
session defaults. native_gate_gravidar_turn_test = N runs this turn for N ticks, then X4's for N, to measure the
saving within one run.
