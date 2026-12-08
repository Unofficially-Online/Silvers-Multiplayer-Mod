# Pilot predict: history

What was found, and why the code is the way it is. The module: `src/native/engine/players/input/pilot_predict.h`.
Newest last.

## 29 Oct: presentation prediction for the piloting prototype

Design: reports/LOCKSTEP-PREDICTION-20261029.txt. Presentation only: the module never writes X4's simulation memory,
calls X4 code, draws RNG or adds to the declared state, and only the predicting client runs it, so the lockstep
simulation is unaffected by construction.

## The model

- A slot ship's simulated pose S(T) is read from its pathing read bank after tick T's join (controller `+0x30` banks,
  index `0x38f4ee4`, 0x1a0 bytes each: `+0x00` position, `+0x10/+0x20/+0x30` the local x/y/z axes in parent (zone)
  coordinates, as the portable state encodes it).
- Body rates v(T) are the finite difference S(T-1) -> S(T) in S(T-1)'s local frame: linear m/s along local x/y/z,
  angular rad/s about local x/y/z.
- The h records that apply at T+1..T+h (wire: this client's pending ring, h = wire delay; script: the script, a
  configured h) are mapped onto the ship's own Steering limits exactly as the substitution maps them, and integrated
  h steps with a per-axis response model `dv = clamp(gain * (sign * target - v), -down, +up)` to P(T), the estimate of
  S(T+h): the ship as the simulation will have it once those records apply.
- gain, up, down and sign are fitted online from the ship's own driven ticks (rise/settle limit estimators and an
  exponential-mean gain behind plausibility gates); an axis with too few samples keeps constant velocity. Every tick
  restarts from the latest simulated state, so model error cannot accumulate.
- The displayed pose is P(T) plus a correction that absorbs the jump between the continuation of the previous display
  and P(T) and decays with time constant tau; it snaps beyond 50 m or 0.5 rad.
- Linear finite differences are noisy (about 0.5 m/s) far out, because zone positions are float32.

## Observe mode

Stores, for target tick T+h, P, two baselines (constant velocity from S(T); no prediction = S(T) itself) and the
smoothed display pose, and compares each with S(T+h) when that tick is simulated. A target tick whose zone changed is
skipped. Observe mode also checks, read only, the precondition of the present mode: the render walk's pose block of
the ship (view cache [A] at object `+0xe0 + A*0x80`, A = `*0x38f4ee0` on the MoveWorker; `+0` the cached parent,
`+0x28` the pose block, a PosRot with row 0 = translation) must hold S(T), its parent must be the ship's zone, and the
two indices must not share one block.

## Present mode

Needs the render RNG split's slot-10 wrapper. In slot 10 only, and only for this client's slot ship, the pose block [A]
holds the displayed pose instead of S(T) while the original slot 10 runs. It is put back before the wrapper returns,
also when an exception unwinds, unless X4 replaced the block meanwhile (then its value stands). The render walk
composes every object's model-view relative to the camera's cockpit through this block (`0x3de630`), so the world is
drawn as seen from the predicted ship and camera; the ship's own parts keep their relative pose. Simulation readers of
[A] (`0x3dde10`'s callers) run outside slot 10; other threads read the other index during slot 10. Not covered:
frustum culling, LOD and world-space effects use the camera table, which stays simulated. Offsets over 200 m (the
travel drive) or 0.5 rad are shown simulated. Any restore failure stops the gate with reason 101.

The pins: the render walk's cached relative transform (`0x3de630`), the camera-table reader on the same index
(`0x979ef0`), and the MoveWorker publish that swaps `0x38f4ee0` / `0x2f4b71c` after slot 3 (`0xef41e0`). The slot-10
entry itself is pinned by the render RNG split.

## Later

The own-ship display prediction for stock piloting (own_predict) shares the slot-10 call pair; the session defaults
exclude this module ("own_predict replaces it"). The dynamic step rate rescales the fitted per-step limits when it
switches.
