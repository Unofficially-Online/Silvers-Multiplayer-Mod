# FP redirect Lua methods: history

What was found, and why the code is the way it is. Module: `src/native/engine/determinism/float/lua/fp_redirect_lua.h`
(before the move `lockstep_fp_redirect_lua.h`). Newest last.

## 2026-10-30: one set of Lua methods for both gates

The flight parameter refresh was recomputed next to native ('shadow'), on Windows and Linux alike. Its Lua methods
live in their own file so that the Windows gate (`lockstep_gate.c`, after its Lua ABI) and the Linux gate
(`linux/gate_fp_redirect.h`, after its `fr_arm`) include the same text: the probe sees the same methods, the same
argument checks and the same refusals on both.

- `fp_redirect(mode, ticks)`: the mode is 'shadow', 'writer' or 'redirect' (the old comment named only the first and
  the last; the parser has accepted 'writer' since the writer redirect came, the same day). FP_REDIRECT_ROWs are kept
  in ticks 1..ticks; 0 means the default 3, and at most 600 (the same limit as the arm's own check).
- `fp_redirect_watch(id)`: a saved ID as exactly 16 lowercase hex digits, given before `fp_redirect`.
- `fp_redirect_row(i)`: a params row with its writer fields is about 1,100 characters, so the row buffer is 2048.
  The index must be a whole number below 2^53, the largest a Lua double holds exactly.

## 2026-11-01: the solver, the drone factors and the attack capture

- The solver: `fp_redirect_solver(mode)` ('shadow' or 'redirect') after `fp_redirect`. With the step chain armed, the
  step chain's entry hook owns the solver's entry and routes the call here.
- The attack capture: `fp_attack_watch(id)` before `fp_attack(first, last)`, which arms after `fp_redirect` (its stubs live on
  the fp redirect page). `fp_attack_row(i)` gives the i-th FP_ATTACK_ROW in ring order, nil until that record is
  complete. The window's last tick must stay below 10^9.
- The drone factors: `fp_redirect_drones(mode)` takes the same words as the solver and uses its parser; a static assertion keeps
  the two mode enums equal so one parser serves both.
- The size radius: on Windows the status method answers with `fr_status_win` (the size radius fields appended): the gate
  defines `fr_status` as `fr_status_win` around this file's include, so the shared text stays as the Linux gate
  compiles it.
