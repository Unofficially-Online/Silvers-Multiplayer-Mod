# Mass: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/physics/mass.h`. Newest last.

## 27 Oct

Added to trace which shape changes recompute the fixture ships' mass properties, when the mass rebuilds were traced
to differing attention refresh schedules on two clients. The entry of NotifyShapeChanged (`0x14061e0`, the first 32
bytes pinned) gets a `jmp` into thunk slot 512 by one 64-bit compare-and-swap of its first eight bytes (the two bytes
after the jump are `nop`s); restore swaps them back. A call is recorded only for a body whose record belongs to a
fixture ship (its first or second body record, object `+0x260` / `+0x268`); the motion properties' words `+0x20..+0x3c`
(inverse inertia and rotation) are kept before and after, with the X4 stack when the mass is updated.

The fixed-tick DLL patches the same code: with it loaded the trace refuses to install.

## 27 Nov

The thunk's stub page got a frame of its own, so the gate's stack tests walk past it (x4/unwind.h).
