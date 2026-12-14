# Coverage: history

What was found, and why the code is the way it is. The module: `src/native/engine/diagnostics/census/coverage.h`
(native_gate_coverage, diagnostic), shared by the Windows gate (core/gate.c) and the Linux gate
(linux/gate_coverage.h). How the one-shot coverage marks work and why the integrity checks look under them.

## Marks (30 Oct 2026)

Built for the Linux port's plan: of the floating-point inventory's simulation functions, which actually run. The
list is `coverage.txt` beside the gate binary, one hexadecimal address per line (Windows image RVAs, Linux virtual
addresses from the base `0x400000`).

At the start of tick 1 (an admitted frame, on the UI thread) each listed function's first byte is saved and
replaced by `int3`, page by page. An entry that already starts with a `jmp` or an `int3` belongs to another hook and
is skipped (counted). The first execution of a marked function traps on whatever thread runs it: the handler (a
first vectored handler on Windows, a signal handler on Linux) finds the address in its table, puts the byte back,
notes the tick and resumes at the entry, so each function traps at most once and then runs unmodified. At the end of
tick N, and at the stop (before any other module restores a page), every byte not yet put back is restored. A trap
not at a marked address passes on. The pages stay writable while marks are out, so a handler on any thread puts a
byte back with a plain store and no protection change races another.

## Integrity reads see the saved byte (8 Nov 2026)

A module that pins code holding a marked entry would see the `int3` until the function first ran. In the Windows
input trace this stopped the gate at tick 0 or 1 four times (the world hash's navigation pins, the player navigation
stop 95, the region camera stop 165). Since then the gate's code reads (`hash_ok`, `read_local`, the sampler's
reads) go through `cov_overlaps` and `cov_unpatch_copy`, which put the saved byte into the copy while a mark is out.
The Linux gate skips pinned ranges instead.

## Foreign entries and a later start (8 Nov 2026)

A patch that is not a `jmp`, or one that starts later in the first bytes, was not seen by the first-byte test: one
test run lost the stock path's native patches to a mark (stop 155, native patch lost). Windows now compares an
entry's first 16 bytes with X4.exe on disk and skips any that differ. `native_gate_coverage_from` puts the marks in
at a later tick, and the rows are written at once when the window ends. This served the two-sided input trace of the
Windows and Linux gates.
