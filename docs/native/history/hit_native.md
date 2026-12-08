# Hit native: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/physics/hit_native.h`
(parts in `hit_native/`) with its Lua part `src/native/engine/determinism/physics/hit_native/hit_native_lua.h`; the claim rules
are `src/native/engine/determinism/physics/hit_claims.h`. The design is in reports/LOCKSTEP-PREDICTION-20261029.txt
section 7, this implementation in reports/LOCKSTEP-HIT-CLAIMS-NATIVE-20261029.txt. Newest last.

## 29 Oct: the hook

The nearest-hit ray cast of U::Bullet::UpdateFlight `0xd4f240` (the call to CastRayClosest `0xbc4d0` at `0xd4fc61`;
R14 holds the bullet for the whole function, set at `0xd4f292`) is redirected to a stub on a private page near the
image that stores R14 and jumps to the gate's cast (`hitn_cast`); the original cast always runs once with the
original arguments. One 16-byte compare-and-swap of the pinned block `0xd4fc60` installs and restores it: no thunk
recipe, no entry patch.

The stub page is two pages (`HITN_PAGE`): page 0 holds the code (read and execute once written), page 1 the data.
The code is `mov [rip -> data + 0], r14 ; jmp [rip -> data + 8]` (13 bytes); data `+0` (page `+0x1000`) is the R14
slot the cast reads as the bullet, data `+8` (page `+0x1008`) the handler's address. The page must lie within a
32-bit displacement of the call (`hitn_page_near` searches outward in 64 KB steps). At the stop the block goes back by
compare-and-swap (a foreign value is left in place); the page stays allocated, since a call already past the
redirect may still be returning through the handler, which then passes through.

Cast ABI: the cast takes fifteen arguments (system, result, origin, ray, then eleven stack slots a5..a15 that it
reads up to entry `+0x78` and hands on to System_CastRay `0xbb5d0`: an object, 0, 0, byte 0, an unset slot, a qword,
byte 1, three dwords (a global, 7, a register value) and byte 1, as UpdateFlight stores them at `0xd4fc13..0xd4fc4a`).
Every slot is forwarded unchanged, to the original and to the owner's extra casts: forwarding only eight crashed
both clients of the first test in System_CastRay at `0xbb6ba`. Result: `+0x00` point, `+0x10` normal, `+0x20`
fraction (f32, -1 none), `+0x28` hit component; origin and ray are zone-frame float4. UpdateFlight treats fraction
>= 0 with a component as a hit and passes it to OnHit `0xd50500`.

Identity: a projectile gets its portable key at its first nearest cast (the creation frame casts once from
BulletSetup), from the portable identity of its shooter component (bullet `+0x2a0`, the weapon) and the shooter's
ordinal of first casts in that tick: `hit_projectile_key(tick, shooter, 0, ordinal)`. Cast order is the
deterministic component walk order, so every client derives the same key. Beams (defaults `+0x4a0`), piercing
bullets (hit limit `+0x354` > 1) and shooters without a portable identity get no key and stay fully native.

Suppression (every client, a rule over the agreed slot manifest): a keyed projectile's native hit is blanked
(fraction -1, component 0) when the hit component belongs to a predicted slot ship.

Owner evaluation (this client only, its own slot ship L): incoming, a projectile not shot by L is cast again with
its segment moved from the displayed pose (pilot_predict, previous tick) into the pose the body has now (L's read
bank), so the cast answers "does it hit the ship the player sees"; outgoing, L's projectile is cast again shifted by
d ticks of its own flight against the world as it is. A hit becomes a claim (hit point in the target's frame)
proposed in this tick's hits section.

Resolution (slot 6, every client, hit_claims.h rules): accepted claims run OnHit(bullet, target, hit pose, normal,
now) on the MoveWorker in claim order with a keyed RNG word, then the bullet's hit count, the event cancel
`0x99aa90(bullet, 0xeb)` and Kill (vtable `+0x1548` = `0x3e51b0`, reason 2), as UpdateFlight does after a
non-ricochet hit; claimed hits never ricochet. Every outcome enters the HITS_1 receipt of the declared state.

Stop reason 111 (`HITN_STOP_REASON`): the call block, the stub or its handler changed, or an injection unwound.

## 30 Oct, 1 Nov

A slot ship's death does not end the session. An absent slot's ship (hot join) is nobody's before its handover: its
hits stay native, as any ship's, and it claims none.

## 24 Nov: friendly fire

Hits on other objects stay native, also a slot's projectile on any other ship. Until then such a hit on a ship with
a pathing read bank was blanked too and only the owner's outgoing claim could apply it; the claim's segment lies d
ticks of flight ahead of the bullet the player sees (projectiles are simulated, not presented ahead), so at close
range it never met the hull: player 2's shots at a friendly corvette did no damage (50 native hits blanked, no claim,
the corvette never attacked). X4's own hit is what that player sees and the same on every client (counted
`native_out`). Only a hit on another slot's ship is claimed (player versus player, decided by the policy).

## 26 Nov: the projectile table by runtime ID

Where a projectile's entry lies, whether it gets one and which entry a new one replaces must be the same on every
client: an entry is its key, and a keyed projectile's hit on a slot ship is the claims' (blanked natively), an
unkeyed one's X4's own. Until then the table was addressed by the bullet's address (each client's heap) and an
entry whose address came back with another runtime ID was replaced: in a big battle the 8,192 entries filled (an
entry lives 30 s), and which projectiles found a place, and so got a key, was each client's. In a 22-against-22
battle the full counts were 5,680 against 6,190, claims were refused for a projectile one client had and the other
had not, the players' ships' hull and weapons were apart from tick 1,650 and the session split. Now the home is the
runtime ID (the same on every client), an entry is replaced only by age (its tick), and the table (32,768 entries)
holds a 30 s window of a big battle (about 13,000 projectiles in that run). The address is only checked against the
entry, as the claims' validation does (`hitn_find(runtime) == object`).

## 2 Dec

Moved onto the build table for the X4 hotfix of 2 Dec; the call block's original bytes are the running build's
(X4EXPECT).

## 3 Dec: the claims' damage is the simulation's

Inside the claims' resolution (every client, the same tick, the same claims) the work is the simulation's, although
the probe's Lua calls it on the UI thread in a local phase. What the damage does there is X4's for the ship's owner,
never this client's own action. In a two-client run, player 1 fought two Xenon while player 2 flew its autopilot in
travel elsewhere, 83 km from its target. Each claimed hit on player 1's ship ran X4's travel disruption (the damage
`0x51f7f0 -> 0x6d9600`: the player's ship stops the travel activity); the UI replay took the stop for this client's
own action (`uirep_local_phase`), so client 2 sent it as player 2's, and player 2's travel stopped twice. The UI
replay's local phase (`src/native/engine/presentation/ui/replay/ui_replay.h`) is now closed while `hitn_apply_depth`
is set: such calls run stock at once, on every client alike (counted `apply_stock`).
