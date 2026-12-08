# Traffic signal: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/threads/traffic_signal.h`. Newest last.

## 2026-12-06: the cost
X4 guards a zone's traffic network and its objects with a reader lock of its own: {int readers +0x00,
CRITICAL_SECTION +0x08, HANDLE event +0x30 (manual reset)}. The last reader to leave signals the event whether or not
anybody waits for it, a system call each time. The Move walk does it several times per zone and step: in stack
samples of the move worker, 0.4 ms of a step in a busy save with two players, 0.7 ms in the 62-ship battle.

## Who waits (static analysis of 9.00: all 39 writers, inlined in the image, and the library's one)
A writer alone, and always the same way: enter the critical section, reset the event, read the reader count, and if
it is not 0 wait for the event; the section is held until the write is done. A reader that finds the count at 0
goes through the critical section; one that finds it above 0 adds to it. So the event matters only while a writer
owns the critical section, and the reader that takes the count to 0 can see that:
- the writer takes the section (a locked instruction on its LockCount), then reads the count;
- the reader takes the count to 0 (lock xadd), then reads LockCount.
Both are locked instructions, so one of the two sees the other's. A writer that read a count above 0, and waits,
owned the section before that count went to 0, and the reader then reads an owned section and signals. A free
section (LockCount -1) means no writer waits, and the signal is left out. (A section another reader holds for a
moment only means one more signal.) What was signalled and is not any more has no other reader: a writer resets
the event before every wait.

## Six more calls
In stack samples of a two-player battle on the hotfix the traffic pass's own thread spent 1.8 of 2.15 ms per step
in these signals (a network's switch-off 1.1, its update 0.3): most of the main thread's wait for that pass. X4's
global view-cache reader lock is the same kind of lock in static memory (the render's field walk: 0.46 ms of the
simulation thread; the zone test). Its five writers enter the section, reset the event, read the count and wait, as
the others do. The gate's own readers of it (path_parallel.h, the region reader) signal by themselves and look for
a waiting writer at the section's owner.

## The change
The thirteen signal calls (`call [SetEvent]`) get their displacement pointed at a slot on a page near the image; the
slot leads to a stub per site, which compares the lock's LockCount with -1 and returns, or jumps to SetEvent. The
stubs use no stack, so stack walks see a leaf. Every call is checked first (the count's release in front of it, byte
for byte, and that it calls SetEvent), written with every other thread suspended and none inside it, and restored at
the stop; other modules' pins read X4's bytes. A site someone else changes is left alone and counted: nothing
simulated depends on these calls, so nothing stops. Windows only; a client's own choice.

First committed off until its live proof; it has been a session default since.
