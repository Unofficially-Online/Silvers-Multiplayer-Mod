# Bank watch: history

Why the bank watch was made and why it is built the way it is. The module:
`src/native/engine/diagnostics/watches/bank_watch_win.h`. Newest last.

## The split it was made for (22-23 Nov 2026)

A mixed battle of a Windows gate and a native Linux gate split at tick 1203 on ships' navigation state. The fit rows
(`native_gate_fit_rows`) showed that both builds call the Steering flight integration bit-identically and that both
builds' Steering updates write equal working copies. The committed bank is written after the Steering step, by
something else, and only that later write differed (22 Nov). The watch was added on 23 Nov to name that writer.

The committed state sits in the navigation controller's two pathing-state banks: object `+0x200` is the movement
controller, controller `+0x30` points at the banks (the same memory as agent `+0xad0`), each bank is `0x1a0` bytes,
and the linear velocity's x word is at `+0x40` of a bank. Which bank X4 reads is chosen by the global pathing-state
buffer index.

## How the watch works

- Debug registers 0 and 1 of every thread of the process watch the x word of both banks: local enable, break on
  write, 4 bytes. The body watch uses registers 2 and 3, so both can run at once.
- A data breakpoint traps after the writing instruction, so a row's RVA is that of the next instruction.
- A thread cannot set its own debug registers through SetThreadContext. The UI thread's registers are set by a short
  helper thread while the UI thread waits for it.
- The ship is found from its saved ID: the saved-ID map gives the runtime ID, the motion watch's registry lookup gives
  the object.
- Threads created after arming are not watched.

## After

No later commit records what the watch found. Native Linux work was given up on 4 Dec 2026, and nothing has armed
the watch since: beyond the probe's arming code and the defaults entry, no tool, run recipe or doc names
`native_gate_bank_watch`.

## Removed (8 Dec 2026)

The module, its Lua methods, switches, tests and tools were removed with the cut of code no game reaches (group 1
of the 8 Dec cut proposal, accepted by the owner). Its stop reason number, if it had one, stays reserved. The code
is in the history before that commit.
