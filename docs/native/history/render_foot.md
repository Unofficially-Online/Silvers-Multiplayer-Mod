# Render foot: history

What was found, and why the code is the way it is. The module: `src/native/engine/presentation/render/render_foot.h` (a stage of the render display layer,
entered from render_rng's slot 10 hook; its Lua surface is in presentation/render/lua/render_display_lua.h). Windows gate. Newest last.

## Modes

- `move`: every other player's stand-in figure (the cue actor of native_gate_foot_avatars) is drawn at the world's
  display offset (stage 3's `rdisp_s_world`) along its motion of the last two steps, and this client's own walking
  camera moves with the walk in the frames stage 2 draws ahead (render_display, "the walking camera"). Needs
  native_gate_render_motion and native_gate_render_camera.
- `follow` (the session default): as move, and a figure whose player walks in the figure's room is drawn where the
  script's walk aims it, RFOOT_BACK (0.5 m, the script's `$back`) behind its player's own place (that player's
  FirstPersonController pose, its motion of the last two steps at the same display offset), at the figure's own height
  and turn: the NPC walk's restarts (a new walk every few steps) and its lag behind the player are not drawn; its legs
  are X4's. And the jump (below).
- `observe`: nothing drawn differently: the samples, the status and, with the rows, the trace.
- `cycle` (tests only): observe, move and follow in turn, 150 ticks each (by the tick, the same on every client), so one
  run compares them under the same load and walk (rows `m=`).

## 26 Nov 2026: figures stuttering on a dock

