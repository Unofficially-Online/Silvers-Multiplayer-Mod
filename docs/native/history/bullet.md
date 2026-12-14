# Bullet: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/physics/bullet.h`. Newest last.

## 27 Oct: native bullets of the fixture guns

The gate swaps two vtable entries by pointer compare-and-swap: U::Zone slot 930 (`0x83b500`, makes a bullet in the
zone; entry `0x2b67d90`) and U::Bullet slot 674 (Move, `0xd4f090`; entry `0x2c43fd8`). A bullet created while a
registered gun's Move runs (weapon.h's context) gets a logical identity: actor, physical upgrade slot and the gun's
spawn number. Pointers and UniverseIDs are guards only. Its Move then draws from
`actor_seed("BULLET_1", tick, actor, slot, spawn, call)` and the caller's word is put back. Only U::Bullet objects
(vtable `0x2c42ac8`) are supported; others are counted. The bounded trace survives the UI's sampling boundaries,
including callbacks after the UI. The bullet's check word (`+0x268`) and hit count (`+0x280`) are kept before and
after; X4 posts a bullet's destruction, so the bullet survives its own Move.

## 28 Oct

The word is restored through an exception unwinding through X4's Move (`__finally`).

## 29 Oct and 30 Oct

The camera-independent hit-test cadence (bullet_cadence.h) hooks in here. In play mode no rows are kept.

## 11 Nov: the joiner's bullets hold

A joiner's loading frames run the zones before the admission, and a zone's update moves its bullets (`0x748650` /
`0x748710` -> slot `+0x1510`): a bullet in flight at the join save's step flew and tested there, in a world the
admission had not written yet. In one hot join a laser bullet hit during the load and posted its kill for the load's
time; the kept boot events put it back after the admission, so step T+1 delivered it before the bullets moved: the
joiner moved 49 bullets against the session's 50, and the session's hit of that bullet at T+1 (a ship's shield) never
happened there. While `bullet_hold` is set (native_gate_join_hold_bullets) a bullet does not move: it keeps the state
the save gave it, which is the session's at T. It is on in every joinable session (tools/dev/native_gate_join_overlays.py).

## 24 Nov

Bullets drawn moving between the steps (render shots) note the bullets that move in a step here.
