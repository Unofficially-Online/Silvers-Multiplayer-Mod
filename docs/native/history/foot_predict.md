# Foot predict: history

What was found, and why the code is the way it is. The module: `players/on_foot/foot_predict.h` and its Lua surface
`players/on_foot/foot_predict/foot_predict_lua.h`. Newest last.

## 3 Dec 2026: why it exists

Asked for in a three-player game over the relay at 133 ms input delay: hide the delay of walking. On foot every input
reached the own camera `pilot_delay` ticks after its capture, plus the tick the camera's refill runs before the walking
update (U::UniverseFrameUpdate refills the view bank at 0x9fe573, then runs the FirstPersonController at 0x9fe604): a
key or a mouse turn showed d+1 ticks late (5 ticks, 167 ms at 30 Hz with d = 4). Flight has the own-ship prediction
(own_predict); this is the same idea for the walk, drawn through stage 2's walking camera (render_display: the view
bank's entries from the room up moved by G = M_2' M_2^-1 inside slot 10, put back after it).

What it reads (no engine writes, no engine calls, no pins of its own): the view bank's entry 2 at the step's sample
(the camera in the room this client's own player walks in, `rdisp_sample_camera`: slot 10 entry of the step frame),
the own slot's stock records (the applied ones in `pstk_ring`, the own pending ones in the capture ring `pstk_locals`:
every input of this client up to the tick being drawn) and `pilot_delay`. What it computes stays in this module and in
the bank entries stage 2 writes and puts back inside slot 10: nothing the simulation, the census or a digest reads.

## The walking bank (9.00)

See also pilot_foot. Folded per record as X4's handlers write it: the states
FP_MOVE_FORWARD 0x1a .. FP_JUMP 0x24 and FP_RUN_FORWARD 0x57 held; a forward press sets the run flag when the press
before is less than 0.4 s old (the session clock: 12 ticks at 30 Hz; X4's constant at 0x2cbe7c0), FP_RUN_FORWARD sets
it, the action FP_RUN 0xdc toggles it, an update that does not go forward clears it; MOUSELOOK_YAW/PITCH 7/8: the
record's last value, consumed by every update; FP_YAW/PITCH/WALK/STRAFE 0xd..0x10 held, the keys win over them
(FP_WALK: the bank's 0x38f4e68 = -value); the input context's FIRST_PERSON edge (SPACE 0xd) resets the bank (0xd7d6c0).
The update 0xd7f8d0: the look first (0xd7f0c0: the mouse added straight, the turn and look keys through a rate with an
acceleration limit, the pitch clamped), then the motion in the new heading (0xd80456: forward and strafe, run on
forward only, slow walk and crouch on both).

## The model

Fitted online from the authoritative steps, as own_predict fits the ship: the mouse gain per axis (scalar least
squares, forgetting 0.995), with the camera's lag found the same way (0, 1 or 2 ticks between a record and the first
camera that shows it; 1 as read, the default); the key/stick turn and look rate gains and their acceleration
envelopes; the walk's speeds as a log-linear least squares (forward, back, strafe; x run, x slow, x crouch, x both axes
at once) from steady samples, and the sign of each axis; the velocity's response (a gain and an acceleration envelope);
the floor's gradient from the steps walked on it (stairs, ramps; each step sets its part along that step's walk, the
rest fades; kept while standing for the next start): the vertical follows the predicted walk along it. Any other
vertical motion (a jump, a fall, a lift) is drawn only by the frame's display offset, as stage 2 draws it: the world is
drawn at N+s, so a lift's floor and the eye stay together.

Each step N: the camera at N and every record not in it yet (N-lag+1 .. N+d, the last one captured in this tick's
slot 6) replayed through the model: the path N .. N+h, h = d + lag (at most 24). Each path is checked when its last
tick comes, against holding the camera where it was; the model's position and rotation are each used once their mean
error is below 0.6 of hold's (0.8 to stay), else the observed motion of the last step, at most one step on.

The display (every frame of the step, the step frame too): the path at lead l + s (s: stage 2's offset; past the end
along its last step), plus a correction that keeps the shown camera continuous at each step and decays with 120 ms;
more than 2.5 m or 1.2 rad is a snap. The lead moves by 0.5 a step towards h while a part of the model is ready,
towards 0 when none is; at 0 with no correction left the module stands aside and stage 2's walking camera draws as
before. No prediction across a room or anchor change (a transporter, a lift between rooms), a step of more than 2 m or
1.5 rad (a placement), a missing step, or while not walking: the simulated camera, and the lead starts again from 0.
State per slot: the own slot's (`pstk_capture_slot`), slots 1..PILOT_SLOTS.

## 3-4 Dec: the guard

Live: backing out of a docked ship the player stopped against the hatch, then was carried at 7 m/s; walking into a wall
it stood still. Held walk keys that move it at less than 0.3 of their speed (a wall), or a jump in speed beyond both the
walk the keys of the last half second ask for and the speeds it had then (X4 walking the player itself: the keys idle),
hold the model's place back for 10 ticks (drawn where the simulation is, eased from where it was). The speeds seen
count too: a walk faster than the speed learned so far set it off, and the guard then kept that speed from being
learned. A check counts for readiness 10 ticks after it is due, unless a guard came in between or at most 4 ticks
before it: player 2 walking into the same wall again and again had lost its readiness for the walk.

