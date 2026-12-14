# Crash note: history

Why the gate writes its own crash lines, and why each kind of line has its own budget. The module:
`diagnostics/crash_note.h` (old `lockstep_crash_note.h`). Oldest first.

## The last-chance filter (30 Oct 2026)

A test session ended with an access violation (0xC0000005) after tick 1599: no dump, no fault line, nothing in the
gate's log. With the note armed, X4's last-chance filter first writes one line, as the presentation's own fault
scopes do: the code, the address (an X4 RVA, or module+offset), the access kind and data address, the registers, the
unwound chain, the tick, the thread and the gate stages. Then the previous filter runs (X4's crash reporter), so X4
ends exactly as it would. Nothing here runs unless the process is already ending. It uses no heap; the file is opened
per call and appended to (the lane profile's note file, beside the debug log; the debug log as well when X4 shares
it).

## First chance (1 Nov 2026)

A live test of bodies and slot 1's get-up ended both X4s with 0xC0000005 and no note: X4's own handler took the
exception before the last-chance filter. So the armed note also writes up to four CRASH_FIRST_CHANCE lines from a
vectored handler (called first, before any frame handler) for an access violation whose address lies in X4's image.
It handles nothing; the search goes on. One that X4 or a gate `__try` then handles is a line as well: the label says
it was first chance, and the note's last CRASH line says the end.

## Outside the image (18 Nov 2026)

A late joiner ended 560 ticks after its handover with 0xC0000005 and no line of either kind, so the address was not in
X4's image: a call through a pointer already gone, or code of another module. Such an access violation is now a
CRASH_FIRST_CHANCE_OUTSIDE line, with its own budget of four, so that a module that probes memory this way cannot use
up the lines of X4's own. The gate is such a module: a join's admission reads through pointers it cannot trust
inside a guarded scope (four lines at tick 0 in one test). So one in the gate's own module is
CRASH_FIRST_CHANCE_GATE, with a budget of two.

## The step watch's own faults (4 Dec 2026)

The step watch walks another thread's stack, and RtlVirtualUnwind read through a stale frame pointer of a running
thread (a CRASH_FIRST_CHANCE_OUTSIDE line in ntdll). Those faults are expected and handled by the walk's own `__try`.
The walking thread's ID is now kept in `crash_note_quiet`, and its access violations write no line; an exception the
thread does not handle still reaches the last-chance filter.

## After a teardown (5 Dec 2026)

A leaver's X4 ended with exit code 574, 4 to 15 s after Exit to main menu. The gate's two first-chance lines were
read faults its own `__try` handled, and nothing named the end. From a session world's teardown on (the mass traffic
module's teardown flag seen by this handler, the step watch or the region camera), the first twelve first-chance
exceptions of any kind, in any module, handled or not, are CRASH_FIRST_CHANCE_AFTER lines with a budget of their
own. A debugger's notices (thread names, debug strings) and stack growth are not counted. Only a teardown of a
session's world counts (the gate active and past its first tick), not the start menu's at the session's own load,
which had used up the lines.

An EXIT_NOTE line is written when the process ends by ExitProcess (DllMain's process detach): the thread that asked
and its chain, the teardown flag, and whose last-chance filter is set. No EXIT_NOTE at an end means TerminateProcess
or a fail-fast. Each arm (the start menu's UI loads the probe again) puts the gate's filter back if another took its
place (a CRASH_FILTER line), keeping that one as the previous filter.

## The gate stops first at Quit (7 Dec 2026)

When the gate stops because X4 ends the game (Quit, Exit to main menu), `crash_note_left` is set, so the teardown
that follows counts as the session's even though the gate is no longer active.
