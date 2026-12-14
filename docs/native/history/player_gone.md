# Player gone: history

The module: `players/player_gone.h`. Newest last.

## 4 Dec: X4 crashed when a client's window was closed

In a live two-client game, player 2's X4 crashed when its window was closed: an access violation at `0x719f77`
reading `[0+0x6db0]` on the MoveWorker, under its exit path's world teardown.

What X4 does (9.00, read in the binary): the world's teardown `0x9ec1d0` (Exit to main menu, a load, and the
MoveWorker's exit path `0xef4940` when X4 quits) calls `0x8d5090` with g_Universe (`0x9ecc61`). That releases the
universe's player singleton first (`0x8d5152`: g_Universe `+0x230` = 0) and then runs two updates of the objects still
there (`0x8d52a6` and `0x8d52b3`: `0x8e7c90`). A U::Player's member flushes (`0x725ae0`, `0x727330`, `0x728170`,
`0x7293a0`: each looks up the objects its map collected and clears the map) hand those objects to `0x719e90` with
`*(g_Universe+0x230)`, and `0x719e90` reads that player without a check once it has an object to hand
(`0x719f77: cmp [r14+0x6db0]`). X4 alone has one player, the singleton, so nothing flushes after it is gone. The
gate's players 2..N are U::Player objects as well and outlive it; one whose map holds objects at the teardown (player
2 on foot in a station, with its inventory and cargo views about) crashed X4.

The guard: the four calls (each `e8 rel32` after `lea rcx,[rax+0x230] / jne / lea rcx,[the no-universe stand-in] /
lea rdx,[rsp+0x20] / mov rcx,[rcx]`) go through a near stub into `pgone_call`, which hands nothing while the singleton
is gone (the world is being torn down and the objects go with it; the caller frees its list as ever) and calls
`0x719e90` unchanged otherwise. It is installed with the crash note at the gate's start, once X4 is verified, and
never taken back: the players outlive a gate stop, and a teardown after one meets them as well. The first four skips
write `EXIT_NOTE what=player_gone` to the crash note (the world's end, no crash).
