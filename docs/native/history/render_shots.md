# Render shots: history

What was found, and why the code is the way it is. The module:
`src/native/engine/presentation/render/render_shots.h`. Newest last.

## Modes

- `motion`: every live bullet of the camera's zone drawn at the world's display offset (stage 3's `rdisp_s_world`)
  along its motion of the last two steps.
- `lead` (the default, `true`): as motion, and a bullet of a ship the own-ship predictor draws ahead (any slot's)
  leaves that ship's drawn guns: shifted by the ship's lead, fading with the bullet's age (RSHOT_TAU).
- `probe` (diagnostic, the quick check): in every render-only frame one live bullet of the zone is drawn 5 m aside
  along its own x axis through `rdisp_override`, nothing else. A tracer that jumps sideways in a PrintWindow burst proved
  that X4 draws bullets from their view cache's pose block.

## 24 Nov: projectiles stutter

Reported by player 2. A U::Bullet (vtable 0x2c42ac8) moves only in its Move (vtable +0x1510, 0xd4f090, from the zone
update in slot 3, never in a render-only frame) and is drawn by Positional::vfunc693 0x751770 (vtable +0x15a8), which
composes its model-view through the render walk 0x3de630 from its view cache's pose block (vc[A] +0x28, as for every
component render_display swaps). Bullets are in no zone's children vector (a hot-join test walked 1,428 zones and 14,044
children and found none), so stage 3 never moved one: every bullet stood still in the render-only frames and jumped two
frames' worth at the next step (30-170 m at 1-5 km/s), out of step with its shooter (drawn at the world's offset), and
an own shot came out of the simulated guns, the predictor's lead behind the drawn ship.

## How it works

- The Move wrapper (bullet) notes every bullet it moves (gate memory).
- At the step frame's slot 10 entry (after `rdisp_sample`, stage 3's step sample) each noted bullet is sampled when it
  is live (Find's reading of the component registry 0x6cf1500 by its runtime ID, mode 4: generation, live nibble, the
  pointer is the object; destruction is posted during Move), a U::Bullet, cached in the camera's zone (vc[A] +0 is
  stage 3's zone) with an aligned pose block. The sample holds the pose, the first sample's tick and the shooter's slot
  ship (bullet +0x2a0 the weapon, up its parents +0x70). It is matched with the previous step by pointer and ID: its
  motion N-1 -> N (`rdisp_motion_of`; a bullet flies straight: the translation alone, the rotation stays; more than
  1000 m a step is a snap, drawn as simulated).
- In every slot 10 call after `rdisp_others_enter`, every sampled bullet that is still live and whose block pointer and
  pose are still the sampled ones (else `stale` / `gone`) gets a private copy of the engine's 0x70 bytes with the pose
  advanced to the world's display time (`rdisp_s_world`: extrapolate 0..1, interpolate -1 in a step frame, about -0.5
  in a render-only frame), never before its first sample (`clamped`), plus the lead. The view cache's +0x28 pointer is
  swapped to it by compare-and-swap and swapped back the same way after the original (also on unwind, the wrapper's
  __finally). A pointer that is not ours when it goes back stops the gate (231 why=block_foreign; the foreign pointer
  stays).
- The engine's block and every simulation field stay as they are; the bullet's own readers (UpdateFlight's hit ray
  0x3dde10, the hit claims) run in slots 3 and 6, never inside slot 10.
- Pins at the gate's first tick (231 why=pins): render_display's, Move 0xd4f090, Find 0xced70, the render queue
  0x751770 (.pdata extents) and the U::Bullet render slot; the Move slot must hold the gate's wrapper
  (231 why=bullet_move). A nested entry stops with 231.

## 4 Dec: far zones

A fight a few kilometres off is in a zone of its own, and its bullets stood still between the steps. Bullets in another
zone of the sector within stage 3's reach (`rdisp_far_zone`, RDISP_FAR_M) are sampled and moved too.

## 6 Dec: the bend (native_gate_render_shots_bend, default on with 'lead')

The own ship is drawn ahead of where it is simulated by the input delay (45 m at 157 m/s and 286 ms), and a bullet that
hits the simulated ship passed that far behind the drawn one. Drawn ahead like the ship, a bullet would be a delay's
flight out of its gun when first seen (714 m at 2,500 m/s: in a quarter of the recorded duel samples the enemy was
closer). So it is drawn in its own time and bent: shifted by a growing part of the own ship's lead, none at its first
sample (the gun), all of it at its closest approach to the simulated ship, from where it keeps it. It meets the drawn
ship in the moment of the hit, and one that misses by 20 m misses the drawn ship by 20 m.

The part (`rshot_bend_weight`) is age / (age + time to the closest approach), times how near it passes (all within
RSHOT_BEND_NEAR, none from RSHOT_BEND_FAR on), times how short the lead is (the travel drive's is not bent to). None for
a shot whose closest approach was before its first sample (a wingman's, flying away), for the own ship's shots and
outside the camera's zone. A hard dodge moves the lead and the bullets near the ship with it: they do hit, the
simulated ship has not dodged yet. Not covered: missiles, beams (no U::Bullet), X4's hit effects in the world.
`false` draws as before 6 Dec (an A/B).

## Ships drawn ahead (render_ahead)

With render_ahead on, a shot of a ship drawn ahead leaves that ship's drawn guns (`from`, fading like the own lead), and
a shot is bent into the drawn ship it will pass closest (`to`, chosen once from its first motion, within
RSHOT_BEND_FAR). A shot that was at its ship and is gone counts as a hit; the status's `hits` gives how far from that
place on the drawn ship it was drawn, beside the lead itself.
