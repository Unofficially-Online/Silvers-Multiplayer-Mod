# Timer resolution and full speed: history

The module: `src/native/engine/core/timer_resolution.h` (was `lockstep_timer_resolution.h`).

## Timer period experiment (29 Oct 2026)
Gate helpers (Gravidar ready waits, spline result waits) poll with Sleep(1), which sleeps a whole default timer period
(15.625 ms) per call; frame times in the performance census were quantised to 47 and 78 ms. While the gate is active
the module can request a 1 ms process timer period through winmm's timeBeginPeriod (loaded at run time, no link
change) and releases it when the gate finishes. It stayed an experiment (excluded from the session defaults).

## Full speed (26 Nov 2026)
Windows 11 runs a process whose windows are in the background, covered or minimized under EcoQoS: lower clocks,
efficient cores, and its timer resolution requests may be ignored. In two-PC games the slower host did the same work
1.2 to 1.3 times as slow as the faster one in three games, flat over 40,000 ticks, and 2.0 times in a fourth from its
first tick (a state of the machine for the whole session). The gate now calls
SetProcessInformation(ProcessPowerThrottling) on its own process: execution speed and timer resolution controlled
and off (only execution speed before Windows 11). X4 started by Steam gets it here; the launcher sets it for the
clients it starts.
