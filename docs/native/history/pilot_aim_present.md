# Pilot aim present: history

What was found, and why the code is the way it is. The module:
`src/native/engine/presentation/render/pilot_aim_present.h` and its parts. Newest last.

## 24 Nov: the drawn aim lagged behind the cursor

Player 2 saw its drawn aim lag behind the cursor and asked for the same presentation without the input delay that the
own ship's movement has.

The record of tick c is applied at c + pilot_delay on every client (pilot_aim): the gimbals, the shots and the hits
follow the cursor three ticks late, and the dots (X4's per-gun aim indicator, where each gun points) and the aim
assist icon with them. The own-ship prediction (own_predict) draws the own ship from the inputs not yet replayed; this
module does the same for the own guns, on this client only, for presentation only:
- the sample: the capture's latest aim of this client's own slot (the pick or the cursor ray, as a point in the
  ship's frame, and the steering byte), kept before the track turns it for the delay;
- the aim: X4's rules on that sample now (the same as pilot_aim's: the manual point; with the assist bit and the
  slot's target the cone around P_k and the lock; the assist alone on a target in range), and in the lock X4's lead
  for that gun (`0x815330`, the HUD's lead marker's own function). Asked quietly, so the simulation's counters stay its
  own;
- the joints: the gun's skeleton joints (`+0x208 -> +0x48`: the gimbal, see ik_diag) that point its muzzle frame
  (`0x81cb80`, the frame the dot is drawn from) at that aim: a damped Gauss-Newton on X4's own forward kinematics
  (`0x81cb80` itself, with the trial values answered by the value slot), each rotation kept inside its limits (the
  joint's DOF entry {type, min, max}: the definition's chains `*(gun+0x58)+0x1c8`, their joint definitions `+0x150`, as
  `0xe20370` lays the joints out); translations keep their values;
- the view: U::IKValue's value slot (vtable `0x2c450d0 +0x28`, the read `0xe20370` makes for every bone transform)
  answers those values for those joints while slot 10 draws, and X4's own value at every other read. Slot 10 does not
  simulate: the dots, the gun models and the muzzle effects drawn in it take the presented aim; Weapon::Move, the shots
  and the hits read the joints outside it and keep the replayed aim, the same on every client;
- the icon: slot 34 asked by GetAimAssistState (`0xb02450`, the HUD's aim assist icon) for one of this client's own
  guns: X4's lock rule on the sample now.

The gimbal is presented where X4's IK would put it for the aim, without the turn: X4's own gimbals turn at a limited
rate (`0xe1f840`), which the presentation skips. A gun whose joints are not of that shape (more than four, an
unreadable definition), whose solve does not converge, or without a fresh sample is drawn as simulated (counted).

## 6 Dec: the dots on the drawn ship, at the mouse in every frame

X4 places a dot (`0x81d700`, called by the dot's draw `0x81bbc0` in slot 10) at the end of the gun's barrel ray by
`0x3db8a0`: the gun where it is simulated, while the ship, its guns and the camera are drawn from the view caches,
where the own-ship prediction has them ahead by the input delay (350 ms at 7 steps and 20 a second). So the dots
trailed every turn. The call now goes through `paimp_dot`: X4's point, carried from the simulated gun's frame into the
drawn gun's (`0x3dde10`, the view caches), in every frame.

The same day: the sample is the step's, but between two steps the mouse moves on. Each slot 10 call asks X4's cursor
ray (`0x719750`, in the ship's frame; the mouse's place is current in every frame) and turns the sample by what the ray
has turned since the sample was taken. Not for a scripted aim, nor without the focus. The step's own sample, which the
record carries, stays as it is.