Turn keys on foot are short presses that never settle (live 3 Dec), so their response is learned tick by tick: from a
press that began at rest (eight ticks without the key before it), the rate per unit of input at its tick; after the
release, how much of the released rate is gone.

## 6 Dec: the turn

Player 2 standing in its cockpit, with a real hand's mouse speeds: the whole view jumped back against the turn, 21 of
150 moving frames in the first seconds, by up to 0.17 rad. Two causes. The frames between two steps drew the turn on
past the last one: stage 2 by the last step's turn until the model was ready, the path past its end after that; a hand
is uneven, and where it slowed or stopped the next step took the view back. And the model was late and forgot: the
mouse's gain had to be learned from three moved steps, the fit forgot it in some 25 s without a turn, and the first
steps of the next look were stage 2's again.

Now the view's direction is drawn between two known ones, one step before the place: the path's at lead + s - 1 (while
the model is not ready, the last two steps', s - 1), so it never goes past what the hand did; that is one step later
than the newest input (28 ms at 35 Hz). The gain starts as X4's own (FPRED_MOUSE: the look step 0xd7f0c0 adds the
bank's mouse value times 0.004, the constant at 0x2cbe150, to the yaw and to the pitch, at 0xd7f349 and 0xd7f373; the
handler 0xd7d5c0 stores a record's pitch value with its sign changed), is kept through any rest, and the model's turn
counts as ready once 12 of its paths have come due after the seat's guard, the standing ones too (82 steps after the
first stand-up; it stays ready).

## 6 Dec: the mouse since the step

So that the view is not that step late. X4's window procedure adds every raw mouse move to two counters of its input
object (0x12aecff: +0x6730 x, +0x6734 y), and the next step's poll (0xdc94c, slot 4) takes them, sets them to 0 and
sends each, times the option's sensitivity (the map at +0x6380), as that step's mouse look: between two steps the
counters are what the next step's record will hold. Read only, every frame: with the model ready and the whole path
drawn, the view is the path's end turned on by them, and the next step's record takes their place. Only while it has
proved itself on this client (per axis: what the frame before a step saw of the counters against the record that step
captured, its sign too, for an inverted axis; three of them and four in five agreeing), with X4's mouse look on
(+0x9053) and raw moves seen (+0x66fa); else the view is drawn one step before the place as above. Status `live=`.

## 6 Dec: the walk from the first key

At 22 steps a second and 10 steps of delay, `ready=-a` for a whole walk of 8 s: a key shown 476 ms late, no prediction
of the place at all. The walk's speeds and its response were learned anew in every session, from steady stretches, and
people walk in short ones. They are X4's own from the start now (9.00: the walking update 0xd7f8d0,
libraries/parameters.xml `<playerfirstperson>`): the wanted velocity is 4 m/s forward (and back: 0xd80456 uses +0x2c for
both; the file's reverse 2 is the guidance walk's, 0xd7e420) and 2 m/s sideways, added, not scaled to one length; x 2
forward with the run flag, x 0.5 with the slow walk, x 0.5 crouched; the velocity goes towards it by 10 dt of the
difference a step (all of it at 10 steps a second and below) and is handed to the character controller as it is
(0xc3b90: linear acceleration 50 of the file is not used there). The steps still correct the speeds (another race's
parameters, an override), slowly; the response is the rule. Both parts count as ready from the start and lose it by
their errors as before. The seat's guard is half a second (it was 60 steps), and the lead is whole at once while nothing
moves (it took 2 h steps).

## 6 Dec: walls

The model walked on through a wall for the length of the lead until the simulation met it. The step at which the walker
goes slower than the keys ask, with no way on along the missing part, names a wall there (its plane: the missing
velocity's direction); the path ends at the walls known in the room (a plane of 0.7 m round its point, all of it while
it is new, half a second), and slides along them; one the walker has passed is forgotten (and any after two minutes).
X4's smoothed velocity (FPC +0x280) goes on behind a wall. Aboard anything but a station or an L or XL ship (a cockpit)
the place leads by 0.8 m at most, softly. Status `walls=known/met`, `small=`.

Live (one X4 as player 2 in a fighter's cockpit, 7 steps of delay, 364 ms): each of 24 keys drawn in the step that
captured it; forward 4.0 and sideways 1.9 m/s and half the difference a step at 20 steps a second seen in the rows:
X4's rules as read.

## Measured

FOOT_PREDICT status (every 600 ticks; FOOT_PREDICT_STOP at the end): the lag, h, the lead, readiness, the fitted values,
the matured errors (model and hold, m and rad), the corrections at the steps (mean, max, snaps), the resets by cause,
the frames drawn, and the key-to-motion latency: a movement key pressed while standing, from the step whose capture
holds it to the first frame whose shown camera moved 1 cm (disp) and to the first step whose simulated camera did
(sim), in ms and ticks. native_gate_foot_predict_rows: one FOOT_PREDICT_ROW per step. 'observe' computes and measures
without drawing (the A/B).

Not covered: the crouch's eye height and a jump's rise (they come at the delay, drawn as before), the interaction pick
(X4 picks with the simulated camera), the other players' figures (render_foot).
