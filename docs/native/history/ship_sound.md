# Ship sound RNG: history

What was found, and why the code is the way it is. The module: `src/native/engine/presentation/ui/ship_sound.h`. Newest last.

## What X4 does (9.00)

Ship vtable slot 1143 (+0x23b8) is 0x7c8bc0 in all seven ship-family vtables: Ship 0x2b84a98, ShipExtraSmall
0x2b7d738, ShipSmall 0x2b7feb8, ShipMedium 0x2b82440, ShipLarge 0x2b9bff8, ShipExtraLarge 0x2b99a88 and SpaceSuit
0x2b789b0. Nothing calls 0x7c8bc0 directly. It starts a set of the ship's sounds (ship +0xb68, through 0x3e7ee0 into
the XSfx code) and draws from the calling thread's RNG word, TLS+0x318 (FloatState at 0x14eefdf, Random::I32 through
0x14f2550). Slot 1144, the stop (0x7c8c60), draws nothing.

Two of its callers decide per client:
- PlayerController vfunc33's tail (0xd98622..0xd98669): the local input axis 0x2f4b78c, with a 0.5 s hold;
- Ship::OnCameraEntered 0x7cddc0: camera context changes, which follow the real-time camera smoothing.

## The split it caused

In a long two-client run the player's own ship scope drew once more on client 2 at tick 669 and on client 1 at tick
786, and the clients parted by the capture at tick 1500. The sound start had consumed simulation draws that the other
client did not make.

## The fix

'split' points the seven slots at a wrapper by a data compare-and-swap (no thunk). The wrapper runs the original with
the thread's word set to a private per-call word, seeded from a call counter and never from the simulation, and puts
the caller's word back afterwards, also when an exception unwinds. So a sound start consumes no simulation draw.
'observe' keeps the wrapper but not the swap, and counts the draws taken from the caller's word.

Status: calls, calls that drew, draws (a bounded step count; unknown beyond it), calls off the main thread, per
admitted frame and in total.

Fail closed: the 0x98-byte body of 0x7c8bc0 and every slot are pinned at arming. The gate tick re-checks them (stop
reason 140). The stop restores the slots by compare-and-swap and leaves a foreign value in place. Stop reason 132 is
the weapon fire module's, so this module took 140.

The old header said "DEFAULT OFF": that was the bare gate. A lockstep session's default is 'split'.
