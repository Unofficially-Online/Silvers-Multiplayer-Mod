# Leave: history

Why the gate looks for X4 ending the game before every frame, and why it tells the relay. The module:
`src/native/engine/session/leave.h`. Oldest first.

## A crash after Quit (7 Dec 2026)

In a two-client game, player 2 chose Quit; X4 hung for about 5 s and crashed (tick 13,097).

What X4 9.00 does: the game client (global `0x6cf1520`, `X4::GameClient`) holds the running module (the game) at
`+0x2a0`. Quit (`0x121baa0`) sets the module's state (`+0x70`) to 3; Exit to main menu (`U::QuitModuleAction`,
`0xef38d0`) sets it to 2; a load sets 2 or 3. The next frame's `GameClient::Move` (`0x122b360`, slot 1, on the
MoveWorker) ends that module, which tears the world down (`0x8d2b80`, `0x9ec1d0`; 4.5 s in that game, X4's own work).
For Quit, the frame after that posts WM_CLOSE. So the gate's frame hook runs at least twice more: once with the world
whole, then with it gone.

The second one crashed. Before any of the gate's checks, the local music of players 2..N (`presentation/ui/local_audio.h`)
walked from the freed player object up to a half-destroyed space and called X4's music test on it. That was a pure
virtual call, which X4's crash reporter takes (`0xcce17002`, not an access violation, so no `__except` of the walk
caught it).

## What leave_due checks

The frame hook asks `leave_due` before anything else. It answers 1 when X4 is asked to end the game (the module's
state is 2 or 3: the world is whole, the MoveWorker parked, the stop is the ordinary one), or when the world is gone:
X4's teardown flag is up now, or the main thread's frame wait saw it (`leave_watch`), or `g_Universe` is another
record than the session's (the fallback). The gate then stops with reason 6, as for a closed window, before anything
of it touches the world, and X4 ends alone. The crash note gets `EXIT_NOTE what=left` with `state=` and `world=`.

The state is read only after `U::QuitModuleAction`'s code is checked (`leave_pinned`): after its `mov rax,[rip+d32]`
that loads the game client, the next 22 bytes must be `mov rcx,[rax+0x2a0]; mov al,1; test rcx,rcx; je +7;
mov dword [rcx+0x70],2; ret`. That confirms the three offsets in code. When it differs, only the fallback is used.

## NGLEAVE

A gate that stops after its first step never reports again (it starts once per process). So it tells the relay
`NGLEAVE|1|<token>|<slot>|<reason>`, three times, and the relay drops the slot as soon as the others wait for it,
not after its stall drop (15 s). It is sent by `finish()` (the page's Leave is one of its stops) and by the
shutdown's wait after the window went (`mass_traffic.h`: no frame hook follows the main loop). A relay of an earlier
release ignores it, and so does one that ended the session itself.

## NGBUSY (8 Dec 2026)

A long step (the step watch's thread) sends `NGBUSY|1|<token>|<slot>|<tick>|<ms>`. The relay holds the slot past its
stall drop while these come (`tools/dev/native_gate_relay.py`, BUSY_FRESH_S up to BUSY_HOLD_S) instead of dropping it
after 15 s, and the others' sync view names it. As for NGLEAVE, only the unsealed wire sends it (a sealed wire's
counter belongs to the main thread), as a plain send on the gate's connected socket, and never once the player left.
