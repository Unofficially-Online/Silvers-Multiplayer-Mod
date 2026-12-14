# IK and object reads: history

The two investigations these reads were made for, and what the X4 code they read does. The module:
`diagnostics/traces/ik_diag.h` (old `lockstep_ik_diag.h`) with its parts in `diagnostics/traces/ik_diag/`; the Linux twin of the joints: `linux/gate_ik_diag.h`.

## IK joints (9 Nov 2026)

A battle compared between Windows and Linux parted at tick 28 in a bullet hit: the second impulse of the tick, from
the bullet hit path near `0xd5360e`, had another point and direction. A bullet leaves along its gun's frame, and a
fighter's gun frame comes through the weapon's skeleton (frame slot `0x1ec8` = `0x81c960 -> 0xe22b70 -> 0xe20370`),
whose gimbal joints move toward the aim target at a limited rate (`0xe1f840`). If those joints part between the
platforms, the rows show when.

`gate.ik_joints(runtime)` walks the object's joints with the hot join's walk (`session/join/join_world.h`
join_ikv_walk: `+0x208 -> +0x48`, groups at `+0x10`, 0x680-byte joints, each checked against the joint vbtable
`0x2c450c0`). Per joint it writes "group,index,value,time,rate,target": the `+0x08` float, the `+0x10` double, the
`+0x18` and `+0x1c` floats, as hex words. An object without a skeleton gives an empty text, a refused walk "refused
why= seen=". The probe turns each joint into an IKJOINT row. The tick-28 split was later resolved and the Windows and
Linux census stayed equal far beyond it; native Linux work stopped on 4 Dec.

The probe also logs the slot ships' weapon joints every 30 ticks around a scripted aim (PILOT_AIM_JOINTS), in runs
that set the test switch `native_gate_pilot_aim_script`.

## The turret that fired on one client (26-27 Nov 2026)

In an observed battle one destroyer turret took a target on client 1 only, with equal joints at rest. Two reads were
added for it.

`gate.object_words(runtime, offset, count, via)`: up to 64 words from an object, optionally after following up to four
pointers. Each word is written so that two clients' rows compare: "k<key>" for a pointer to a component whose own ID
(`+8`) resolves to a portable key, "p" for another readable address, else its value. Used on the turret's own state,
its controller (`+0x318`), its skeleton's joints, and the ship's turret manager (`+0x6b0`) with its target lists.

`gate.weapon_check(weapon, target)`: the weapon's launch frame as X4's frame slot `0x1ec8` (`0x81c960 -> 0xe22b70`)
computes it for launch point 0 (`U::Weapon::GetLaunchPoint 0x5bebc0`), the frame the turret's target pick reads, and
the pick's arc check for that target (Turret slot at byte `0x1e38`, `0x80bf20`, with the identity transform the pick
passes, `0x3922360`). Only a `U::Weapon` (vtable `0x2b68278`) or `U::Turret` (vtable `0x2b6e910`) whose two slots lie
in the image.

What they showed: the turret's launch frame differed between the clients with every joint at rest and moved to the
other client's value over the next fifty ticks. X4 moves a finished animation sequence on when somebody next samples
it and starts the next stage at that sampler's own time; one client's render pass sampled the turret at once, the
other's simulation only inside the arc check. The fix was the animation clock (`native_gate_anim_clock`, a default).
A second turret shot on one client alone came from a weapon-mode reschedule draw in a ship's Move outside any ship
scope; the object watch found nothing apart before it but fields nobody writes. The fix was the all-ship ship scope
for medium and large ships (`native_gate_actor_rng_ml`, a default).
