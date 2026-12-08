# Own predict: history

What was found, and why the code is the way it is. The module:
`src/native/engine/presentation/render/own_predict.h`. Newest last. The study it
started from: reports/LOCKSTEP-OWN-SHIP-PREDICTION-20261101.txt.

## The idea (1 Nov)

Lockstep applies a record captured at tick c at c+d on every client (d = native_gate_pilot_delay). The simulated ship
S(t) is the latency-free ship N shifted by d: N(T) = S(T+d). This module shows a slot ship at an estimate of
S(T+h_eff) (h_eff <= h = min(d, the horizon cap)) in the frame of tick T: the own ship answers the controls at once,
other players' ships are drawn where their owners see them; the world stays at T.

Display only: nothing here writes simulation state, calls X4's code or draws RNG. Its one write into X4 is the scoped
pointer swap of a slot ship's published view-cache pose block inside VBI slot 10 (present mode), put back before slot
10 returns. The census cannot see it by construction.

## What it reads (the frame thread in slot 6, after this tick's stock capture; guarded reads only)

- pose: the ship's published view-cache pose block [A] (object +0xe0 + A * 0x80: +0 the cached parent, +0x28 the local
  PosRot, row 0 the translation; A = *0x38f4ee0 on this thread): what slot 10 draws (pilot_predict, section 3 of its
  report).
- u: the slot's processed control channels after this tick's update: input bank 0x2f4b750 yaw/pitch/roll, 0x2f4b764
  smoothed throttle, 0x2f4b788 x/y/z, flight control 0x2f4b828 (reports/LOCKSTEP-VIRTUAL-PLAYERS-RE-20261029.txt
  section 2); slot 1 from the canonical bank, slots 2..N from their stores (pilot_slots).
- inputs: the stock records (pilot_stock): the one applied at T from the staging ring, the pending ones applying at
  T+1..T+h from this client's capture ring (own slot: all of them) or from the staging ring (other slots: those that
  have arrived).

## The models, fitted online per slot from authoritative ticks only (never from a prediction)

- command: u(t) = W [u(t-1), phi(t), 1], phi = the record's cursor outputs, the held ranges and the held states folded
  from the event stream (the wheel is an impulse); multi-output recursive least squares (forgetting 0.999, trace
  bound): static maps, ramps and integrators (the throttle) are all of this form.
