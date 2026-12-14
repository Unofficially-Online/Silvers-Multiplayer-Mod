# Turret assist: history

The module: `players/slots/turret_assist.h`. Newest last.

## 25 Nov: player 2's turrets fired at player 1's target

Measured with two clients, each player in a bomber with four turrets, enemy fighters 700 m ahead of each ship, the
modes set through the replayed UI. With the turrets' script running as the ship's player (mission_owners, the aboard
rule), player 2's turrets fired in every mode that has a target, but in "attack my current target" they fired at
player 1's target, and at nothing while player 1's target was out of their range.

## What X4 does (9.00, read in the image)

A ship's update (Defensible / Container slot 674, `0x4f0bc0`) runs the weapon-mode update `0x4ef380` for up to 25 of
its turrets, each about once a second (its next time at turret `+0x360`, the delay from the thread's random stream).
The mode is turret `+0x308` (11 = the group's mode, resolved by `0x819330` first). Mode 13 ("attack my current
target") asks for X4's player's soft target: `0x9fccd0` reads the universe's player (`+0x230`), its `+0x6dd0`
UniverseID, and answers that component from the registry (`0xced70` on the map at `0x6cf1500`; an ID it no longer
finds is cleared). That target's object (class 0x24 up its parents) becomes the turret's target (Turret::SetTarget
`0x80c3e0`, or a shoot controller for a turret whose macro aims by itself) when its owner is not the turret's owner and
the may-attack test `0x3eb370` passes. The other modes pick from the ship's own lists by kind.

Outside a slot's scope X4's player is slot 1's on every client, so every ship's mode 13 turrets took slot 1's target.

## The fix

The call at `0x4ef43f` goes through a trampoline (`mov r8, rdi`: the turret) to the rule. The rule calls X4's
`0x9fccd0` as it is (slot 1's answer, and X4's clear of slot 1's stale ID, unchanged). When the turret is a part (up
to four parents) of the ship a slot 2..N player is seated in (its seat, also while on foot from it or docked), it
answers that player's soft target instead: P_k's `+0x6dd0` through the same registry lookup, none when it has none or
its object is gone. Every input is the simulation's: the slots' seats and ships, and P_k's soft target, which the UI
replay's target family sets on every client at the same tick. Slot 1's ship and every other ship keep X4's answer.