Two players walking on one dock looked stuttery. A walking figure is a U::NPC in a room (its view cache's parent: the
room, a station's child), not one of the zone's children, so stage 3 never moved it: in a render-only frame it stood
still and went a whole step at the next step frame; the camera of a walking player likewise. Both kept their place in
the render-only frames of the dock scene, which had one in 30 to 40 % of the gaps on that PC (1.3 to 1.7 frames a step
while walking: RENDER_DISPLAY `cam_m=0 cam_rad=0` for the whole walk).

The figures: the probe names each slot's figure (gate.render_foot_figure(slot, id), from its X4LAN_FootAvatar event);
this client's own figure is skipped (it is not drawn here: foot_figure). At the step frame's slot 10 entry (after
`rdisp_sample` and `rshot_sample`) each named figure that is live (the registry's reading, `rshot_live`), a U::NPC
(vtable 0x2b38a48) with an aligned pose block, is sampled for the bank slot 10 reads: its cached parent, its block and
the block's first 64 bytes, matched with the previous step by object, ID and parent: its motion N-1 -> N
(`rdisp_motion_of`). More than RFOOT_SNAP_M (2 m) or RDISP_SNAP_ANGLE in a step is drawn as simulated (a placement:
X4's `add_actor_to_room`).

In every slot 10 call that draws the world at an offset (extrapolate 0..1, interpolate -1 in a step frame and about
-0.5 in a render-only frame), after `rshot_enter`, each moving figure whose block pointer and pose are still the
sampled ones (else `stale=`) gets a private copy of the engine's 0x70 bytes with the pose advanced by s. The view
cache's +0x28 pointer is swapped to it by compare-and-swap and back the same way after the original (also on unwind).
A pointer that is not ours when it goes back stops the gate (234 `why=block_foreign`). X4 draws a body from that block
(BodyClass::QueueRenderObjects 0x382a70 through 0x3dde10: the published view caches up its parents) and its skeleton
from slot 8, which runs in step frames only: the limbs keep the step's pose while the body moves on.

## 27-28 Nov: the jump

A player that jumped on foot jumped in its own view only; its figure stayed on the floor.

What X4 does for its own player (pinned 9.00): FP_JUMP (input state 0x24) is a held byte of the walking bank
(0x38f4e7b, 0xd7d3b0). The FirstPersonController's update 0xd7f8d0 asks its character controller (+0x270) for a jump
while it is held (its +0x15 = 1, 0xd80792; the jump sound first, Entity vfunc 1017/1018 = sound 0x43, when on the
ground). The controller's update moves it (libraries/parameters.xml `<playerfirstperson>`: jump 0.5 m, gravity 9.81:
about 0.64 s in the air), the FPC's pose (+0x20) follows its place, and after it the FPC keeps whether it stands:
+0x220 = the controller's ground state is not 3 (in the air; 0xd80c54..), with the landing sounds (vfunc 1028/1029, a
hard landing 1039/1040 below -7 m/s) when it lands; +0x94 is its vertical speed of that update (0xd811c9). X4 plays no
motion on any body for it: no character component (character_components.xml, the player's ones included) has a jump,
fall or landing animation or sequence, only the walk (walking, walkingslow, running); the FPC's update calls the
player's sound events only. So the figure gets X4's own jump: its player's height.

Every slot's FPC runs on every client at the same step (slot 1: X4's player's controller; slot k:
`pfslot_walking_fpc`), so each client has each player's jump at the same tick. At the step's sample (follow, the player
in the figure's room): on the ground (+0x220 = 1) and slower than RFOOT_FLOOR_SPEED (1 m/s) vertically, the player's
own height (FPC pose y, in its room) is that slot's floor; in the air (+0x220 = 0) the lift is the player's height over
that floor (0 below; more than RFOOT_LIFT_MAX, 1 m: not drawn, counted wild), with its change from the step before (0
when there is no step before in the same room). Only the players' own controllers, simulation state: the same lift on
every client. The frame draws the figure lift + s * change higher (0..RFOOT_LIFT_MAX), as the follow draws its x and z;
the landing step's lift is 0, its change from the step in the air before, so an interpolated frame comes down to it.
The legs stay X4's. This client's own walking camera does not draw on past a landing (render_display, "A landing";
`rfoot_own_landing`).

Until 28 Nov the floor was the player's height above its FIGURE (the eye over the feet) and the lift that height less
it: the figure's own height there is this client's published render pose, and wherever it lagged or sat lower than the
player for a step (a stair, a placement) the difference went into the lift. In a four-client walk take, on client 4
alone a figure was drawn 1.4 m up for a few frames at the first jumps (X4's jump is 0.5 m; the other clients' highest
lift 0.55 m).

Status `jump=floors/in-air samples/no floor yet/wild/frames drawn lifted/highest lift mm/own landings`.

## 28 Nov: a figure in another room than its player

Slot 1's figure stood in another room than its player (two adjacent pad rooms of a wharf, 1.75 m apart); the follow
wanted the same room and never drew that figure's walk or jump on clients 2..4. Now a pose in the player's room is
converted into the figure's room, both composed to this frame's zone from their published blocks (`rfoot_across`),
counted `across=`.

## The trace (diagnostic; also in 'observe')

Per drawn frame, after the original (the swaps still in place, so what was drawn): the tick, step or render-only frame,
the time since the arm (us), the display offsets (world, camera); the camera's pose in its zone (the view bank's entry
of the zone, stage 2's writes included; translation and forward axis); for up to 3 named figures (own excluded): the
drawn local pose in the parent (translation, yaw about the parent's y), the drawn place in the zone (the published
blocks composed up the cached parents), whether this module moved it, its player's true place (that slot's
FirstPersonController pose in its room), and the figure's animation as the character system holds it: each control of
the body's character instance (its motion data's low bits and its elapsed time, float +0x44), the current motion marked.

The animation is read the way X4's own getters find it (BodyClass::Move 0x380dd0, SCharacterBaseClass vfunc 28
0x12a0060 -> 0x12a5420), by guarded reads only, no call: the body at NPC +0x4e0 (the NPC draw's `lea` at 0x6bee87), its
state +0xc0, the character's asset handle in the state's map +0xe0 under key 1 (else the default handle 0x2f53260), the
motion's handle +0x190; an asset handle's object from the asset manager *0x391bd78 (GetAssetIntern 0x14bab90: type =
byte 4 of the handle, 1..15, index = the low 24 bits below the type's count at 0x297b7e0, entry =
[manager + (0xad68 + type) * 0x18] + index * 0x58, the object at +0); the instance's controls
[[instance+0x110]+0x228] (+8 the array, +0x10 the count), a control's motion data +0xa8 (the motion asset's +0xc0) and
elapsed +0x44. With each person whose player's FPC is found: the lift drawn in that frame and the player's ground state
(`j<slot>=lift:ground`, 1 on the ground). Rows: gate.render_foot_row(cursor), a ring of 16384, drained every tick by
the probe as RENDER_FOOT_ROW.

Pins (the gate's first tick; 234 `why=pins`): render_display's, the NPC draw entry and its body offset, BodyClass::Move's
reads, GetAssetIntern's table walk, the elapsed getter and the control lookup, the FPC's ground flag and vertical speed
writes. Status RENDER_FOOT.
