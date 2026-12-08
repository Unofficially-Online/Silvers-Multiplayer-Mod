# Render ahead: history

What was found, and why the code is the way it is. The module: `src/native/engine/presentation/render/render_ahead.h`. Newest last.

## 6 Dec: why the ships around are drawn ahead

The own ship is drawn where its controls will have it in h steps (own_predict); the world is drawn where it is
simulated. In a fight that shows: a shot fired now leaves in h steps, and the target is by then 51 m (median; 115 m in
one of ten) from where it is drawn (15 ships of a battle, 10 steps). Its last step's speed and turn rate foretell its
place 10 steps on to 2.7 m (11 m in one of ten). So every moving ship of the camera's zone (render_display's items) is
drawn there, by the own ship's own h: aimed at where it is drawn, it is hit where it will be.

## How each part follows

- Ships: once a step per ship (after stage 3's sample) the pose now is carried on by h steps of the last step's body
  rates, in closed form (the steps of predict_advance in one). As the guess changes from step to step, what it jumped by
  (the last guess continued, against the new one) is taken over about 0.1 s. Stage 3 draws its frames from that pose
  (rdisp_apply_items); turrets, shields and engines hang on their ship. Faded out from 10 km to 12 km; a lead of at most
  250 m; at most 256 ships. Not: other players' ships (the own predictor draws those), or what the camera rides on.
  A surprise above 60 m or 0.6 rad is shown at once. Turning on or off ramps over 30 steps. A ship slower than 2 cm a
  step is drawn where it is, unless it was already drawn ahead.
- Shots: drawn in their own time and bent (render_shots), one rule for every shot: out of its shooter's drawn guns,
  and into the drawn ship it is going to pass closest. So a drawn bullet is at the drawn ship in the moment the
  simulation hits it: the flash, the flare and the kill are neither early nor late.
- HUD: the boxes and icons are placed by the drawn poses (hud_boxes). Where hud_boxes does not place them (the lead
  marker; X4's scripts place them in slot 6 by the simulated poses), the ships get their drawn view-cache poses inside
  own_predict_hud's scope: the own target first, then the others, at most 64. The manual aim's correction for the delay
  (paim_track) takes the target's lead into account, which leaves it next to nothing to do.

## Not yet

Missiles and beams; explosions and hit effects that hang in space (as simulated: a lead behind the ship); ships of the
sector's other zones.

## A measurement: what appears where a ship drawn ahead died

When a ship drawn ahead dies, an explosion or a wreck appears where it is simulated, a lead behind where the ship was
drawn. The `died=` and `kinds=` fields (vtable:count:distance) of the status count what appears within 300 m of such a
place within 4 steps.

## Cost

RENDER_AHEAD's `us=` (per step): under a microsecond a ship and step.
