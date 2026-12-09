# Wreck watch: history

Why the wreck watch was made and what X4 does with a dead ship's motion. The module:
`src/native/engine/diagnostics/watches/wreck_watch.h`. Newest last.

## A wreck's drift controller (X4 9.00)

When a ship dies, its controller (object `+0x200`) becomes a `U::LinearDecelerationController` (LDC, vtable `0x2c3f5f0`,
`0xc0` bytes). Its fields: start transform `+0x20..+0x60`, start time `+0x60` (double), linear and angular velocity
`+0x80` and `+0x90` (vec4), duration `+0xa0` (double), and a flag `+0xa8` that keeps the angular velocity from decaying.
Its pose is a closed form of the time it is asked for (vfunc 6 `0xe27580`), and so are its velocities (vfunc 7
`0xe288e0`: v times 1 - tau / D, the angular part too unless the flag is set).

The death listener (KillEvent, ShipSmall slot 8 `0x7cd610`, then Destructible slot 8 `0x516ae0`) builds it from the
ship's own velocity (slot `0x1450`) plus keyed random kicks (the death module).

Write paths of an LDC:
- slot 8 set_velocity (`0x8c10f0`, inherited from LinearVelocityController): writes `+0x80` and `+0x90`;
- slot 22 physics (`0xe23de0`): the Jolt write-back (`0xbfb00`) hands the body's velocity back when it changed, as a
  start transform at the thread's game time, then slot 8;
- slot 25 force (`0xe23e70`): the write-back's accumulated force;
- slot 34 rebase (`0xe28a00`): start pose and velocities at the thread's game time, duration shortened;
- slot 3 of the virtual base (`0xe83c60`, a vtordisp thunk at `+0xb8`): set_transform;
- `U::ShipSmall` slot 829 set_controller (`0x6cd8b0`): a new controller; its caller is the code that built it.

## The split it was made for (1 Nov 2026)

Two regression tours with two clients first parted at tick 2492 on the wreck of client 2's slot ship, dead since 2465.
From 2466 to 2491 the wreck had no physics body on either client: slot 2's view scene was released when the slot died.
At 2492 slot 1's tour came back to the battle sector, attention went from 2 to 7, a body was made, and Scene::Step's
pre-sync (`0xba7ba` calls `0x3dc040`, GetVelocityRelativeTo at the MoveWorker's game time) gave it the LDC's velocity.
Pose, linear velocity, start time and duration agreed between the clients, with equal per-tick decay from 2493 and 150
ticks left. The angular velocity did not agree, and its values were bit-identical per client in both runs: a per-client
deterministic writer, not a race. The rows of the time did not show the LDC itself, so this watch was made to name the
writer in one run.

## Design choices

- A controller is matched by pointer against the watched ships' controllers as the last frame or set_controller saw
  them, so other objects' calls cost no reads.
- The virtual base subobject a vtordisp thunk receives is `ctrl + 0x10 + [[ctrl + 0x10] + 4]`.
- Each swapped entry's target is pinned, and so is GetVelocity, which proves the field layout the rows print.

## After (4 Nov 2026)

What the watch learnt about the LDC fed the hot join: the join package carries every LDC's `0x71` bytes (section 52),
written into the joiner's loaded controllers, pinned by GetVelocity's layout. No later commit records the writer of the
angular velocity, and no tool or doc has armed the watch since.

## Removed (8 Dec 2026)

The module, its Lua methods, switches, tests and tools were removed with the cut of code no game reaches (group 1
of the 8 Dec cut proposal, accepted by the owner). Its stop reason number, if it had one, stays reserved. The code
is in the history before that commit.
