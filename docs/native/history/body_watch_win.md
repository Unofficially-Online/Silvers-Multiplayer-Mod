# Body watch: history

Why the body watch was made, what it found, and why it is built the way it is. The module:
`src/native/engine/diagnostics/watches/body_watch_win.h`. Newest last.

## The split it was made for (25 Nov 2026)

A continued save split at tick 1389. The physics trace showed the cause much earlier: a station's build module has a
third body record, a sensor that X4 loaded 67.8 km away from the module. Between the physics steps of tick 1 and
tick 2 one client moved that sensor onto the module and the other did not.

Aligning the shape refresh per body record instead of per object (the same day, region camera) did not change it.

## What the watch found

The writer is the post-step write-back of the physics scene: `Scene::Step` (the write-back at `0xbfb00`, called at
`0xbb03d`) calls `SetPositionAndRotation` `0x14066f0`, whose write at `0x140687c` copies the owner's transform into
the body. For a static body the write-back runs only when the scene's flag `+0x4b` is set, and the load left that
flag set on one client and not on the other.

The fix (25 Nov, shape order module): the first admitted step sets the flag on every scene on every client, so a static
body's re-placement happens the same way everywhere. The continue then ran 9,100 ticks with equal census and no
desync tick.

## How the watch works

- The physics trace's step list names each body's owner by saved ID and record: 0 the owner's `+0x260` record, 1 its
  `+0x268` record, 2 any other. The watch takes the body whose owner and record match.
- Debug registers 2 and 3 of every thread watch the body's x word (`+0x00`) and z word (`+0x08`), break on write,
  4 bytes. Registers 0 and 1 stay free for the bank watch.
- A data breakpoint traps after the writing instruction. The row keeps that address, the caller chain unwound from the
  trap's context (up to 10 frames), and the position after the write.
- The calling thread's registers are set by a short helper thread while it waits, since a thread cannot set its own
  debug registers through SetThreadContext. Threads created after arming are not watched.
- It arms at the end of the first tick's physics step and disarms at the end of the last tick's.

## Removed (8 Dec 2026)

The module, its Lua methods, switches, tests and tools were removed with the cut of code no game reaches (group 1
of the 8 Dec cut proposal, accepted by the owner). Its stop reason number, if it had one, stays reserved. The code
is in the history before that commit.
