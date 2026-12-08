# Render smooth watch: history

What was found, and why the code is the way it is. The module:
`src/native/engine/presentation/render/render_smooth.h`. Newest last.
Background: docs/PIPELINING.md "Frames and steps".

## 4 Dec: the question

With the simulation at 30 steps a second and X4 drawing more frames than steps (the step's own picture, the midstep
frame, the render-only frames), which things on screen move in every drawn frame and which only once a step?
RENDER_PACE answers it for the display clock (the drawn time per shown frame), not for the objects: a frame whose
clock advanced still shows an object at its step's place when no display layer moves that object.

## What is compared

Per slot 10 call, right before X4's own slot 10 (in pilot_present's `pres_render_call`: inside the presentation
scope, with every display layer's pose in place: stage 2 and 3, the own-ship predictor, bullets, figures, the other
cameras), the poses the render is about to read are compared with the ones the previous call drew. Categories:

- cam_move, cam_turn: the player camera in its zone (the view bank's entry of the zone): translation, rotation.
- zone: the children of the camera's zone (ships, stations: what stage 3 moves).
- far: the children of the sector's other zones within 30 km of the camera (the display layers' reach, RDISP_FAR_M;
  a child of the sector that is no zone counts as one object). Zones farther than 400 km are not walked.
- near: the children of the camera's chain members below the zone (the own ship's parts, a room's people).
- shot: the bullets render_shots' Move wrapper noted in this step, in the camera's zone or another zone of its sector,
  within 30 km of the camera. The others are counted as `shots_out`: with players far apart, half of a session's
  bullets fly in a sector this PC does not draw, and counted as standing still they made the class's share
  meaningless (4 Dec).

## The step's sample

At a step frame's slot 10 entry, before any display layer (after rdisp_sample, before rshot_sample takes the notes):
each object's simulated pose in its cached parent (the pose block of the bank slot 10 reads) against the previous
step's (same object, runtime ID and parent): its step, translation and rotation. An object moves when its step is over
1 mm or 0.1 mrad and under stage 3's snap limits. Up to 384 moving objects a category are followed.

## Per frame and followed object

The drawn pose (the block the view cache points at, a display layer's private copy included) against the previous
frame's drawn pose:

- still: bit for bit the same pose while the object moves in the simulation.
- share: the frame's part of the object's step (drawn translation over the step's; for a turning-only object, the
  angle over the step's): 1/f at f even frames a step, 1 for an object drawn once a step, 0 while it stands.
- back: a frame that took it against its step's direction (an extrapolation taken back).
- judder: the share against the display clock's advance of that frame (a = D_k - D_(k-1), D = N + s): 0 for an object
  that follows the clock; the sum of squares per category (err2).
- metres and, with the object's distance from the camera, the angle the jump shows as (mrad).

A frame whose clock did not advance (a < 0.02 step: RENDER_PACE's stall) is counted (clock_stalls) and left out of
the categories, as is the first frame after 250 ms without one.

## Rows

RENDER_SMOOTH (`gate.render_smooth_status(0)`: counters since the arm; a tool takes differences) and
RENDER_SMOOTH_CAT (`gate.render_smooth_status(1..6)`, one per category):
`n=frames/still_frames/samples/still/back/err2 x1e6/share_max x1000/m_max mm/mrad_max x1000` (the three maxima since
the previous row) and the share histogram (1/16 a bin up to 2, then the rest). tools/dev/render_smooth.py reads them.

Nothing is written to X4: guarded reads of the camera bank and of view caches, and the gate's own tables.
