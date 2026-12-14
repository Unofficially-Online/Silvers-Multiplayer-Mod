# World action pins: history

Why the world action trace pins the code it does. The trace itself: `world_action.md`.

## The pinned code (27 Oct 2026)

The trace watches three kinds of script action while the save loads: GetSafePos, CreatePosition and SetValue. Each
is pinned twice: the action's Execute (slot 3 of its vtable, +0x18) and the evaluation it hands the work to
(`0xc72380`, `0xc6f7b0`, `0xc5af30`), so a changed evaluation cannot pass under an unchanged Execute. The three
vtables' slot 3 must still point at those Execute functions; the trace tells the three apart by that pair.
Also pinned: the script variable assignment `0xcc6710`, the AI script context's constructor `0x10631b0`, its setup
`0x1066ba0`, its import from the save `0x1063750`, and 40 bytes inside AIDirector::Move (`0x106d5b1`). Those are the
paths that build the context the trace reads its owner and script name from.

The script action dispatch `Scripts::ExecState_Run` (`0xb58bb0`, 303 bytes) carries two of our own patches (the NPC
exec entry word and the nested action word). Its pin is taken over a copy with the original bytes of both words put
back, so it holds while our patches are in place. `world_action_dispatch_owned` checks that both patches are ours
first.

Some pins are longer than the function the atlas names (`0xc5af30` 3800 bytes for a 2658-byte function, `0xc72380`
3552 for 3424): they cover the contiguous code after the function as well ("full contiguous roots"). The pins
cover code only; the trace interprets no action payload.

The pin type `world_action_pin` (RVA, size, hash) is reused by the later load-time traces: the world values hooks,
the world position hooks and the FindComponent RNG experiment.

## Both X4 builds (2 Dec 2026)

The RVAs are the 9.00 image's; on the hotfix build of 2 Dec they map through the build table like every other pin.
Removed in cut group 4 (8 Dec 2026): the load-time world trace chain, dead in play.
