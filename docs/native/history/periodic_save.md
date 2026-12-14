# Periodic save: history

Why every client saves the world at the same ticks, and how the save's cost on the step came down. The module:
`src/native/engine/session/periodic_save.h`. Oldest first.

## Saves to start a replay from (16 Nov 2026)

Two idle two-client sessions split near ticks 88,000 and 111,000, an hour in, and a rerun from the start cost that
hour each time. So every client saves at the same tick boundaries while the session runs on. The save is the join
save's: GameClass::Save called at the gate's frame boundary after step T, on the main thread with the MoveWorker's
clock, view and RNG word, after the same checks (the pinned routines, no engine save pending, IsSavingPossible).
There is no side table and no package: the file is X4's own save, `<save folder>/mpsave/s<T>.xml.gz`, with its
SHA-256 in the result.

A save has effects on the world that saved it (the join module carries them to the clients that do not save). Here
every client saves at the same T, so the effects are the same everywhere. A client that could not save says so and
the session runs on; that row then names a difference between the clients. IsSavingPossible's answer is kept as a
code: 8 an animation camera on X4's player (a sit-down or stand-up still playing), 5 no player, 6 or 7 another save or
load running, 9 a cutscene, 10 a conversation.

## Raw saves (4 Dec 2026)

Each save held every client's step 2.9-3.1 s in a playtest (periodic, milestone and player saves alike), nearly all
of it X4's compression of the XML on the main thread. GameClass::Save `0x9f0dd0` reads X4's compresssaves byte once
(`movzx r14d, byte [rip+d]` at `0x9f0f3a`) and hands that copy to its writer `0xa51170` (the .xml.gz or .xml name and
the deflate), which runs inside the call. So the byte is set to 0 for that one call on the main thread and restored
right after; nothing else saves meanwhile. The file is then `mpsave/s<T>.xml`, its SHA-256 the XML's, and the launcher
gzips the collected file at low priority. A byte that is not where the pin says: the save is made compressed.

## Deflate level 1 (4 Dec 2026, a session default)

X4 writes the save through zlib 1.2.11's gz layer (gz_init `0x12d2cc0` calls deflateInit2_ `0x12d5260`, its only
caller; the header says level 6), and the compression runs on one job thread that the main thread waits for. On a
136 MB save (about 700k objects) that thread was 99% busy through a 13.4 s hold, and the main thread spent 45% of the
hold waiting for it. deflateInit2_ picks its level by `cmp edx,-1; mov esi,6; cmovne esi,edx` (`0x12d52b6`, 11
bytes); for the save's call those bytes become `mov esi,L` and a 6-byte nop, restored right after. Level 1 is about
twice as fast as 6 and gives a standard, somewhat larger .xml.gz. Raw wins over a level. The bytes and their writer
live in `session/join/join.h`, which the hot-join save shares.

## The hash off the step (4 Dec 2026)

X4's save is still made at the boundary; the file's SHA-256 and the removal of the older save run on a thread of
their own. The hash read in the step held every client 3.8 s more than X4's raw save on one test PC (6.1-6.5 s
against 2.3-2.7 s): the first open of a freshly written 336 MB file is when the antivirus's real-time scan reads it
(4.3 s for the first read of a new 328 MB file there, 0.25 s for the second, 0.03 s for the 28 MB .xml.gz).

What the clients decide from a save stays on the step's clock: the last arming says 'saved' at the first tick past T
on every client that saved, whatever its job's progress, and a new save can be armed while a job runs. What waits for
the hash reads the job: 'hashing' until the hash is there, then 'done' with bytes and SHA-256 (or 'failed'). The probe
writes its saved rows from that, and the launcher collects a save and offers it to continue only from such a row. A
job that cannot be started (no thread, or eight still hashing) hashes on the step, as before.

## Gzip off the step, opt-in (7 Dec 2026)

In two-player games every save held both PCs 2.64-2.85 s; X4's save itself took 1.82-1.99 s on the host and about
0.9 s more on the other PC. At level 1 X4's one deflate thread is most of it (zlib level 1 on that save's 381 MB XML:
1.43 s on one thread). So X4 writes the XML uncompressed and the job compresses it with the gate's own gzip writer
(`session/join/deflate.h`, half the processors) into the same `mpsave/s<T>.xml.gz`, deletes the XML on a thread at
the lowest priority, and hashes the .xml.gz. The writer's output depends on the XML alone (its 4 MB chunks are
compressed apart and joined in order), so every client that saved the same world has the same file and hash.

The raw XML is several times the .xml.gz while it lives, and a disk that seeks pays more for writing it than for the
deflate. So it applies only to a save folder on a volume without a seek penalty (an SSD) with at least 8 GB free;
anything else saves at the level. Measured live with two clients on one disk and the same 381 MB XML: X4's save took
3.44-3.49 s against 3.07-3.08 s at level 1, and both clients stalled 4.3 s about ten seconds later, at a stand-up's
synchronous loads, while the XML was read, gzipped and deleted. So it is opt-in and level 1 stays the default.