- response: per body axis (linear x y z, angular x y z in the previous pose's frame, as pilot_predict):
  v(t) = a v(t-1) + b.u(t) + c. A residual beyond 4 sigma that leaves over half of the step's change unexplained while
  the controls held still (a hit, a ram, an explosion) is not fitted, unless refusals get frequent (then the model is
  the wrong one). A change at 0.8x the envelope of changes (rise and fall apart) or more is the acceleration limit: not
  fitted (a saturated step fitted as linear drags the whole fit), and a predicted change is clamped to the envelope.
- A channel or axis uses its model after 30 samples and only while its one-step error stays below 0.9x the error of
  holding the last value (command) or the velocity (axis); otherwise it holds: the prediction is never knowingly worse
  than dead reckoning.

## Prediction and correction

Every tick from the newest authoritative S(T) (a model error never accumulates beyond one horizon): pending records ->
u(T+1..T+h) -> v -> pose. A missing record (another player's, not yet arrived) holds the previous one. Flight control
off: constant velocity. Display D = P(T+h_eff) with a correction offset C:
- smooth: C takes the jump between the previous display path continued to this tick and the new prediction and decays
  with tau (native_gate_own_predict_tau, default 150 ms): a misprediction (another player's late input, a hit, a ram)
  is corrected over about tau; a new own input causes no jump (the continuation runs on the newest command). The part of
  a jump within 5 cm plus 10 % of the step's motion (2 mrad plus 10 % of its rotation) is shown at once, so the steady
  update of an accelerating ship does not turn into a lag.
- snap: C beyond 20 m plus one step of the ship's own motion, or 0.35 rad, is dropped (counted).
- reset: a discontinuity clears the history and the lead (D = S, the lead grows back over 2h steps): the ship or its
  parent changed (respawn, docking, undocking, a zone or highway change), a step 50 m off the ship's own velocity
  (teleport), an unreadable pose, a dead slot; counted by cause.
- lead: h_eff moves towards its target by half a step per step: 0 above 8000 m/s (superhighways; back below 6000 m/s),
  while the full prediction's position is over 300 m off constant velocity (the model is lost) or its turn over 0.6
  rad, else h. The cockpit camera hangs under the ship and follows D, which never jumps except at a snap or a reset.

Measured (logged, never hashed): for each prediction made at T, when T+h is simulated, the position and angle error of
the model, of constant velocity, of no prediction (S(T)) and of the displayed pose (when h_eff was h); every tick the
lead |D - S(T)|; snaps and resets by cause.

## Present and swap modes

Present (the render RNG split's slot 10 wrapper, through pilot_predict's enter): in slot 10, each predicted ship's
entry [A] +0x28 points to a private 16-byte aligned copy of its pose block (w lanes and the following words kept)
holding D; the engine's pointer goes back before slot 10 returns, also on an exception (the wrapper's __finally). The
entry must still hold the sampled S(T) (or, in a render-only frame, the previous step's) under the sampled parent, else
that ship is drawn simulated (counted). A nested entry or a failed restore stops the gate (184).
Swap: the same swap with the block's own pose (nothing drawn differently). A census difference with present but not
with swap is the drawn pose reaching the simulation; one with swap is the swap itself.

Joins: render_frames' `opred_display_offset` gives the display time of the current slot 10 relative to this step, in
steps (-1..1); the displayed pose is advanced by that much at its last rates and the correction decays by it.
`opred_owns(object)` is 1 while slot 10 draws that object at a predicted pose (an interpolator leaves it alone);
`opred_display_pose(slot, offset, out)` gives a slot's displayed pose at any offset. The camera's view bank follows
the own ship's displayed pose in every slot 10 call (render_display's `rdisp_follow_enter`): without it the
characters in the own cockpit, the eye, culling and LOD stayed at the simulated camera (client 2's own pilot was drawn
from inside its head; report section 13). Not covered then: HUD brackets and lead marks (later own_predict_hud),
world-space effects; projectiles (later render_shots).

## 1 Dec: superhighways looked choppy

Reported by player 2 on 0.24. At a steady 10 km/s (21.4 km every 60 ticks) the old 50 m test reset the predictor on
every tick it could check (resets jump: 1128, 300 per 600 ticks), so every other step was drawn without motion and the
camera, which follows the drawn ship, stood still for that step's frames. Every check failing at a steady mean speed
means uneven samples (inferred: the published pose block holding the previous step's pose on alternate steps, the
rates reading 0 and 2 steps in turn; not yet seen in rows). A sample that holds the previous one while the ship moved
is continued from the previous step (once; never learnt from, never scored, counted as `stale`), and the test allows
one and a half steps of the ship's own motion besides the 50 m. The status's frame steps count frames that stood still
at speed (2-4 % of frames even in ordinary flight at 30 m/s: two slot 10 calls of one moment).

## 1 Dec: the rate model

The adaptive window draws the own ship 9 ticks ahead at a 150 ms round trip. Per axis, beside the response model: X4
steers each rate to target = G [u, 1] (flight assist: input times the axis's maximum rate, measured 0.87 rad/s yaw,
1.06 pitch, 1.25 roll, 123 m/s forward on a Terran fighter) and reaches it at an acceleration limit with a soft start
and end (about 0.05 rad/s per tick, 10-15 ticks from rest to a full turn). G is fitted on steady ticks (controls held
three ticks, the rate still), then dv = w0 dv_prev + w1 (target - v_prev) on the steps inside the envelope, a step
clamped to the envelope. The response model's first-order form with the 0.8x envelope refusal fitted only the ends of
a turn, so its prediction of a turn's start and stop was a fraction of the turn and roll none at all (at a 9-tick
delay its h-step error per axis was 2x the rate model's, roll no better than constant velocity). Each prediction is
also run with the axis models alone, the rate models alone and constant velocity; when its tick arrives the three are
scored per axis (mean square h-step displacement) and an axis is drawn by its rate model only while that scores below
the axis model and below 0.9x constant velocity.

## 3 Dec: the travel drive leads (reach and trust)

The position part of the lead may be long: 730 m at 2,200 m/s and a 10-tick delay. Until then the lead stopped above
1200 m/s and beyond 300 m of lead, so in travel drive the own ship was drawn where it was simulated and every turn
showed the whole input delay (a 0.25.1 internet game at 333 ms: the lead 0 in 66 % of the ticks; piloting felt very
laggy). Now the turn always leads; the position leads freely while no station, build storage or L/XL ship of the
camera zone's children (render_display's last step sample) lies within its class's reach plus the lead of the
simulated ship, else (or when that is not known: another zone, a partial sample) it is capped at 300 m. The cap follows
the lead while free and moves by half a step of the ship's own motion per step (at least 5 m), so it comes and goes
without a jump.

Trust: what no model of the controls foresees (a collision, the travel drive's engage and stop) makes a prediction miss
by up to its whole lead. Under the old 1,200 m/s suspension that stayed small; with the lead kept at speed one miss
near the start's stations reached 312 m and 1.5 rad (the stock-script scenario at 800 m/s: 3 snaps, the drawn turn's
jerk 4 -> 50 rms). A prediction that came due further off than OPRED_TRUST_POSITION plus 15 % of the lead stops the
lead for 2h steps (it ramps down and back as ever).

## 6 Dec: four feel rules (each a switch, default on; false draws as before)

- turns (native_gate_own_predict_turns): the per-axis scores remember about 100 predictions, so after three seconds of
  straight flight noise had chosen, and a turn began on one model and changed to another midway (a hand test of 37,800
  hand-flown steps at 35 a second: the turn was drawn at a held rate in 16 % of the status rows for yaw, 21 % pitch, 42 %
  roll). So the three turning axes are scored only by predictions that tell the models apart (their displacements
  differ by OPRED_TOLD_ANGLE, or the rate changed by OPRED_TOLD_RATE over the horizon), and autopilot flight, where the
  stick says nothing about the turn, has scores of its own for every axis (a prediction across a switch scores in
  neither).
- smooth (native_gate_own_predict_smooth): 1 % of the step's motion for the position band instead of 10 %: 10 % let the
  drawn speed jump by 10 % of the speed in one step whenever the prediction moved (a boost at 377 m/s: 35 to 40 m/s; the
  travel drive's end at 4,700: 420). A replay of 47,000 hand-flown steps with a predictor that carries this step's
  acceleration on, through the same smoothing: the largest false steps (p99) 136 -> 25 m/s and 480 -> 105, the
  position 0.2 and 2 m further off.
- zones (native_gate_own_predict_zones): a ship that flies over a zone border keeps its lead. X4 hangs it in the next
  zone, its pose is in other coordinates, and the reset drew it where it was simulated: in a hand test 32 times in 35
  minutes, 1,364 m back at 4,774 m/s and then half as fast again for 19 steps. Body rates are the same in any zone: the
  step before is made anew in the new zone from this pose and those rates (never learnt from), and what was predicted in
  the old one is not scored. Between OPRED_CARRY_MIN and the superhighways' speed; docking, undocking and all else still
  reset.
- stop (native_gate_own_predict_stop): the same sample a second time means the ship stands. In a hand test a ship placed
  67 m on and parked had its first repeat continued by 67 m and the next read as 67 m back, which made the one after it
  stale again: 81 snaps, every second step for 4.6 s, until it moved. The continued step is taken back: at rest, no
  change of the rates, nothing learnt from it. A single repeat is continued as before.

## 6 Dec: X4's own flight (own_solver joins)

For the own ship flown by hand, own_solver flies X4's own flight on a private copy and the module draws that path
instead of the models. The command model learns the turning channels from scratch, for its first minute not well (60
mrad at 10 steps), so while only the mouse steers the later steps' channels are made exactly (`opred_mouse`): X4 adds
the mouse steering, the keys and the stick and cuts the sum at 1, so with the same keys and stick a channel changes as
the mouse does. Measured with each key held for 20 steps: what each key puts on a channel at once and whole
(`opred_keys`). A channel is that sum, in the same step and without a curve, in every step of a 4,389-step test; where
it is not so (another option of X4's), the channels are left to the model. X4's own flight is not a model that can be
lost: its lead never stops in a fast turn, and the position is not held to 300 m near a station (the whole position
error there, up to 340 m at 2,200 m/s, had come and gone as a drawn speed half or one and a half times the real one).
A change of predictor is eased for OPRED_SOFT_STEPS steps.

## The HUD's offset

The display offsets slot 10 drew with during the last step (the step frame's and each render-only frame's), as their
mean, are where the HUD's projections aim (own_predict_hud). Slot 6 runs once per step, slot 10 once per frame, and the
offsets are not around 0: with native_gate_render_motion = 'interpolate' (the play default) every frame draws step N-1
advanced, so the step frame is at -1 and a render-only frame at about -0.5. Markers placed for offset 0 were then a
whole step of camera motion ahead of the step frame's picture (the first fix counted only 0..1 and read a mean of 0;
the markers still lagged). Placed for the mean they are off by half the spread at most.

## The dynamic step rate

When the step rate switches from from_hz to to_hz (main thread, before the step's FrameTick), the models' per-step
values go to the new step, f = new dt / old dt: the axis model v' = a v + b u + c becomes a^f with the same fixed point
((b, c) scaled by (1 - a^f) / (1 - a)); the rate model's step takes w0^f and 1 - (1 - w1)^f; the envelopes and the last
step's change scale by f. Rates (per second) and poses stay; the fits go on from there and forget the rest.
