# Damage: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/physics/damage.h`. Newest last.

## 27 Oct: the trace

A read-only trace of X4's shield absorption (`0x791760`, 1133 bytes) for the registered fixture groups, added with the
radar timeline checks. The entry's first eight bytes are swapped for a `jmp` into thunk slot 736 by one 64-bit
compare-and-swap, so no thread can run half a patch; restore swaps them back the same way. The thunk carries prefix
unwind data for the relocated prologue (`48 8b c4 53 56`), so stack walks pass through it.

The fixed-tick DLL and the combat DLL patch the same code: with either loaded the trace refuses to install.

## 27 Oct: player fire

The player fire fixture reads each damage event (`player_damage_observed`) to check that projectile timing does not
split the clients; it refuses to start without this trace.

## 27 Nov

The thunk's stub page got a frame of its own, so the gate's stack tests walk past it (x4/unwind.h).
