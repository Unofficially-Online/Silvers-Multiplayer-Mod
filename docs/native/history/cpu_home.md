# CPU home: history

The module: `src/native/engine/core/cpu_home.h` (was `lockstep_cpu_home.h`).

## The large L3 cache (7 Dec 2026)
AMD's X3D processors with two core groups (7900X3D, 7950X3D, 9900X3D, 9950X3D) have one group with 96 MB of L3 cache
and one with 32 MB. X4's simulation waits for memory most of its time: its sampled step is flat, with a long tail of
cache misses. In a hand-tested game of 6 Dec Windows ran both X4 on the 32 MB group; moved to the 96 MB one by hand,
player 2's step took 22.5 ms instead of 27.7 ms in about the same place.

Where the L3 caches differ in size (the largest at least half as large again as the next), the process gets the
processors of the largest as its default CPU sets (SetProcessDefaultCpuSets: no rights needed, this process only,
gone with it, nothing in Windows changed). X4's own threads stay as many as they were (its job workers count the
whole PC's processors); X4 and the gate need 2 to 4 cores of them.

## Several X4 on one PC
For hand tests with several X4 on one PC they know each other by a shared list of process IDs and step times. One
has the large cache; with two, the other runs on the remaining processors; with more, the others are left alone.
The slower one should have it, since it sets the game's speed: the first rule, "whose window was in front last",
gave it to the quicker one (7 Dec). Now an X4 takes it over when its step has been 15 % longer than its owner's for
10 seconds, and not within 30 seconds of the last change, looked at every two seconds.

## A core for the simulation thread (excluded, a candidate)
The simulation thread sleeps several times a step (the pathing pass, the main thread), and Windows wakes it on any
core, with cold caches and possibly another X4 thread on it. On a test PC with two equal L3s a core of its own took
6 % off the step (6 Dec, a single run, 10-second turns). On a processor with 8 or more cores of the fastest kind,
the process's default CPU sets leave one core out and the simulation thread has it as its ideal processor; several
X4 take different cores. It skips processor 0's core and the first two (where Windows puts interrupts). 'turns'
switches it on and off every 256 steps to measure. It stays off until measured in a session.
