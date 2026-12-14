# Own solver and near solver: history

The modules: `determinism/flight/own_solver.h`, `determinism/flight/own_solver/own_solver_lua.h` and `near_solver.h` (before the move
`lockstep_own_solver*.h`, `lockstep_near_solver.h`). Newest last.

## 2026-12-06: X4's own flight on a private copy (own solver)
The own-ship prediction (`own_predict.h`) guessed X4's flight with fitted models. X4's flight of a hand-flown ship is
one call (9.00): PlayerController's integration calls the motion solver (solver, acceleration, local velocity, pose,
velocity), with the solver inside the controller (`+0x3b0`, 0x18f60 bytes: JPM controllers, a 0.02 s fixed step and
what is left of the last one). The block owns no heap and points only into itself and the image (the hot join's
SOLVER and PCSV records carry it whole). Run in an emulator the call wrote nothing but the block and its arguments,
and a copy at another address gave the same bits. So a copy of the block, its pointers moved along, flies on ahead of
the simulation.

The call's 32-bit displacement goes through a stub that runs X4's call once with its own arguments. For this client's
own ship (slot 1: X4's controller; slot k: its controller inside its scope) it keeps, per step, what X4 put into the
block since the last call (a list of changed words: the wanted velocities, the limits, the clock) and the block after
the call. In step slot 6, after the predictor's step, for the pose of this step h steps after T = tick - h:
- one: the step before's block with everything X4 put in, one call: must equal X4's block word for word;
- real: T's block with everything X4 put in at T+1..tick: X4's solver is copied exactly when this is 0;
- want: T's block with the wanted velocities that really occurred, the clock computed and the rest held as at T;
- chan: the wanted velocities from the control channels that really occurred (a channel times its limit);
- pend: the same from the inputs pending at T (all known on this client then), through the predictor's command model,
  computed from the records as they were applied (the same in a game and in a replay of its journal);
- now: the predictor's models, made at T too (before smoothing);
- shown: what was drawn at T, with everything (the smoothing, the cap near large objects).
Each is the distance (m) and the angle (rad) to X4's pose. A pose or velocity X4 found changed at its next call was
changed from outside (a contact, a zone border, a placement): `foreign=`, with how much.

The first run (two clients, 150 ms, 30 Hz: 7 steps ahead, 9,200 steps): 'one' exact every time, 'real' exact but for
contacts and placements. What X4 puts in per step is little: the clock, the wanted velocities (a channel times its
limit, which the block holds too), zeros in the acceleration argument, a few factors and, for a boost or travel,
limits.

## 2026-12-06: drawn ('present')
Drawn: the path T+1..T+h from this step's block and the pending inputs. What was drawn a step before, continued, is
the path from the step before's block with the commands expected then: the two differ only by what the pending inputs
did not say (a contact), and only that is smoothed. The predictor's own models draw when the solver did not fly the
ship: the autopilot, no assist, a highway. Every private call runs on the MoveWorker between X4's own; an exception in
one turns the module off (`stage=fault`). The same day: the mouse exactly, X4's autoroll (decided before every call
from the pose the last one left), near stations (X4 flies the ship in that object's space there: the path is laid from
the drawn pose by its body rates), the stick and the turning and strafing keys exactly.

Without flight assist the integration's other branch makes no such call and the flight is plain: the velocity through
space stays but for the thrust; the turn rate goes to a channel times its limit one step later, by at most the block's
turning acceleration. Drawn from that, the last step's thrust held, each step as long as it will be (the dynamic step
rate), with no 300 m limit. Not covered: highways, the autopilot's Agent.

## 2026-12-06: the ships X4 flies, flown ahead (near solver)
A measurement of how well the ships X4 itself flies (AI ships, and the own ship under its autopilot) could be drawn
ahead of the simulation. Nothing is drawn from it, nothing of the simulation is written, nothing waits for it.

An AI ship at close range is flown by the same motion solver the own solver measures, in its Agent's block
(`[Agent+0xf80]`): the Steering step writes the wanted velocities and calls the solver, on X4's pathing workers. That
call goes through a stub that runs X4's call and copies the block after it, for the first N ships that call (a ship
that stops calling frees its place). At the end of the step our own thread flies each copy on by 10 steps with the
wanted velocities held and keeps the poses at 5, 7 and 10 steps. When those steps arrive they are compared with X4's,
beside three cheaper guesses made from the poses alone (where the ship was, at its velocity, and at its velocity and
turn rate). In the OWN_SOLVER row: `near=ships:thread us:hook us`, then per ship `id,own:speed:turn rate` and per
horizon `/was m,rad/velocity m/rates m,rad/solver m,rad`. A ship placed elsewhere, or that missed a step, starts anew.

## 2026-12-06: the own ship's place is kept
Place 0 is kept for the own ship: its Agent calls the solver only while the autopilot flies, and without a kept place
other ships took it.
